/* Installation, repair and custom firmware through the real CLI, session code
 * and SPI engine, with a memory-only monitor. Three groups:
 *   power  every erase and page write can be the last one before power is lost
 *   cable  USB drops, resets and power cuts while the updater keeps running
 *   cli    complete command-line sessions
 * No USB device is opened. */
#define main existing_protocol_suite
#include "test_protocol.c"
#undef main
#include <signal.h>
#include <sys/stat.h>
#define le32 image_le32
#include "../src/image.c"
#undef le32
#define fail session_fail
#define tell session_tell
#include "../src/write-session.c"
#undef fail
#undef tell
#include "../src/first-update.c"
#define main updater_cli
#include "../src/main.c"
#undef main

static mock device;
static uint8_t *stock,*custom,*factory;      /* factory is the lower 4 MiB */
static size_t bytes;
static const sp_bridge monitor={7,0x120011,"Test bridge","TEST-42"};
static const uint32_t window=SP_LIMIT-SP_BASE;

/* ---- what the factory loader would start if power were lost now ---- */
static uint32_t crc_table[256];
static uint32_t fast_crc(const uint8_t *p,size_t n){uint32_t c=0;while(n--)c=(c<<8)^crc_table[(c>>24)^*p++];return c;}
static bool starts_fw2(const uint8_t *flash){
    uint32_t count=image_le32(flash+SP_BASE+SP_BLOCK+0x20)+4u;
    return count<=window&&!fast_crc(flash+SP_BASE,count);
}
static struct {bool on,armed;unsigned events,cut,checked,hazards;uint8_t *kept;} power;
static void examine(void){
    /* A slot can already be in a state the loader wrongly accepts. That is
       not the updater's doing, and its first erase has to end it. From then
       on only a finished image may start. */
    if(!power.armed)return;
    power.checked++;
    if(starts_fw2(device.flash)&&memcmp(device.flash+SP_BASE,power.kept,bytes))power.hazards++;
}
static ssize_t power_trace(void *ctx,uint8_t type,uint8_t req,uint16_t v,uint16_t index,void *data,uint16_t n,uint32_t timeout){
    mock *m=ctx;uint8_t *b=data;
    bool erase=req==0xb2&&n==6&&b[0]==0x92&&b[1]==0x10&&b[2]==0xd8,last=req==0xb9;
    if(!power.on||(!erase&&!last))return control(ctx,type,req,v,index,data,n,timeout);
    if(erase){
        /* Flash chips program a block to all zeros before they erase it. */
        uint32_t a=address(b);
        CHECK(a>=SP_BASE&&a<=SP_LIMIT-SP_BLOCK);
        uint8_t *old=malloc(SP_BLOCK);CHECK(old);memcpy(old,m->flash+a,SP_BLOCK);
        memset(m->flash+a,0,SP_BLOCK);examine();
        if(++power.events==power.cut){free(old);power.on=false;m->disconnected=true;return -1;}
        for(unsigned i=0;i<SP_BLOCK;i++)m->flash[a+i]=(uint8_t)(old[i]|(uint8_t)(i*37+a/SP_BLOCK));
        examine();memcpy(m->flash+a,old,SP_BLOCK);free(old);
    }
    ssize_t result=control(ctx,type,req,v,index,data,n,timeout);
    if(erase)power.armed=true;
    unsigned page=(m->pages-1)%5376u;
    if(erase||page<3||page%89==0||page>5372)examine();
    if(++power.events==power.cut){power.on=false;m->disconnected=true;return -1;}
    return result;
}

