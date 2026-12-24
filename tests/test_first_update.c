/* The real scaler CLI and SPI engine with a memory-only USB registry and
 * transport. CI supplies the pinned original Beta03. No private V107 bytes
 * are used. Only this test translation unit substitutes the synthetic FW1
 * digest, after checking that the production pin rejects that synthetic FW1.
 */
#define main existing_protocol_suite
#include "test_protocol.c"
#undef main
#include <signal.h>
static const char reported_pin[]=SP_V107_SHA256;
static char test_pin[65];
#undef SP_V107_SHA256
#define SP_V107_SHA256 test_pin
#define le32 image_le32
#include "../src/image.c"
#undef le32
#include "../src/first-update.c"
#define tell write_session_tell
#define fail write_session_fail
#include "../src/write-session.c"
#undef tell
#undef fail
#define main factory_cli
#include "../src/main.c"
#undef main

enum scenario {
    SUCCESS, AMBIGUOUS, WRONG_ROUTE, BAD_CHIP, WRONG_PIN,
    BAD_FOOTER, BAD_OUTER, BAD_MAIN, BAD_LOADER, DIRTY_TAIL, FOREIGN_FW2, DISAGREE,
    INITIAL_SHORT, FIRST_CLEANUP, BAD_RECEIPT, OLD_ID, EARLY, CANCEL, CANCEL_AT_RETURN, ABSENT_TIMEOUT,
    STAY_ON, WRONG_PORT, WRONG_SERIAL, WRONG_PRODUCT, LOST_PAIR, OPEN_FAIL,
    CHANGED_CHIP, HIGH_LATCH, STUCK_FF, AMBIGUOUS_FF, MISMATCH, WRITE_PROTECT, CHANGED_FACTORY, CHANGED_FW2,
    BAD_SNAPSHOT, EDIT_RECEIPT, OPEN_SNAPSHOT, LOST_ACCESS, JUST_BEFORE_WREN, LATE_DATA, LATE_PROTECT, SHORT_HEADER, BAD_HEADER, BAD_HEADER_READ,
    LOST_AFTER_HEADER, BAD_SECOND, BAD_TAIL, BAD_FACTORY, VERIFY_SHORT, LOST_RESTORE, LAST_CLEANUP,
    /* Everything from here on must finish successfully. */
    PLACEHOLDER, KNOWN_16M, WINBOND, BLINK, LATE_CANCEL, RESUME, RESUME_HEADER, HUB_RESTART,
    COUNT
};
static enum scenario fault;
static mock device;
static bool device_open;
static unsigned probes,opens,closes,latches,wren_count,commands,full_passes;
static bool seen[SP_BASE/SP_PAGE],header_read,corrupted;
static uint64_t closed_ms;
static char snapshot[512],receipt[560];
static uint8_t *reference,*starting;
static void put_le(uint8_t *d,uint32_t n){for(unsigned i=0;i<4;i++)d[i]=(uint8_t)(n>>(8*i));}
static void outer(uint8_t *d){
    uint32_t crc=sp_crc32(d,SP_V107_SIZE-4);
    for(unsigned i=0;i<4;i++)d[SP_V107_SIZE-4+i]=(uint8_t)(crc>>(24-8*i));
}
static void make_factory(const uint8_t *image){
    reference=malloc(SP_LIMIT);CHECK(reference);
    memset(reference,0xff,SP_LIMIT);memcpy(reference,image,SP_BLOCK);
    memset(reference+SP_BLOCK,0x5a,SP_V107_SIZE-SP_BLOCK);
    put_le(reference+0x10000,0x30080);put_le(reference+0x1000c,0x41000);
    put_le(reference+0x10020,SP_V107_SIZE-4);
    put_le(reference+0x10014,sp_crc32(reference+0x30080,0x41000-0x30080));
    reference[SP_BASE-1]=0x39;outer(reference);
}

