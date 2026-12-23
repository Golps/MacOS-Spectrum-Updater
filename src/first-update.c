/* Opt-in first install for the single factory image reported by ad-walker.
 * No GPIO, ISP or debug setup is performed by passive application discovery. */
#include "first-update.h"
#include "macos.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void tell(const char *line){puts(line);fflush(stdout);}

static bool usable_serial(const char *text){
    char norm[256];size_t count=0;bool zeros=true,ffs=true;
    for(const unsigned char *p=(const unsigned char *)text;*p;p++){
        if(*p>127||count>=sizeof norm-1)return false;
        if(!isalnum(*p))continue;
        char c=(char)tolower(*p);
        norm[count++]=c;zeros=zeros&&c=='0';ffs=ffs&&c=='f';
    }
    norm[count]=0;
    return count>0&&!zeros&&!ffs&&strcmp(norm,"0000000000000001")&&
           strcmp(norm,"unknown")&&strcmp(norm,"none")&&strcmp(norm,"null")&&strcmp(norm,"na");
}

static bool same_bridge(const sp_bridge *a,const sp_bridge *b){
    return a->location==b->location&&!strcmp(a->product,b->product)&&!strcmp(a->serial,b->serial);
}

/* Require a witnessed disconnect, ten continuous seconds of absence, then
 * one new registry ID on the same physical route. A matching port alone is
 * insufficient. Timeout, an early return or an ambiguous scan cancels. */
static int wait_for_cycle(const sp_bridge *before,sp_bridge *after,const sp_transport *io,
                          char *err,size_t z){
    uint64_t start=io->clock_ms(io->context),gone=0;
    bool absent=false,ready=false;
    tell("V107 cycle: disconnect monitor DC only. Leave USB attached. Wait for the reconnect prompt.");
    for(unsigned polls=0;polls<9000;polls++){
        uint64_t now=io->clock_ms(io->context);
        if(now-start>=180000)break;
        int present=sp_macos_single_bridge(after,err,z);
        if(present<0)return -1;
        if(!present){
            if(!absent){gone=now;absent=true;tell("V107 cycle: keep monitor DC disconnected for 10 seconds.");}
            if(!ready&&now-gone>=10000){
                ready=true;tell("V107 cycle: reconnect monitor DC now. Keep power and USB connected until finished.");
            }
        }else{
            if(!same_bridge(before,after)||(!absent&&after->registry!=before->registry)){
                snprintf(err,z,"First-update bridge identity or connection changed.");return -1;
            }
            if(absent){
                if(!ready||after->registry==before->registry){
                    snprintf(err,z,"First-update reconnect was early or the registry ID did not change.");return -1;
                }
                return 0;
            }
        }
        io->sleep_ms(io->context,20);
    }
    snprintf(err,z,"First-update power-cycle timeout. Nothing programmed.");return -1;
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

static int snapshot_receipt(const char *path,const uint8_t *saved,const sp_bridge *bridge,bool recheck,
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
        "\"serial_sha256\":\"%s\",\"jedec\":\"C22017\"}\n",
        SP_LIMIT,digest,SP_V107_SHA256,SP_BETA03_SHA256,unit);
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
        snprintf(s->error,sizeof s->error,"First update requires an 8 MiB C22017 flash chip.");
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
done:
    free(second);return rc;
}

int sp_install_v107(uint64_t id,const uint8_t *image,size_t n,const char *path,
                    sp_progress progress,void *context){
    sp_bridge selected={0},again={0};
    sp_macos native={0};sp_session read={0},write={0};
    char err[256]={0};int rc=-1;
    bool opened=false,cycle_started=false;
    uint8_t *saved=malloc(SP_LIMIT);
    if(!saved){fprintf(stderr,"Out of memory. Nothing sent.\n");return -1;}
    if(sp_macos_single_bridge(&selected,err,sizeof err)!=1||selected.registry!=id||
       !usable_serial(selected.serial)){
        fprintf(stderr,"%s Nothing sent.\n",err[0]?err:"First update needs a single selected monitor with a usable serial.");
        goto done;
    }
    if(sp_macos_open(id,&native,&read.io,err,sizeof err))goto error;
    opened=true;
    tell("V107 preflight: checking two complete 8 MiB reads before flash setup.");
    int checked=preflight(&read,saved,image,n,progress,context);
    if(checked)fprintf(stderr,"%s\n",read.error);
    if(close_session(&native,&read,checked))goto done;
    if(snapshot_receipt(path,saved,&selected,false,err,sizeof err))goto error;
    if(sp_macos_single_bridge(&again,err,sizeof err)!=1||again.registry!=id||!same_bridge(&selected,&again)){
        if(!err[0])snprintf(err,sizeof err,"Selected bridge changed after factory preflight.");
        goto error;
    }
    cycle_started=true;
    if(wait_for_cycle(&selected,&again,&read.io,err,sizeof err))goto error;
    uint64_t seen=read.io.clock_ms(read.io.context);
    tell("V107 bridge detected. Keep power and USB connected.");
    if(sp_macos_open(again.registry,&native,&write.io,err,sizeof err))goto error;
    cycle_started=false;
    /* No bulk reads or disk activity between reconnect and enable. Keep all
       existing entry waits, the scaler signature, JEDEC and register checks. */
    write.v107_session=true;
    if(sp_begin(&write)||!sp_v107_geometry(&write)||sp_flash_setup(&write)){
        fprintf(stderr,"V107 setup stopped %llu ms after detecting the returning bridge. %s\n",
                (unsigned long long)(write.io.clock_ms(write.io.context)-seen),
                write.error[0]?write.error:"First-update geometry changed on reconnect.");
    }else{
        printf("V107 flash access confirmed %llu ms after detecting the returning bridge.\n",
               (unsigned long long)(write.io.clock_ms(write.io.context)-seen));fflush(stdout);
        if(snapshot_receipt(path,saved,&selected,true,err,sizeof err))fprintf(stderr,"%s\n",err);
        else if(sp_program_v107(&write,image,n,saved,SP_LIMIT,progress,context))fprintf(stderr,"%s\n",write.error);
        else{tell("V107 programming and full 8 MiB readback succeeded.");rc=0;}
    }
    rc=close_session(&native,&write,rc);
    goto done;
error:
    fprintf(stderr,"%s\n",err);
done:
    if(rc&&!write.first_page_attempted)tell("V107 stopped before programming. Nothing programmed.");
    if(rc&&write.first_page_attempted)
        tell("V107 maintenance failed after programming began. Keep power and USB connected if possible. Review recovery guidance before restarting.");
    else if(opened&&!cycle_started)tell("ISP session ended. Follow the 10-second monitor DC power-cycle instructions.");
    if(cycle_started)tell("V107 reconnect stopped. No programming started. Restore monitor power if disconnected.");
    free(saved);return rc;
}