/* ---- the USB registry ---- */
enum absence { NEVER_LOST, REPLUGGED, POWER_CUT, POWER_CUT_LOCKED, GONE };
static struct {
    enum absence kind;bool lost,delivered,mid_page;
    uint64_t back,asked;
    unsigned at,count,opens,closes,refusals;uint64_t registry;
    bool open,counting;
} usb;
static bool locked;        /* the running firmware refuses flash access */
static bool cancel_wait,swap_flash,restart_once;
static uint64_t closed_at;static bool cycled;
static void lose(mock *m){
    usb.lost=true;usb.back=m->ms+(usb.kind==NEVER_LOST?0:5000);usb.registry++;
    if(usb.kind==GONE)usb.back=UINT64_MAX;
    if(usb.kind==POWER_CUT||usb.kind==POWER_CUT_LOCKED){
        /* Everything volatile is back at its power-on value. */
        m->programming=false;m->status=0;m->reg4=0x70;m->reg426=0x22;m->gpio[0]=0xa2;m->gpio[1]=0x30;
        m->second_step_bank=m->debug_address_selected=m->debug_ready=false;
        locked=usb.kind==POWER_CUT_LOCKED;m->blocked_enable=locked;usb.asked=m->ms+60000;
    }
}
static ssize_t cable_trace(void *ctx,uint8_t type,uint8_t req,uint16_t v,uint16_t index,void *data,uint16_t n,uint32_t timeout){
    mock *m=ctx;uint8_t *b=data;
    if(usb.lost)return -1;
    /* A page left open must be closed before anything else is sent. */
    if(m->programming&&req==0xb2&&n>=2&&b[0]==0x92&&b[1]!=0x12)CHECK(n==6&&!memcmp(b+1,"MSTAR",5));
    if(m->erases)usb.counting=true;
    if(usb.counting&&++usb.count==usb.at){
        usb.mid_page=m->programming;
        if(usb.delivered)control(ctx,type,req,v,index,data,n,timeout);
        lose(m);return -1;
    }
    return control(ctx,type,req,v,index,data,n,timeout);
}
static bool present(void){
    if(usb.lost&&device.ms<usb.back)return false;
    /* Locked: only a second DC cycle, a minute later, opens the window. */
    if(usb.kind==POWER_CUT_LOCKED&&locked&&device.ms>=usb.asked){locked=device.blocked_enable=false;usb.registry++;}
    return true;
}
int sp_macos_describe(uint64_t id,sp_bridge *out){*out=monitor;return id==monitor.registry;}
int sp_macos_find_again(const sp_bridge *known,sp_bridge *out){
    CHECK(!strcmp(known->serial,monitor.serial)&&known->location==monitor.location);
    if(!present())return 0;
    *out=monitor;out->registry=usb.registry;return 1;
}
int sp_macos_single_bridge(sp_bridge *out,char *e,size_t z){
    (void)e;(void)z;uint64_t gone=device.ms-closed_at;
    *out=monitor;CHECK(!usb.open);
    if(gone<2000)return 1;
    if(cancel_wait)CHECK(!raise(SIGTERM));
    if(gone<13000)return 0;
    if(!cycled){cycled=true;usb.registry++;locked=device.blocked_enable=false;if(swap_flash)device.flash[SP_LIMIT-1]^=1;}
    out->registry=usb.registry;return 1;
}
int sp_macos_open(uint64_t id,sp_macos *native,sp_transport *io,char *e,size_t z){
    (void)e;(void)z;CHECK(!usb.open&&id==usb.registry&&present());
    usb.open=true;usb.lost=false;usb.opens++;native->registry=id;
    *io=(sp_transport){&device,cable_trace,now,sleep_ms};
    if(restart_once&&cycled){restart_once=false;device.fail_at=device.calls+4;}else device.fail_at=0;
    return 0;
}
void sp_macos_close(sp_macos *native){(void)native;if(!usb.open)return;usb.open=false;usb.closes++;closed_at=device.ms;}
int sp_macos_list(void){CHECK(false);return -1;}
int sp_vli_cli(int argc,char **argv){(void)argc;(void)argv;return -1;}
uint32_t sp_macos_keep_awake(char *e,size_t z){(void)e;(void)z;return 1;}
void sp_macos_release_awake(uint32_t id){CHECK(id==1);}