int sp_macos_describe(uint64_t id,sp_bridge *out){(void)id;(void)out;CHECK(false);return 0;}
int sp_macos_find_again(const sp_bridge *known,sp_bridge *out){
    CHECK(closes&&known->location==0x120011&&known->product[0]);
    *out=*known;out->registry=fault==BLINK?3:opens+1;return 1;
}
int sp_macos_list(void){CHECK(false);return -1;}
int sp_vli_cli(int argc,char **argv){(void)argc;(void)argv;return -1;}
uint32_t sp_macos_keep_awake(char *e,size_t z){(void)e;(void)z;return 1;}
void sp_macos_release_awake(uint32_t id){CHECK(id==1);}
int sp_macos_single_bridge(sp_bridge *out,char *e,size_t z){
    probes++;
    *out=(sp_bridge){.registry=1,.location=0x120011,.product="Test bridge",.serial="TEST-42"};
    if(fault==PLACEHOLDER)strcpy(out->serial,"0000000000000001");
    if(fault==WRONG_ROUTE)out->registry=3;
    if(fault==AMBIGUOUS||(fault==LOST_PAIR&&probes>4)){snprintf(e,z,"Ambiguous bridge.");return -1;}
    if(!closes||device.ms<closed_ms+100||fault==STAY_ON)return 1;
    if(fault==CANCEL&&device.ms>=closed_ms+3000)CHECK(!raise(SIGTERM));
    /* A request that lands while the returning bridge is being read. */
    if(fault==CANCEL_AT_RETURN&&device.ms>=closed_ms+10400)CHECK(!raise(SIGTERM));
    if(fault==BLINK){ /* The hub resets by itself before DC is unplugged. */
        uint64_t t=device.ms-closed_ms;
        if(t<1500||(t>=60000&&t<72000))return 0;
        out->registry=t<60000?2:3;return 1;
    }
    if(fault==ABSENT_TIMEOUT||device.ms<closed_ms+(fault==EARLY?5000:10400))return 0;
    if(fault!=OLD_ID)out->registry=2;
    if(fault==WRONG_PORT)out->location++;
    if(fault==WRONG_SERIAL)strcpy(out->serial,"TEST-44");
    if(fault==WRONG_PRODUCT)strcpy(out->product,"Different");
    return 1;
}

static ssize_t trace(void *ctx,uint8_t type,uint8_t req,uint16_t v,uint16_t index,void *data,uint16_t n,uint32_t timeout){
    mock *m=ctx;uint8_t *b=data;
    if(req==0xf6&&type==0x40&&index==0xffa2){
        if((fault==FIRST_CLEANUP&&opens==1)||(fault==LAST_CLEANUP&&opens==2))return -1;
    }
    if(fault==LOST_RESTORE&&req==0xb2&&n==7&&b[0]==0xb2&&b[5]==0xd7&&b[6]==0x70)
        return n; /* reported success, but the hardware did not restore the bit */
    if(req==0xb2&&n==7&&b[0]==0xb2&&b[5]==0xd7&&(b[6]&0x80)){
        CHECK(opens>=2&&full_passes==2&&m->ms-closed_ms>=10400);
        latches++;
    }
    if((req==0xb2||req==0xb7)&&n>=3&&b[0]==0x92&&b[1]==0x10){
        CHECK(b[2]!=0xd8&&b[2]!=0x01);
        if(b[2]==3){
            uint32_t a=address(b);
            if(a==0&&opens>=2){
                CHECK(latches==1);
                if(m->pages){
                    if(fault==VERIFY_SHORT)return n-1;
                    if(fault==BAD_TAIL)m->flash[SP_LIMIT-1]=0;
                    if(fault==BAD_FACTORY)m->flash[0]^=1;
                }
            }
            if(a==SP_LIMIT-SP_PAGE&&opens==1&&full_passes==1){
                if(fault==DISAGREE)m->flash[SP_LIMIT-1]=0;
                if(fault==INITIAL_SHORT)return n-1;
            }
            if(a==SP_BASE+SP_BLOCK&&commands==1&&!header_read){
                if(fault==BAD_HEADER_READ)return -1;
                if(fault==BAD_HEADER)m->flash[a+0x20]^=1;
            }
            if(a==SP_BASE&&commands==2&&fault==BAD_SECOND&&!corrupted){
                m->flash[a]^=1;corrupted=true;
            }
        }
        if(b[2]==6){
            CHECK(opens>=2&&full_passes==3&&latches==1);
            if(wren_count)CHECK(header_read);
            wren_count++;
        }
        if(b[2]==2){
            uint32_t a=address(b);
            CHECK(wren_count==commands+1&&a%SP_PAGE==0&&a>=SP_BASE&&a<SP_BASE+SP_BETA03_SIZE);
            CHECK(!seen[(a-SP_BASE)/SP_PAGE]);seen[(a-SP_BASE)/SP_PAGE]=true;
            if(!commands&&fault!=RESUME)CHECK(a==SP_BASE+SP_BLOCK);
            else CHECK(header_read&&a!=SP_BASE+SP_BLOCK);
            commands++;
        }
    }
    if(req==0xb8&&fault==SHORT_HEADER&&commands==1&&m->program_address==SP_BASE+SP_BLOCK+32)return n-1;
    ssize_t result=control(ctx,type,req,v,index,data,n,timeout);
    if(req==0xa9){
        if(m->read_address==SP_LIMIT){
            full_passes++;
            if(full_passes==3&&fault==LOST_ACCESS)m->reg4=0x70;
            if(full_passes==3&&fault==LATE_PROTECT)m->status=4;
            if(full_passes==3&&fault==LATE_DATA)m->flash[SP_BASE+SP_BLOCK+0x20]=0;
        }
        if(!commands&&full_passes==3&&fault==JUST_BEFORE_WREN&&m->read_address==SP_BASE+SP_BLOCK+SP_PAGE)
            m->reg4=0x70;
        if(commands==1&&m->read_address==SP_BASE+SP_BLOCK+SP_PAGE){
            header_read=true;
            if(fault==LOST_AFTER_HEADER)m->reg4=0x70;
        }
    }
    return result;
}

