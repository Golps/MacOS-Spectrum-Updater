/* Opt-in first install for the single factory image reported by ad-walker.
 * No GPIO, ISP or debug setup is performed by passive application discovery. */
#include "first-update.h"
#include "macos.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void tell(const char *line){puts(line);fflush(stdout);}

static bool same_bridge(const sp_bridge *a,const sp_bridge *b){
    return a->location==b->location&&!strcmp(a->product,b->product)&&!strcmp(a->serial,b->serial);
}

static void ask_unplug(void){tell("V107 cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt.");}
#define UNPLUG_LIMIT_MS (60u*60u*1000u)
#define RECONNECT_LIMIT_MS (30u*60u*1000u)

/* SIGINT and SIGTERM are ignored for the whole session except this wait,
 * when the USB device is closed and nothing has been programmed. */
static volatile sig_atomic_t cancelled;
static void request_cancel(int signal_number){(void)signal_number;cancelled=1;}

/* Require a witnessed disconnect, ten continuous seconds of absence, then
 * one new registry ID on the same physical route. A matching port alone is
 * insufficient. The hub can also reset by itself when the scaler changes
 * power state, so a shorter absence only starts the wait again. A different
 * identity, an ambiguous scan, a timeout or a cancel request stops. */
static int watch_cycle(const sp_bridge *selected,sp_bridge *after,const sp_transport *io,
                       char *err,size_t z){
    uint64_t start=io->clock_ms(io->context),gone=0,registry=selected->registry;
    bool absent=false,ready=false;
    ask_unplug();
    while(!cancelled){
        uint64_t now=io->clock_ms(io->context);
        if(absent?now-gone>=RECONNECT_LIMIT_MS:now-start>=UNPLUG_LIMIT_MS){
            snprintf(err,z,"First-update power-cycle timeout. Nothing programmed.");return -1;
        }
        int present=sp_macos_single_bridge(after,err,z);
        if(present<0)return -1;
        if(!present){
            if(!absent){gone=now;absent=true;tell("V107 cycle: keep monitor DC disconnected for 10 seconds.");}
            if(!ready&&now-gone>=10000){
                ready=true;tell("V107 cycle: reconnect monitor DC now. Keep power and USB connected until finished.");
            }
        }else{
            if(!same_bridge(selected,after)){
                snprintf(err,z,"First-update bridge identity or connection changed.");return -1;
            }
            if(ready){
                if(after->registry==registry){
                    snprintf(err,z,"First-update registry ID did not change after the power cycle.");return -1;
                }
                return 0;
            }
            registry=after->registry;
            if(absent){absent=false;ask_unplug();}
        }
        io->sleep_ms(io->context,absent?20:250);
    }
    return -1;
}

static int wait_for_cycle(const sp_bridge *selected,sp_bridge *after,const sp_transport *io,
                          char *err,size_t z){
    struct sigaction allow={0},old_int,old_term;
    cancelled=0;allow.sa_handler=request_cancel;
    sigaction(SIGINT,&allow,&old_int);sigaction(SIGTERM,&allow,&old_term);
    int rc=watch_cycle(selected,after,io,err,z);
    sigaction(SIGINT,&old_int,NULL);sigaction(SIGTERM,&old_term,NULL);
    /* Checked after signals are ignored again, so a late request cannot be
     * accepted and then overtaken by programming. */
    if(cancelled){snprintf(err,z,"First update cancelled. Nothing programmed.");return -1;}
    return rc;
}

static int close_session(sp_macos *native,sp_session *s,int rc){
    if(sp_finish(s)){
        fprintf(stderr,"Session cleanup errors: %u.\n",s->cleanup_errors);
        rc=-1;
    }
    sp_macos_close(native);
    return rc;
}