static void fresh(const uint8_t *fw2,size_t n){
    sp_session unused;free(device.flash);setup(&device,&unused,stock,bytes);
    memcpy(device.flash,factory,SP_BASE);memset(device.flash+SP_BASE,0xff,window);
    memcpy(device.flash+SP_BASE,fw2,n);
    memset(&usb,0,sizeof usb);usb.registry=monitor.registry;
    locked=cancel_wait=swap_flash=restart_once=cycled=false;closed_at=0;
    memset(&power,0,sizeof power);
}
static void finished(const uint8_t *target,const uint8_t *before){
    size_t span=(bytes+SP_BLOCK-1)/SP_BLOCK*SP_BLOCK;
    CHECK(!device.invalid_writes&&!memcmp(device.flash,factory,SP_BASE));
    CHECK(!memcmp(device.flash+SP_BASE,target,bytes));
    if(before)CHECK(!memcmp(device.flash+SP_BASE+bytes,before+bytes,window-bytes));
    else for(size_t i=span;i<window;i++)CHECK(device.flash[SP_BASE+i]==0xff);
}

/* ---- power: start states, then a cut at chosen moments and a repair ---- */
static int engine(const uint8_t *target,bool repair,unsigned cut){
    uint8_t *before=malloc(window);CHECK(before);memcpy(before,device.flash+SP_BASE,window);
    sp_session s={0};s.io=(sp_transport){&device,power_trace,now,sleep_ms};s.repair=repair;
    CHECK(!sp_begin(&s)&&!sp_flash_setup(&s));
    memset(&power,0,sizeof power);power.on=true;power.cut=cut;power.armed=!repair||!starts_fw2(device.flash);power.kept=(uint8_t *)target;
    int rc=sp_program(&s,target,bytes,before,window,NULL,NULL);
    power.on=false;CHECK(!power.hazards);
    if(!rc){finished(target,before);CHECK(starts_fw2(device.flash)&&!sp_finish(&s)&&device.gpio[0]==0xa2);}
    free(before);return rc;
}
static unsigned power_tests(void){
    unsigned runs=0;
    for(unsigned start=0;start<8;start++){
        fresh(stock,bytes);uint8_t *fw2=device.flash+SP_BASE;
        if(start==1)memset(fw2,0xff,window);
        if(start==2){memset(fw2,0xff,window);memset(fw2,0,3);CHECK(starts_fw2(device.flash));}
        if(start==3)memset(fw2,0,window);
        if(start==4)memset(fw2+10*SP_BLOCK,0xff,window-10*SP_BLOCK);
        if(start==5)memset(fw2,0xff,SP_BLOCK);
        if(start==6)memset(fw2+SP_BLOCK,0xff,SP_BLOCK);
        if(start==7){for(uint32_t i=0;i<window;i++)fw2[i]=(uint8_t)(i*2654435761u>>13);memset(fw2,0,16);memcpy(fw2+SP_BLOCK+0x20,"\5\0\0\0",4);CHECK(starts_fw2(device.flash));}
        CHECK(!engine(custom,start!=0,0)&&power.checked>100);runs++;
    }
    /* 21 erases and 5376 pages. Cut inside each erase, after it, and between
       pages, then let a new session repair what is left. */
    unsigned events=0;fresh(stock,bytes);CHECK(!engine(custom,false,0));events=power.events;
    for(unsigned cut=1;cut<=events;cut+=cut<50?3:cut<5400?467:1){
        fresh(stock,bytes);CHECK(engine(custom,false,cut)<0);
        CHECK(!starts_fw2(device.flash)||!memcmp(device.flash+SP_BASE,custom,bytes));
        uint8_t *left=malloc(window);CHECK(left);memcpy(left,device.flash+SP_BASE,window);
        fresh(left,window);free(left);
        CHECK(!engine(stock,true,0));runs+=2;
    }
    return runs;
}