int sp_macos_open(uint64_t id,sp_macos *native,sp_transport *io,char *e,size_t z){
    CHECK(id==(opens&&fault==BLINK?3:opens+1)&&opens<(fault==HUB_RESTART?3:2));
    if(opens){
        CHECK(closes==opens&&full_passes==2&&!latches&&!wren_count);
        uint8_t *raw=NULL;size_t count=0;
        CHECK(!sp_load(snapshot,&raw,&count,SP_LIMIT,e,z));
        CHECK(count==SP_LIMIT&&!memcmp(raw,starting,SP_LIMIT));free(raw);
        CHECK(!sp_load(receipt,&raw,&count,1024,e,z));
        char text[1025];memcpy(text,raw,count);text[count]=0;free(raw);
        CHECK(strstr(text,"\"restorable\":false")&&strstr(text,test_pin)&&!strstr(text,"TEST-42"));
        CHECK(strstr(text,fault==KNOWN_16M?"C22018":fault==WINBOND?"EF4018":"C22017"));
        if(fault==OPEN_FAIL){snprintf(e,z,"Simulated open failure.");return -1;}
        if(fault==BAD_SNAPSHOT||fault==EDIT_RECEIPT){
            FILE *f=fopen(fault==BAD_SNAPSHOT?snapshot:receipt,"r+b");CHECK(f);
            int first=fgetc(f);CHECK(first!=EOF);rewind(f);CHECK(fputc(first^1,f)!=EOF);CHECK(!fclose(f));
        }
        if(fault==OPEN_SNAPSHOT)CHECK(!chmod(snapshot,0644));
        if(fault==LATE_CANCEL)CHECK(!raise(SIGTERM));
        if(fault==CHANGED_CHIP)device.jedec[2]=0x18;
        if(fault==HIGH_LATCH)device.reg4=0xf0;
        if(fault==STUCK_FF)device.reg4=0xff;
        if(fault==AMBIGUOUS_FF)device.reg4=0x7f;
        if(fault==MISMATCH)device.blocked_enable=true;
        if(fault==WRITE_PROTECT)device.status=4;
        if(fault==CHANGED_FACTORY)device.flash[SP_BASE-1]^=1;
        if(fault==CHANGED_FW2)device.flash[SP_LIMIT-1]=0;
    }
    CHECK(!device_open);device_open=true;opens++;native->registry=id;*io=(sp_transport){&device,trace,now,sleep_ms};return 0;
}
void sp_macos_close(sp_macos *native){
    if(!device_open)return; /* like the real one after a failed open */
    device_open=false;
    CHECK(native->registry==(fault==BLINK&&opens==2?3:opens));
    /* The first try after the power cycle finds a hub that restarts again. */
    device.fail_at=fault==HUB_RESTART&&opens==1?device.calls+5:0;if(!closes++)closed_ms=device.ms;
}