static int verify_private_file(const char *path,const uint8_t *data,size_t bytes,char *err,size_t z){
    struct stat st;
    if(lstat(path,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||st.st_nlink!=1||
       (st.st_mode&0077)||(uint64_t)st.st_size!=bytes){
        snprintf(err,z,"First-update snapshot or receipt is no longer private and intact.");return -1;
    }
    uint8_t *actual=NULL;size_t length=0;
    if(sp_load(path,&actual,&length,bytes,err,z))return -1;
    bool match=length==bytes&&!memcmp(actual,data,bytes);
    free(actual);
    if(!match){snprintf(err,z,"First-update snapshot or receipt changed.");return -1;}
    return 0;
}

static int snapshot_receipt(const char *path,const uint8_t *saved,const sp_bridge *bridge,
                            const uint8_t jedec[3],bool recheck,
                            char *err,size_t z){
    char digest[65],receipt[512],receipt_path[4096],unit[65];
    sp_sha256(saved,SP_LIMIT,digest);
    sp_sha256((const uint8_t *)bridge->serial,strlen(bridge->serial),unit);
    int len=snprintf(receipt_path,sizeof receipt_path,"%s.receipt.json",path);
    if(len<0||(size_t)len>=sizeof receipt_path){
        snprintf(err,z,"First-update snapshot path is too long.");return -1;
    }
    len=snprintf(receipt,sizeof receipt,
        "{\"kind\":\"factory-v107\",\"restorable\":false,\"bytes\":%u,"
        "\"raw_sha256\":\"%s\",\"factory_sha256\":\"%s\",\"target_sha256\":\"%s\","
        "\"serial_sha256\":\"%s\",\"jedec\":\"%02X%02X%02X\"}\n",
        SP_LIMIT,digest,SP_V107_SHA256,SP_BETA03_SHA256,unit,jedec[0],jedec[1],jedec[2]);
    if(len<0||(size_t)len>=sizeof receipt){
        snprintf(err,z,"First-update receipt encoding failed.");return -1;
    }
    if(recheck){
        if(verify_private_file(path,saved,SP_LIMIT,err,z))return -1;
        return verify_private_file(receipt_path,(const uint8_t *)receipt,(size_t)len,err,z);
    }
    if(sp_save_exclusive(path,saved,SP_LIMIT,err,z)||
       sp_save_exclusive(receipt_path,(const uint8_t *)receipt,(size_t)len,err,z))return -1;
    tell("V107 snapshot and receipt saved privately. This is not a restorable FW2 backup.");
    return 0;
}

static int preflight(sp_session *s,uint8_t *saved,const uint8_t *image,size_t n,
                     sp_progress progress,void *context){
    if(sp_begin(s))return -1;
    printf("V107 flash profile: JEDEC %02X%02X%02X, %u MiB.\n",
           s->jedec[0],s->jedec[1],s->jedec[2],s->flash_capacity/1048576u);fflush(stdout);
    if(!sp_v107_geometry(s)){
        snprintf(s->error,sizeof s->error,"First update requires a C22017 or C22018 flash chip.");
        return -1;
    }
    uint8_t *second=malloc(SP_LIMIT);
    if(!second){snprintf(s->error,sizeof s->error,"Out of memory reading the factory snapshot.");return -1;}
    int rc=-1;
    if(sp_read(s,0,saved,SP_LIMIT,progress,context)||
       sp_read(s,0,second,SP_LIMIT,progress,context))goto done;
    if(memcmp(saved,second,SP_LIMIT)){
        snprintf(s->error,sizeof s->error,"Independent 8 MiB factory reads differ.");goto done;
    }
    if(sp_check_scaler_signature(s))goto done;
    rc=sp_validate_v107_pair(saved,SP_LIMIT,image,n,s->error,sizeof s->error);
    if(!rc&&!sp_fw2_all_ff(saved+SP_BASE,SP_LIMIT-SP_BASE))
        tell("V107 unfinished first update found. Every written byte fits stock Beta03. Continuing it.");
done:
    free(second);return rc;
}

int sp_install_v107(uint64_t id,const uint8_t *image,size_t n,const char *path,
                    sp_progress progress,void *context){
    sp_bridge selected={0},again={0};
    sp_macos native={0};sp_session read={0},write={0};
    char err[256]={0};int rc=-1;
    bool opened=false,cycle_started=false,verified=false;
    uint8_t *saved=malloc(SP_LIMIT);
    if(!saved){fprintf(stderr,"Out of memory. Nothing sent.\n");return -1;}
    if(sp_macos_single_bridge(&selected,err,sizeof err)!=1||selected.registry!=id){
        fprintf(stderr,"%s Nothing sent.\n",err[0]?err:"First update needs a single selected monitor.");
        goto done;
    }
    if(sp_macos_open(id,&native,&read.io,err,sizeof err))goto error;
    opened=true;
    tell("V107 preflight: checking two complete 8 MiB reads before flash setup.");
    int checked=preflight(&read,saved,image,n,progress,context);
    if(checked)fprintf(stderr,"%s\n",read.error);
    if(close_session(&native,&read,checked))goto done;
    if(snapshot_receipt(path,saved,&selected,read.jedec,false,err,sizeof err))goto error;
    cycle_started=true;
    if(wait_for_cycle(&selected,&again,&read.io,err,sizeof err))goto error;
    uint64_t seen=read.io.clock_ms(read.io.context);
    tell("V107 bridge detected. Keep power and USB connected.");
    if(sp_macos_open(again.registry,&native,&write.io,err,sizeof err))goto error;
    cycle_started=false;
    /* No bulk reads or disk activity between reconnect and enable. Keep all
       existing entry waits, the scaler signature, JEDEC and register checks. */
    write.v107_session=true;
    if(sp_begin(&write)||!sp_v107_geometry(&write)||memcmp(write.jedec,read.jedec,sizeof read.jedec)||
       sp_flash_setup(&write)){
        fprintf(stderr,"V107 setup stopped %llu ms after detecting the returning bridge. %s\n",
                (unsigned long long)(write.io.clock_ms(write.io.context)-seen),
                write.error[0]?write.error:"First-update geometry changed on reconnect.");
    }else{
        printf("V107 flash access confirmed %llu ms after detecting the returning bridge.\n",
               (unsigned long long)(write.io.clock_ms(write.io.context)-seen));fflush(stdout);
        if(snapshot_receipt(path,saved,&selected,read.jedec,true,err,sizeof err))fprintf(stderr,"%s\n",err);
        else if(sp_program_v107(&write,image,n,saved,SP_LIMIT,progress,context))fprintf(stderr,"%s\n",write.error);
        else{tell("V107 programming and full 8 MiB readback succeeded.");verified=true;rc=0;}
    }
    rc=close_session(&native,&write,rc);
    goto done;
error:
    fprintf(stderr,"%s\n",err);
done:
    if(rc&&!write.first_page_attempted)tell("V107 stopped before programming. Nothing programmed.");
    if(rc&&verified)
        tell("V107 firmware verified, but session cleanup failed. Follow the 10-second monitor DC power-cycle instructions.");
    else if(rc&&write.first_page_attempted)
        tell("V107 maintenance failed after programming began. Keep power and USB connected if possible. Review recovery guidance before restarting.");
    else if(opened&&!cycle_started)tell("ISP session ended. Follow the 10-second monitor DC power-cycle instructions.");
    if(cycle_started)tell("V107 reconnect stopped. No programming started. Restore monitor power if disconnected.");
    free(saved);return rc;
}