/* ---- cable ---- */
static int with_job(sp_session *s,const uint8_t *before){
    sp_macos native={0};char e[256];
    CHECK(!sp_macos_open(monitor.registry,&native,&s->io,e,sizeof e)&&!sp_begin(s));
    sp_write_job job={&native,s,&monitor,custom,bytes,before,false,NULL,NULL};
    return sp_write_with_recovery(&job);
}
static unsigned cable_tests(void){
    unsigned runs=0,open_pages=0;uint8_t *before=malloc(window);CHECK(before);
    fresh(stock,bytes);memcpy(before,device.flash+SP_BASE,window);
    sp_session s={0};CHECK(!with_job(&s,before)&&usb.opens==1);unsigned total=usb.count;CHECK(!sp_finish(&s));
    static const unsigned near[]={1,2,3,4,5,6,9,2823,2824,2825,2826,2827,2828,2830,2834,2835,2836,2837,2838,2840};
    for(unsigned i=0;i<44;i++){
        unsigned at=i<20?near[i]:i<43?2841+(i-20)*((total-2841)/23)+i*7%23:total-1;
        for(unsigned kind=NEVER_LOST;kind<=POWER_CUT_LOCKED;kind++){
            if(kind==POWER_CUT_LOCKED&&i%11)continue;
            fresh(stock,bytes);usb.at=at;usb.kind=(enum absence)kind;usb.delivered=(i+kind)%2;
            s=(sp_session){0};int rc=with_job(&s,before);
            if(rc)fprintf(stderr,"drop at %u, kind %u: %s\n",at,kind,s.error);
            CHECK(!rc);
            CHECK(usb.opens>=2&&s.write_verified&&!s.error[0]);
            open_pages+=usb.mid_page;finished(custom,before);
            CHECK(!sp_finish(&s)&&device.gpio[0]==0xa2&&device.gpio[1]==0x30&&device.reg4==0x70);runs++;
        }
    }
    CHECK(open_pages>5);
    /* Never comes back: stop after ten minutes, with the slot still safe. */
    fresh(stock,bytes);usb.at=4000;usb.kind=GONE;s=(sp_session){0};
    CHECK(with_job(&s,before)<0&&strstr(s.error,"did not come back")&&device.ms>=600000&&device.ms<700000);
    CHECK(!starts_fw2(device.flash)&&sp_finish(&s)<0&&s.cleanup_errors);runs++;
    free(before);return runs;
}