static unsigned test_cli_arguments(char **args){
    char *old;
    const struct {int index;char *value;} bad[]={
        {4,"0"},{4,"+1"},{4,"-1"},{4," 1"},{5,"--confirm"},{6,"ES07DC9"},{6,"ES07E30"},{6,"ES07D02"},
        {8,"unknown"},{9,"--backup"},{10,""},{11,"--confirm"},{12,"ES07DC9"},{13,"--force"}
    };
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++){
        old=args[bad[i].index];args[bad[i].index]=bad[i].value;
        CHECK(factory_cli(14,args)==2);args[bad[i].index]=old;
    }
    CHECK(factory_cli(13,args)==2);CHECK(factory_cli(15,args)==2);
    CHECK(!probes&&!opens&&!wren_count);
    return (unsigned)(sizeof bad/sizeof bad[0])+2;
}
static void run_case(char **args,const uint8_t *image,size_t n){
    sp_session s;setup(&device,&s,image,n);
    probes=opens=closes=latches=wren_count=commands=full_passes=0;
    closed_ms=0;corrupted=header_read=false;memset(seen,0,sizeof seen);
    memcpy(device.flash,reference,SP_LIMIT);
    sp_sha256(reference,SP_V107_SIZE,test_pin);
    CHECK(strcmp(test_pin,reported_pin));
    if(fault==BAD_CHIP)device.jedec[0]=0xef;
    if(fault==KNOWN_16M)device.jedec[2]=0x18;
    if(fault==WINBOND)memcpy(device.jedec,(uint8_t[]){0xef,0x40,0x18},3);
    if(fault==WRONG_PIN)strcpy(test_pin,reported_pin);
    if(fault==BAD_FOOTER)put_le(device.flash+0x10020,UINT32_MAX);
    if(fault==BAD_OUTER)device.flash[0x14000]^=1;
    if(fault==BAD_MAIN){device.flash[0x39000]^=1;outer(device.flash);}
    if(fault==BAD_LOADER){
        device.flash[20]^=1;outer(device.flash);sp_sha256(device.flash,SP_V107_SIZE,test_pin);
    }
    if(fault==DIRTY_TAIL)device.flash[SP_LIMIT-1]=0;
    uint8_t *slot=device.flash+SP_BASE;
    if(fault==FOREIGN_FW2||fault==RESUME){
        memcpy(slot+SP_BLOCK,image+SP_BLOCK,SP_PAGE);memcpy(slot,image,100*SP_PAGE);
        /* The page being written at the interruption: only some bits cleared. */
        for(unsigned i=0;i<SP_PAGE;i++)slot[100*SP_PAGE+i]=image[100*SP_PAGE+i]|(i%3?0xf0:0xff);
        if(fault==RESUME)header_read=true;
        else{
            unsigned i=0;while(!image[i])i++;
            slot[i]=0; /* a needed 1 bit is gone, only an erase could fix it */
        }
    }
    if(fault==RESUME_HEADER)memcpy(slot+SP_BLOCK,image+SP_BLOCK,0x22);
    memcpy(starting,device.flash,SP_LIMIT);
    if(fault==BAD_RECEIPT){
        char e[256];CHECK(!sp_save_exclusive(receipt,(const uint8_t *)"existing",8,e,sizeof e));
    }
    int result=factory_cli(14,args);
    bool good=fault==SUCCESS||fault>=PLACEHOLDER;
    CHECK(result==(good?0:1));
    CHECK(opens==closes&&!device.erases&&!device.invalid_writes);
    if(fault<=WRONG_ROUTE&&fault!=SUCCESS)CHECK(!opens);
    if(fault>=BAD_CHIP&&fault<=OPEN_FAIL)CHECK(opens==1&&!latches&&!commands);
    if(fault>=CHANGED_CHIP&&fault<=AMBIGUOUS_FF)CHECK(opens==2&&!latches);
    if(fault==MISMATCH)CHECK(latches==5);
    if(fault>=WRITE_PROTECT)CHECK(latches==1);
    if(fault>=AMBIGUOUS&&fault<=LATE_PROTECT)CHECK(!wren_count&&!commands);
    if(fault>=SHORT_HEADER&&fault<=LOST_AFTER_HEADER)CHECK(commands==1);
    if(fault==BAD_SECOND)CHECK(commands==2);
    if(good||fault==LAST_CLEANUP||fault==LOST_RESTORE){
        CHECK(full_passes==4&&header_read&&commands>2);
        CHECK(!memcmp(device.flash,reference,SP_BASE));
        CHECK(!memcmp(device.flash+SP_BASE,image,n));
        CHECK(!memcmp(device.flash+SP_BASE+n,reference+SP_BASE+n,SP_BASE-n));
    }
    if(fault!=FIRST_CLEANUP&&fault!=LAST_CLEANUP)
        CHECK(device.gpio[0]==0xa2&&device.gpio[1]==0x30);
    if(fault==LOST_RESTORE||fault==HIGH_LATCH)CHECK(device.reg4==0xf0&&device.reg426==0x22);
    else if(fault==STUCK_FF)CHECK(device.reg4==0xff&&device.reg426==0x22);
    else if(fault==AMBIGUOUS_FF)CHECK(device.reg4==0x7f&&device.reg426==0x22);
    else if(fault!=MISMATCH)CHECK(device.reg4==0x70&&device.reg426==0x22);
    if(fault==SUCCESS||fault>=BAD_RECEIPT)CHECK(!access(snapshot,F_OK)&&!access(receipt,F_OK));
    else CHECK(access(snapshot,F_OK)&&access(receipt,F_OK));
    if(!access(snapshot,F_OK))CHECK(!unlink(snapshot));
    if(!access(receipt,F_OK))CHECK(!unlink(receipt));
    free(device.flash);
}

/* Inject faults from the final JEDEC recheck through readback of both the
 * length page and the first payload page. Never contact a physical device.
 * A command accepted by the simulated chip can lose its acknowledgement. */
enum loss_mode { HOST_ERROR, SHORT_REPLY, ACK_LOST, DISCONNECTED, MODES };
static struct {
    bool counting,failed,absent;
    unsigned transfer,cut,wrens,programs,headers,last;
    enum loss_mode mode;
} wire;

static void count_after_compare(void *ctx,const char *phase,uint32_t at,uint32_t total){
    (void)ctx;
    if(!strcmp(phase,"Rechecking")&&at==total)wire.counting=true;
}

static ssize_t inject(void *ctx,uint8_t type,uint8_t req,uint16_t v,uint16_t index,
                      void *data,uint16_t n,uint32_t timeout){
    if(!wire.counting)return control(ctx,type,req,v,index,data,n,timeout);
    mock *m=ctx;uint8_t *b=data;
    wire.transfer++;
    if(wire.absent)return -1;
    if((req==0xb2||req==0xb7)&&n>=3&&b[0]==0x92&&b[1]==0x10){
        CHECK(b[2]!=0x01&&b[2]!=0xd8);
        if(b[2]==0x06){
            CHECK(!wire.failed);
            if(wire.wrens)CHECK(wire.headers==1);
            wire.wrens++;
        }
        if(b[2]==0x02){
            CHECK(!wire.failed&&wire.programs<2);
            if(!wire.programs)CHECK(address(b)==SP_BASE+SP_BLOCK);
            else CHECK(address(b)==SP_BASE&&wire.headers==1);
            wire.programs++;
        }
    }
    bool drop=wire.transfer==wire.cut;
    if(drop){
        wire.failed=true;
        if(wire.mode==HOST_ERROR)return -1;
        if(wire.mode==SHORT_REPLY)return n?n-1:1;
        if(wire.mode==DISCONNECTED){wire.absent=true;return -1;}
        CHECK(wire.mode==ACK_LOST);
    }
    ssize_t result=control(ctx,type,req,v,index,data,n,timeout);
    if(req==0xa9){
        if(wire.programs==1&&m->read_address==SP_BASE+SP_BLOCK+SP_PAGE)wire.headers++;
        if(wire.programs==2&&m->read_address==SP_BASE+SP_PAGE){
            wire.last=wire.transfer;
            if(!wire.cut)return -1; /* Bound the reference trace before page three. */
        }
    }
    return drop?-1:result;
}