/* ---- cli ---- */
static char folder[]="build/write-XXXXXX",stock_path[64],custom_path[64],saved_path[64];
static char stock_sha[65],custom_sha[65];
static void put(const char *path,const uint8_t *d,size_t n){char e[256];CHECK(!sp_save_exclusive(path,d,n,e,sizeof e));}
static int run(const char *verb,const char *file,const char *sha,const char *model){
    bool repair=!strcmp(verb,"repair"),unlisted=!strcmp(verb,"replace-unlisted"),special=repair||unlisted||!strcmp(verb,"install-custom");
    char *args[]={"test",(char *)verb,(char *)file,"--device","7","--auto-model",(char *)model,"--sha256",(char *)sha,
        repair?"--snapshot":"--backup",saved_path,"--label-confirm",(char *)model,
        repair?"--acknowledge-no-restore":unlisted?"--acknowledge-unlisted":"--acknowledge-custom",NULL};
    int rc=updater_cli(special?14:13,args);CHECK(!usb.open&&usb.opens==usb.closes);return rc;
}
static bool saved(bool expect){
    char receipt[96];snprintf(receipt,sizeof receipt,"%s.receipt.json",saved_path);
    bool there=!access(saved_path,F_OK)&&!access(receipt,F_OK);CHECK(there==expect);
    unlink(saved_path);unlink(receipt);return there;
}
static void patched(uint8_t *copy,uint32_t at){
    memcpy(copy,stock,bytes);copy[at]^=1;
    uint32_t inner=sp_crc32(copy+0x30080,0x124d11-0x30080);for(unsigned i=0;i<4;i++)copy[0x10014+i]=(uint8_t)(inner>>(8*i));
    uint32_t outer=sp_crc32(copy,bytes-4);for(unsigned i=0;i<4;i++)copy[bytes-4+i]=(uint8_t)(outer>>(24-8*i));
}
static unsigned cli_tests(void){
    unsigned runs=0;char e[512];sp_image info;
    snprintf(stock_path,sizeof stock_path,"%s/stock.bin",folder);snprintf(custom_path,sizeof custom_path,"%s/custom.bin",folder);
    snprintf(saved_path,sizeof saved_path,"%s/saved.bin",folder);
    put(stock_path,stock,bytes);put(custom_path,custom,bytes);sp_sha256(stock,bytes,stock_sha);sp_sha256(custom,bytes,custom_sha);
    /* What counts as custom: the main program and the standby controller. */
    uint8_t *copy=malloc(bytes);CHECK(copy);
    const struct {uint32_t at;bool good;const char *why;} edits[]={
        {0x12000,true,""},{0x22000,true,""},{0x31000,true,""},{0x0,false,"boot loader"},{0x9000,false,"boot loader"},
        {0x10020,false,"image header"},{0x10064,false,"image header"},{0x1000c,false,"image header"},{0x311ca,false,"image header"},
        {0x32090,false,"other chips"},{0x130000,false,"other chips"},{0x148468,false,"other chips"},{0x311c7,false,"main program"}};
    for(unsigned i=0;i<sizeof edits/sizeof edits[0];i++){
        patched(copy,edits[i].at);int rc=sp_validate_image(copy,bytes,&info,e,sizeof e);
        /* A foreign but intact container is readable. It is never installable. */
        CHECK((!rc&&info.custom)==edits[i].good&&(rc||!info.stock));
        if(rc)CHECK(strstr(e,edits[i].why));
        else if(!info.custom)CHECK(!sp_installable_model(info.sha256,"ES07D03"));
        runs++;
    }
    patched(copy,0x12000);copy[bytes-1]^=1;CHECK(sp_validate_image(copy,bytes,&info,e,sizeof e)<0&&strstr(e,"CRC32"));
    CHECK(sp_validate_image(custom,bytes-1,&info,e,sizeof e)<0);
    CHECK(!sp_validate_image(stock,bytes,&info,e,sizeof e)&&info.stock&&!info.custom);free(copy);

    /* Custom in, and back to stock. Only its own verb accepts it. */
    fresh(stock,bytes);CHECK(run("flash",custom_path,custom_sha,"ES07D03")==2&&!usb.opens);saved(false);
    CHECK(run("install-custom",stock_path,stock_sha,"ES07D03")==2&&!usb.opens);
    CHECK(run("install-custom",custom_path,custom_sha,"ES07D02")==2&&!usb.opens);
    CHECK(run("install-custom",custom_path,stock_sha,"ES07D03")==2&&!usb.opens);
    CHECK(run("install-custom",custom_path,custom_sha,"ES07DC9")==0);finished(custom,NULL);saved(true);
    CHECK(run("verify",custom_path,custom_sha,"ES07D03")==0);
    fresh(custom,bytes);CHECK(run("flash",stock_path,stock_sha,"ES07E30")==0);finished(stock,NULL);saved(true);
    fresh(custom,bytes);CHECK(run("flash",stock_path,stock_sha,"ES07D02")==2&&!usb.opens);
    fresh(custom,bytes);CHECK(run("install-custom",custom_path,custom_sha,"ES07D03")==0&&!device.erases);saved(true);
    {   /* A custom build says nothing about the model, so the label must. */
        char *args[]={"test","flash",stock_path,"--device","7","--auto-model","ES07D03","--sha256",stock_sha,"--backup",saved_path};
        fresh(custom,bytes);CHECK(updater_cli(11,args)==1&&!device.erases);saved(false);
        char *bare[]={"test","install-custom",custom_path,"--device","7","--auto-model","ES07D03","--sha256",custom_sha,"--backup",saved_path,"--label-confirm","ES07D03"};
        CHECK(updater_cli(13,bare)==2);
    }
    runs+=11;
    /* Repair needs a broken slot, a complete factory copy and the label. */
    for(unsigned damage=0;damage<5;damage++){
        fresh(stock,bytes);uint8_t *fw2=device.flash+SP_BASE;
        if(damage==0)memset(fw2,0xff,window);
        if(damage==1)memset(fw2,0xff,4*SP_BLOCK);
        if(damage==2)fw2[0x50000]^=1;
        if(damage==3)memset(fw2,0,window);
        if(damage==4)memset(fw2+9*SP_BLOCK+77,0xff,window-9*SP_BLOCK-77);
        uint8_t *was=malloc(window);CHECK(was);memcpy(was,fw2,window);
        CHECK(run("flash",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
        usb.opens=usb.closes=0;
        CHECK(run("repair",stock_path,stock_sha,"ES07D03")==0);finished(stock,was);
        uint8_t *kept;size_t n;CHECK(!sp_load(saved_path,&kept,&n,window,e,sizeof e)&&n==window&&!memcmp(kept,was,window));
        free(kept);free(was);saved(true);runs+=2;
    }
    fresh(stock,bytes);CHECK(run("repair",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
    fresh(stock,bytes);device.flash[SP_BASE]^=1;device.flash[0x90000]^=1;
    CHECK(run("repair",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
    fresh(stock,bytes);device.flash[SP_BASE]^=1;CHECK(run("repair",custom_path,custom_sha,"ES07D03")==2&&!usb.opens);
    fresh(stock,bytes);device.flash[SP_BASE]^=1;memcpy(device.flash,stock,bytes);
    CHECK(run("repair",stock_path,stock_sha,"ES07E30")==0);saved(true);runs+=5;
    /* Complete firmware the catalog does not know, such as Beta 2. Only
       its own verb replaces it. 0x10060 is outside every inner checksum. */
    uint8_t *beta2=malloc(bytes);CHECK(beta2);patched(beta2,0x10060);
    fresh(beta2,bytes);CHECK(!sp_validate_image(beta2,bytes,&info,e,sizeof e)&&!info.stock&&!info.custom);
    CHECK(run("flash",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
    fresh(beta2,bytes);CHECK(run("repair",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
    fresh(beta2,bytes);CHECK(run("install-custom",custom_path,custom_sha,"ES07D03")==1&&!device.erases);saved(false);
    fresh(beta2,bytes);CHECK(run("replace-unlisted",custom_path,custom_sha,"ES07D03")==2&&!usb.opens);
    CHECK(run("replace-unlisted",stock_path,stock_sha,"ES07D02")==2&&!usb.opens);
    {   char *bare[]={"test","replace-unlisted",stock_path,"--device","7","--auto-model","ES07D03","--sha256",stock_sha,"--backup",saved_path,"--label-confirm","ES07D03","--acknowledge-custom"};
        CHECK(updater_cli(14,bare)==2&&!usb.opens);}
    CHECK(run("replace-unlisted",stock_path,stock_sha,"ES07D03")==0);finished(stock,NULL);
    {   uint8_t *kept;size_t n;CHECK(!sp_load(saved_path,&kept,&n,window,e,sizeof e)&&n==window&&!memcmp(kept,beta2,bytes));free(kept);}
    saved(true);
    /* Known firmware, a foreign loader, or no factory copy to fall back on. */
    fresh(stock,bytes);CHECK(run("replace-unlisted",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
    fresh(custom,bytes);CHECK(run("replace-unlisted",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
    {   uint8_t *foreign=malloc(bytes);CHECK(foreign);patched(foreign,0x9000);
        CHECK(!sp_validate_image(foreign,bytes,&info,e,sizeof e)&&!info.stock&&!info.custom);
        fresh(foreign,bytes);CHECK(run("replace-unlisted",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
        fresh(foreign,bytes);CHECK(run("flash",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);free(foreign);}
    fresh(beta2,bytes);device.flash[0x90000]^=1;CHECK(run("replace-unlisted",stock_path,stock_sha,"ES07D03")==1&&!device.erases);saved(false);
    /* A lost cable resumes here as well. */
    fresh(beta2,bytes);usb.at=4000;usb.kind=REPLUGGED;
    CHECK(run("replace-unlisted",stock_path,stock_sha,"ES07D03")==0&&usb.opens==2);finished(stock,NULL);saved(true);
    free(beta2);runs+=13;
    /* Refused flash access: a guided DC cycle, then the same checks again. */
    for(unsigned kind=0;kind<4;kind++){
        fresh(stock,bytes);locked=device.blocked_enable=true;
        cancel_wait=kind==1;swap_flash=kind==2;restart_once=kind==3;
        int rc=run("install-custom",custom_path,custom_sha,"ES07D03");
        CHECK(rc==(kind==1||kind==2));
        if(rc)CHECK(!device.erases&&!device.pages);else finished(custom,NULL);
        CHECK(usb.opens==(kind==1?1u:kind==3?3u:2u)&&cycled==(kind!=1));saved(true);runs++;
    }
    /* A chip that never takes one page, and one that fails only once. */
    fresh(stock,bytes);device.corrupt_program=true;unsigned at=0x60000;while(!custom[at])at++;
    device.image_bytes=at-17;
    CHECK(run("install-custom",custom_path,custom_sha,"ES07D03")==1);
    CHECK(device.erases==23&&device.gpio[0]==0xa6&&device.reg4==0xf0&&!starts_fw2(device.flash));saved(true);
    fresh(stock,bytes);device.fail_erase_number=3;device.fail_erase_poll=false;
    CHECK(run("install-custom",custom_path,custom_sha,"ES07D03")==0);finished(custom,NULL);CHECK(usb.opens==2);saved(true);
    runs+=2;
    unlink(stock_path);unlink(custom_path);return runs;
}

int main(int argc,char **argv){
    CHECK(argc==2||argc==3);char err[512];const char *only=argc==3?argv[2]:"";
    for(unsigned i=0;i<256;i++){uint32_t c=i<<24;for(unsigned b=0;b<8;b++)c=(c<<1)^((c>>31)*0x04c11db7u);crc_table[i]=c;}
    CHECK(!sp_load(argv[1],&stock,&bytes,window,err,sizeof err)&&bytes==SP_BETA03_SIZE);
    custom=malloc(bytes);factory=malloc(SP_BASE);CHECK(custom&&factory);
    patched(custom,0x1a000);
    /* A factory image the catalog does not know, like the real ones. */
    memset(factory,0xff,SP_BASE);memcpy(factory,stock,bytes);factory[0x145000]^=1;
    uint32_t crc=sp_crc32(factory,bytes-4);for(unsigned i=0;i<4;i++)factory[bytes-4+i]=(uint8_t)(crc>>(24-8*i));
    CHECK(mkdtemp(folder));
    unsigned a=0,b=0,c=0;
    if(!*only||!strcmp(only,"power"))a=power_tests();
    if(!*only||!strcmp(only,"cable"))b=cable_tests();
    if(!*only||!strcmp(only,"cli"))c=cli_tests();
    CHECK(!rmdir(folder));free(device.flash);free(stock);free(custom);free(factory);
    printf("Write sessions: %u power-loss, %u USB and %u command-line cases passed. No hardware.\n",a,b,c);
    return 0;
}