static void run_cut(const uint8_t *image,size_t n,unsigned cut,enum loss_mode mode){
    sp_session s;mock m;setup(&m,&s,image,n);memcpy(m.flash,reference,SP_LIMIT);
    s.io.control=inject;s.v107_session=true;
    memset(&wire,0,sizeof wire);wire.cut=cut;wire.mode=mode;
    CHECK(!sp_begin(&s)&&!sp_flash_setup(&s));
    CHECK(sp_program_v107(&s,image,n,reference,SP_LIMIT,count_after_compare,NULL)<0);
    if(cut)CHECK(wire.failed);
    CHECK(!m.erases&&!m.invalid_writes&&wire.programs<=2&&wire.wrens<=2&&m.pages<=2);
    CHECK(!memcmp(m.flash,reference,SP_BASE));
    /* Whatever the cut left behind can be finished by a second run. */
    CHECK(fw2_accepts(m.flash+SP_BASE,image,n));
    CHECK(!memcmp(m.flash+SP_BASE+SP_PAGE,reference+SP_BASE+SP_PAGE,SP_BLOCK-SP_PAGE));
    uint32_t tail=SP_BASE+SP_BLOCK+SP_PAGE;
    CHECK(!memcmp(m.flash+tail,reference+tail,SP_LIMIT-tail));
    if(wire.programs>1)CHECK(wire.headers==1&&!memcmp(m.flash+SP_BASE+SP_BLOCK,image+SP_BLOCK,SP_PAGE));
    wire.counting=false;
    if(wire.absent)m.disconnected=true;
    int closed=sp_finish(&s);
    if(wire.absent)CHECK(closed&&s.cleanup_errors&&m.exit_gpio_calls>=2);
    else CHECK(!closed&&m.reg4==0x70&&m.reg426==0x22&&m.gpio[0]==0xa2&&m.gpio[1]==0x30);
    free(m.flash);
}

static unsigned transfer_faults(const uint8_t *image,size_t n){
    sp_sha256(reference,SP_V107_SIZE,test_pin);
    run_cut(image,n,0,HOST_ERROR);
    CHECK(wire.last&&wire.headers==1&&wire.programs==2);
    unsigned last=wire.last;
    for(unsigned cut=1;cut<=last;cut++)
        for(unsigned mode=0;mode<MODES;mode++)run_cut(image,n,cut,(enum loss_mode)mode);
    return last*MODES;
}

int main(int argc,char **argv){
    CHECK(argc==2);
    uint8_t *image=NULL;size_t n=0;char err[256]={0},dir[]="build/first-XXXXXX";
    CHECK(!sp_load(argv[1],&image,&n,SP_BASE,err,sizeof err));
    sp_image info;CHECK(!sp_validate_image(image,n,&info,err,sizeof err));
    CHECK(n==SP_BETA03_SIZE&&info.stock&&!strcmp(info.sha256,SP_BETA03_SHA256));
    CHECK(mkdtemp(dir));
    snprintf(snapshot,sizeof snapshot,"%s/first.snapshot",dir);
    snprintf(receipt,sizeof receipt,"%s.receipt.json",snapshot);
    char *args[]={"test","install-v107",argv[1],"--device","1","--auto-model","ES07D03",
        "--sha256",SP_BETA03_SHA256,"--snapshot",snapshot,"--label-confirm","ES07D03",
        "--acknowledge-no-restore","--extra",NULL};
    unsigned invalid=test_cli_arguments(args);
    make_factory(image);starting=malloc(SP_LIMIT);CHECK(starting);strcpy(test_pin,reported_pin);
    CHECK(sp_validate_v107_pair(reference,SP_LIMIT,image,n,err,sizeof err)<0&&strstr(err,"SHA256"));
    CHECK(sp_validate_v107_pair(NULL,SP_LIMIT,image,n,err,sizeof err)<0);
    CHECK(sp_validate_v107_pair(reference,SP_LIMIT-1,image,n,err,sizeof err)<0);
    CHECK(sp_validate_v107_pair(reference,SP_LIMIT,image,n-1,err,sizeof err)<0);
    CHECK(sp_validate_backup(reference,SP_LIMIT,&info,err,sizeof err)<0);
    CHECK(sp_validate_backup(reference+SP_BASE,SP_BASE,&info,err,sizeof err)<0);
    for(fault=SUCCESS;fault<COUNT;fault++){
        fprintf(stderr,"V107 scenario %d\n",fault);run_case(args,image,n);
    }
    unsigned failures=transfer_faults(image,n);
    CHECK(!rmdir(dir));free(reference);free(starting);free(image);
    printf("V107 first update: %d simulated sessions, %u invalid invocations and %u transfer faults passed. Synthetic factory data, no hardware.\n",COUNT,invalid,failures);
    return 0;
}
