#include "write-session.h"
#include "first-update.h"
#include "vli-cli.h"
#include "known-firmware.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <signal.h>
#include <unistd.h>
static void usage(void){puts("Spectrum Updater 1.0.3 — macOS IPS firmware tool\n"
"  spectrum-updater inspect IMAGE.bin\n"
"  spectrum-updater inspect-usb HUB_OR_PD.bin\n"
"  spectrum-updater flash-usb HUB_OR_PD.bin --device REGISTRY_ID\n"
"        --auto-model MODEL --sha256 EXPECTED_HASH --backup NEW_BACKUP.bin\n"
"  spectrum-updater verify-usb HUB_OR_PD.bin --device REGISTRY_ID --auto-model MODEL\n"
"  spectrum-updater inspect-backup RAW_BACKUP.bin\n"
"  spectrum-updater devices\n"
"  spectrum-updater backup OUT.bin --device REGISTRY_ID --confirm ES07D03\n"
"  spectrum-updater verify IMAGE.bin --device REGISTRY_ID --confirm ES07D03\n"
"  spectrum-updater flash IMAGE.bin --device REGISTRY_ID --confirm ES07D03\n"
"                   --sha256 EXPECTED_HASH --backup NEW_BACKUP.bin\n"
"                   [--label-confirm ES07D03]\n"
"  spectrum-updater install-v107 BETA03.bin --device REGISTRY_ID --auto-model ES07D03\n"
"                   --sha256 EXPECTED_HASH --snapshot NEW_PRIVATE.snapshot\n"
"                   --label-confirm ES07D03 --acknowledge-no-restore\n"
"  spectrum-updater repair IMAGE.bin --device REGISTRY_ID --auto-model MODEL\n"
"                   --sha256 EXPECTED_HASH --snapshot NEW_PRIVATE.snapshot\n"
"                   --label-confirm MODEL --acknowledge-no-restore\n"
"  spectrum-updater install-custom MODIFIED_BETA03.bin --device REGISTRY_ID\n"
"                   --auto-model MODEL --sha256 EXPECTED_HASH --backup NEW_BACKUP.bin\n"
"                   --label-confirm MODEL --acknowledge-custom\n"
"  spectrum-updater replace-unlisted IMAGE.bin --device REGISTRY_ID\n"
"                   --auto-model MODEL --sha256 EXPECTED_HASH --backup NEW_BACKUP.bin\n"
"                   --label-confirm MODEL --acknowledge-unlisted\n"
"  spectrum-updater restore RAW_BACKUP.bin --device REGISTRY_ID --confirm ES07D03\n"
"                   --sha256 RAW_BACKUP_HASH --backup NEW_BACKUP.bin\n"
"App operations use --auto-model MODEL. Both modes verify installed firmware before writes.\n"
"Shared installed scaler images may also require --label-confirm MODEL before writing.\n"
"Automatic model verification requires a known compatible installed scaler image.\n"
"install-v107 requires factory V107, blank FW2 or its own unfinished write, and an explicit DC cycle.\n"
"repair writes stock firmware to a blank or damaged FW2 while the monitor runs its factory copy.\n"
"install-custom takes a Beta03 build whose loader and component data are still stock. It is untested by the vendor.\n"
"replace-unlisted writes stock firmware over a complete release the catalog does not know, such as Beta 2.\n"
"install-v107 cannot restore factory state. Loss of power or USB during writing can prevent boot.\n"
"inspect is offline; devices reads the OS registry. backup/verify enter ISP and\n"
"can interrupt the display. flash writes scaler FW2; flash-usb writes the paired hub/PD SPI.\n"
"No automatic device choice, driver seizure, privileged helper or root elevation.");}
static const char *option(int argc,char **argv,const char *name){for(int i=3;i<argc;i++)if(!strcmp(argv[i],name)&&i+1<argc)return argv[i+1];return NULL;}

static void progress(void *context,const char *phase,uint32_t done,uint32_t total){(void)context;printf("%s %u/%u\n",phase,done,total);fflush(stdout);}
static uint32_t le32(const uint8_t *p){return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static int current_image(const uint8_t *d,sp_image *info,char *err,size_t z){uint32_t footer=le32(d+0x10020);if(footer>SP_LIMIT-SP_BASE-4||footer<0x33880){snprintf(err,z,"Current FW2 footer invalid; cannot establish the read path. Nothing erased.");return -1;}return sp_validate_image(d,footer+4,info,err,z);}
static int backup_receipt(const char *path,const char *raw_hash,const char *source_hash,char *err,size_t z){
    char receipt_path[4096],receipt[256];
    int length=snprintf(receipt_path,sizeof receipt_path,"%s.receipt.json",path);
    if(length<0||(size_t)length>=sizeof receipt_path){snprintf(err,z,"Backup receipt path is too long. Nothing erased.");return -1;}
    length=snprintf(receipt,sizeof receipt,"{\"raw_sha256\":\"%s\",\"source_sha256\":\"%s\",\"bytes\":%u}\n",raw_hash,source_hash,SP_LIMIT-SP_BASE);
    if(length<0||(size_t)length>=sizeof receipt){snprintf(err,z,"Backup receipt could not be encoded. Nothing erased.");return -1;}
    return sp_save_exclusive(receipt_path,(const uint8_t *)receipt,(size_t)length,err,z);
}
/* A damaged FW2 cannot show which monitor this is or that reads can be
 * trusted. The factory copy can: it must be complete, and if it is a known
 * release it must belong to the model on the label. The loader falls back to
 * this same copy, so a repair never starts without a working one. */
static int check_factory_copy(sp_session *s,const char *model,char hash[65]){
    uint8_t page[SP_PAGE],*copy=NULL;
    if(sp_check_scaler_signature(s)||sp_read(s,SP_BLOCK,page,sizeof page,NULL,NULL))return -1;
    uint32_t footer=le32(page+0x20);int rc=-1;
    if(footer>=0x33880&&footer<=SP_BASE-4&&(copy=malloc(footer+4))){
        if(sp_read(s,0,copy,footer+4,progress,NULL)){free(copy);return -1;}
        sp_sha256(copy,footer+4,hash);
        if(sp_crc32(copy,footer+4)==0)rc=0;
    }
    free(copy);
    if(rc)snprintf(s->error,sizeof s->error,"The factory copy (FW1) is not a complete image. This write needs it as the fallback. Nothing erased.");
    else if(sp_profile_for_hash(hash)&&!sp_known_model(hash,model)){
        snprintf(s->error,sizeof s->error,"The factory copy (FW1) belongs to another model than %s. Nothing erased.",model);rc=-1;
    }else printf("Factory copy: complete, SHA256 %s\n",hash);
    return rc;
}
/* The damaged slot is kept as evidence. It is not a backup anyone can restore. */
static int save_damaged(const char *path,const uint8_t *saved,const char *factory,const char *target,char *err,size_t z){
    char digest[65],receipt_path[4096],receipt[512];
    sp_sha256(saved,SP_LIMIT-SP_BASE,digest);
    int length=snprintf(receipt_path,sizeof receipt_path,"%s.receipt.json",path);
    if(length<0||(size_t)length>=sizeof receipt_path){snprintf(err,z,"Snapshot receipt path is too long. Nothing erased.");return -1;}
    length=snprintf(receipt,sizeof receipt,"{\"kind\":\"damaged-fw2\",\"restorable\":false,\"bytes\":%u,\"raw_sha256\":\"%s\",\"factory_sha256\":\"%s\",\"target_sha256\":\"%s\"}\n",SP_LIMIT-SP_BASE,digest,factory,target);
    if(sp_save_exclusive(path,saved,SP_LIMIT-SP_BASE,err,z)||sp_save_exclusive(receipt_path,(const uint8_t *)receipt,(size_t)length,err,z))return -1;
    puts("Damaged FW2 saved privately. This is not a restorable backup.");fflush(stdout);
    return 0;
}
int main(int argc,char **argv){
    int usb_result=sp_vli_cli(argc,argv);if(usb_result>=0)return usb_result;
    if(argc==2&&!strcmp(argv[1],"devices"))return sp_macos_list()?1:0;
    if(argc<3){usage();return 2;}const char *cmd=argv[1],*file=argv[2];bool inspect=!strcmp(cmd,"inspect"),inspect_backup=!strcmp(cmd,"inspect-backup"),backup=!strcmp(cmd,"backup"),verify=!strcmp(cmd,"verify"),flash=!strcmp(cmd,"flash"),restore=!strcmp(cmd,"restore");
    bool first=!strcmp(cmd,"install-v107");
    /* A new, explicit verb. No extra flag can turn a normal install, restore,
       read or a failed validation into a first-update request. */
    if(first&&(argc!=14||strcmp(argv[3],"--device")||!argv[4][0]||
       strspn(argv[4],"0123456789")!=strlen(argv[4])||strcmp(argv[5],"--auto-model")||
       strcmp(argv[6],"ES07D03")||strcmp(argv[7],"--sha256")||
       strcmp(argv[8],SP_BETA03_SHA256)||strcmp(argv[9],"--snapshot")||!argv[10][0]||
       strcmp(argv[11],"--label-confirm")||strcmp(argv[12],"ES07D03")||
       strcmp(argv[13],"--acknowledge-no-restore"))){
        fprintf(stderr,"First update requires ES07D03 label confirmation, stock Beta03, a new snapshot and acknowledgement of no restore. Nothing sent.\n");
        return 2;
    }
    /* Three more explicit verbs, for the same reason. Custom firmware and a
       slot that does not identify its monitor each need their own consent. */
    bool custom=!strcmp(cmd,"install-custom"),repair=!strcmp(cmd,"repair"),unlisted=!strcmp(cmd,"replace-unlisted");
    if((custom||repair||unlisted)&&(argc!=14||strcmp(argv[3],"--device")||strcmp(argv[5],"--auto-model")||
       strcmp(argv[7],"--sha256")||strcmp(argv[9],repair?"--snapshot":"--backup")||!argv[10][0]||
       strcmp(argv[11],"--label-confirm")||strcmp(argv[12],argv[6])||
       strcmp(argv[13],repair?"--acknowledge-no-restore":unlisted?"--acknowledge-unlisted":"--acknowledge-custom"))){
        fprintf(stderr,"%s requires the model on the monitor label twice, the exact file SHA256, a new file path and its acknowledgement. Nothing sent.\n",cmd);
        return 2;
    }
    flash=flash||custom||repair||unlisted;
    if(!(inspect||inspect_backup||backup||verify||flash||restore||first)){usage();return 2;}char err[256]={0};uint8_t *image=NULL;size_t n=0;sp_image info={0};
    if(!backup){if(sp_load(file,&image,&n,SP_LIMIT-SP_BASE,err,sizeof err)||((restore||inspect_backup)?sp_validate_backup(image,n,&info,err,sizeof err):sp_validate_image(image,n,&info,err,sizeof err))){fprintf(stderr,"%s\n",err);free(image);return 1;}
        printf("Image: %s\nBytes: %zu\nSHA256: %s\nStock release: %s\nValidated: %s, %u components\nFlash interval: 0x%06X–0x%06X; %s %zu bytes\n",file,n,info.sha256,info.stock?info.stock:info.custom?"custom, modified Beta03":"experimental/unrecognized",info.custom?"outer/application CRC32, stock loader and stock component data":"outer/application CRC32, staged main-build CRC16 and component CRC16 values",info.components,SP_BASE,SP_BASE+(unsigned)n,first?"no erase, full-chip verification":"erase span",first?(size_t)SP_LIMIT:(n+SP_BLOCK-1)/SP_BLOCK*SP_BLOCK);fflush(stdout);}
    if(inspect||inspect_backup){free(image);return 0;}
    const char *device=option(argc,argv,"--device"),*manual_model=option(argc,argv,"--confirm"),*auto_model=option(argc,argv,"--auto-model"),*label_confirm=option(argc,argv,"--label-confirm"),*expected=option(argc,argv,"--sha256"),*out=option(argc,argv,repair?"--snapshot":"--backup");
    const char *model=auto_model?auto_model:manual_model;
    if(!device||!model||!sp_supported_model(model)||(auto_model&&manual_model)){fprintf(stderr,"An explicit registry ID and one supported IPS model-verification mode are required.\n");free(image);return 2;}
    sp_image target_info=info;
    if(!backup){
        if(restore&&current_image(image,&target_info,err,sizeof err)){fprintf(stderr,"Saved backup has no valid embedded firmware.\n");free(image);return 2;}
        if(!sp_installable_model(target_info.custom&&(custom||verify)?SP_BETA03_SHA256:target_info.sha256,model)){fprintf(stderr,"This target image is not in the selected IPS model catalog. Nothing sent.\n");free(image);return 2;}}
    errno=0;char *tail;unsigned long long id=strtoull(device,&tail,10);if(errno||!*device||*tail||!id){fprintf(stderr,"Invalid registry ID.\n");free(image);return 2;}
    if((flash||restore)&&(!expected||strcmp(expected,info.sha256)||!out||(flash&&!(custom?info.custom:info.stock!=NULL)))){fprintf(stderr,custom?"install-custom requires the exact SHA256, a new backup path and a modified Beta03 image.\n":"Flash/restore requires the exact SHA256, a new backup path, and a stock image for installation.\n");free(image);return 2;}
    if(first&&(n!=SP_BETA03_SIZE||!info.stock||strcmp(info.sha256,SP_BETA03_SHA256)||
       strcmp(info.sha256,expected)||!label_confirm||strcmp(label_confirm,"ES07D03")||
       !auto_model||strcmp(auto_model,"ES07D03")||access(argv[10],F_OK)==0)){
        fprintf(stderr,"First update requires stock Beta03 and a new private snapshot path. Nothing sent.\n");
        free(image);return 2;
    }
    /* Reserve an exclusive backup path before touching hardware. Defer content
       creation to the durable exclusive writer; never overwrite an old backup. */
    if(backup||flash||restore){const char *p=backup?file:out;if(access(p,F_OK)==0){fprintf(stderr,"Backup destination already exists. Nothing sent.\n");free(image);return 2;}}
    /* Serialize every ISP operation across app and CLI. The per-user lock is
       opened without following symlinks; flock automatically releases on exit. */
    char lock[4096];size_t dirlen=confstr(_CS_DARWIN_USER_TEMP_DIR,lock,sizeof lock);
    if(!dirlen||dirlen>=sizeof lock-24){fprintf(stderr,"Private macOS temporary directory unavailable.\n");free(image);return 1;}
    strcat(lock,"spectrum-updater.lock");int lockfd=open(lock,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK,0600);struct stat lockstat;
    if(lockfd<0||fstat(lockfd,&lockstat)||!S_ISREG(lockstat.st_mode)||lockstat.st_uid!=getuid()||lockstat.st_nlink!=1||flock(lockfd,LOCK_EX|LOCK_NB)){fprintf(stderr,"Another updater may be active, or private session lock failed.\n");if(lockfd>=0)close(lockfd);free(image);return 1;}
    /* Do not exit midway through an erase/program on terminal interrupt. A
       process kill, host crash or loss of power still cannot be prevented. */
    struct sigaction guarded={0},old_int,old_term,old_pipe;guarded.sa_handler=SIG_IGN;sigaction(SIGINT,&guarded,&old_int);sigaction(SIGTERM,&guarded,&old_term);sigaction(SIGPIPE,&guarded,&old_pipe);
    sp_macos native;sp_session s={0};int rc=1;
    uint32_t awake=sp_macos_keep_awake(err,sizeof err);if(!awake){fprintf(stderr,"%s\n",err);goto unlocked;}
    if(first){
        rc=sp_install_v107((uint64_t)id,image,n,argv[10],progress,NULL)?1:0;
        goto unlocked;
    }
    sp_bridge monitor={0};sp_macos_describe((uint64_t)id,&monitor);
    if(sp_macos_open((uint64_t)id,&native,&s.io,err,sizeof err)){fprintf(stderr,"%s\n",err);goto unlocked;}
    if(sp_begin(&s)){fprintf(stderr,"%s\n",s.error);goto cleanup;}
    printf("Flash profile: JEDEC %02X%02X%02X, %u MiB; firmware window 0x400000–0x800000.\n",s.jedec[0],s.jedec[1],s.jedec[2],s.flash_capacity/1048576u);fflush(stdout);
    uint8_t *saved=NULL;
    if(backup||flash||restore){size_t size=SP_LIMIT-SP_BASE;saved=malloc(size);uint8_t *second=malloc(size);if(!saved||!second){fprintf(stderr,"Out of memory.\n");free(second);goto free_backup;}
        if(sp_read(&s,SP_BASE,saved,size,progress,NULL)||sp_read(&s,SP_BASE,second,size,progress,NULL)){fprintf(stderr,"%s\n",s.error);free(second);goto free_backup;}
        if(memcmp(saved,second,size)){fprintf(stderr,"Independent FW2 reads differ; nothing erased.\n");free(second);goto free_backup;}free(second);
        sp_image installed={0};bool current_valid=current_image(saved,&installed,err,sizeof err)==0;
        if(repair){
            char factory[65];
            if(current_valid){fprintf(stderr,"FW2 holds a complete image and needs no repair. Use the normal installation. Nothing erased.\n");goto free_backup;}
            if(check_factory_copy(&s,model,factory)){fprintf(stderr,"%s\n",s.error);goto free_backup;}
            if(save_damaged(out,saved,factory,info.sha256,err,sizeof err)){fprintf(stderr,"%s\n",err);goto free_backup;}
            s.repair=true;goto write;
        }
        if(!current_valid){
            if(sp_fw2_all_ff(saved,size)){
                /* A stuck read path can return two identical all-ones windows.
                   Repeat the entry probe as a control, never as authorization. */
                if(sp_check_scaler_signature(&s)){
                    fprintf(stderr,"FW2 read check failed. Both 4 MiB reads returned only 0xFF. Scaler signature recheck failed: %s No backup saved. Nothing erased.\n",s.error);
                }else{
                    fprintf(stderr,"FW2 appears blank. Both 4 MiB reads returned only 0xFF. The update slot may be unused or unreadable. No backup saved. Nothing erased.\n");
                }
            }else{
                fprintf(stderr,"Current FW2 validation failed: %s\n",err);
            }
            goto free_backup;
        }
        /* A modified Beta03 fits the same models as stock Beta03. Like that
           shared image, it cannot tell them apart, so the label decides. */
        const char *profile=installed.custom?SP_BETA03_SHA256:installed.sha256;
        /* A complete release nobody pinned, such as a withdrawn beta. It cannot
           name its model, so the label and the factory copy have to. */
        bool outside=!installed.custom&&!sp_profile_for_hash(profile)&&sp_stock_loader(saved,size);
        if(unlisted){
            char factory[65];
            if(!outside){fprintf(stderr,"FW2 does not hold unlisted firmware with the stock boot loader. Use the normal installation. Nothing erased.\n");goto free_backup;}
            if(check_factory_copy(&s,model,factory)){fprintf(stderr,"%s\n",s.error);goto free_backup;}
        }else if(outside&&(flash||restore)){
            fprintf(stderr,"FW2 holds complete firmware outside the catalog, SHA256 %s. The normal installation cannot match it to a model. Nothing erased.\n",installed.sha256);goto free_backup;
        }
        if(!unlisted&&(flash||restore||auto_model)&&!sp_known_model(profile,model)){fprintf(stderr,"Automatic model identification could not recognize the installed firmware as a known compatible IPS release. Nothing erased. Keep the current firmware and retain this log.\n");goto free_backup;}
        if((flash||restore)&&(installed.custom||sp_label_confirmation_required(profile,target_info.custom?SP_BETA03_SHA256:target_info.sha256))&&(!label_confirm||strcmp(label_confirm,model))){
            fprintf(stderr,"The installed scaler image is shared across multiple physical model profiles. Confirm the model printed on the monitor label with --label-confirm %s before this model-specific write. Nothing erased.\n",model);
            goto free_backup;
        }
        if(label_confirm&&strcmp(label_confirm,model)){fprintf(stderr,"Physical model label confirmation does not match the selected model. Nothing erased.\n");goto free_backup;}
        if(!unlisted&&(flash||restore||auto_model))printf("Model profile verified: %s (exact compatible installed firmware match).\n",model);
        printf("Current FW2: %s, SHA256 %s\n",installed.stock?installed.stock:installed.custom?"custom, modified Beta03":"unrecognized but validated container",installed.sha256);
        if(sp_save_exclusive(backup?file:out,saved,size,err,sizeof err)){fprintf(stderr,"%s\n",err);goto free_backup;}char h[65];sp_sha256(saved,size,h);
        if(backup_receipt(backup?file:out,h,installed.sha256,err,sizeof err)){fprintf(stderr,"Backup receipt failed: %s\nNothing erased.\n",err);goto free_backup;}
        printf("Backup: %s\nBackup bytes: %zu\nBackup SHA256: %s\n",backup?file:out,size,h);fflush(stdout);
        if(backup){rc=0;goto free_backup;}
        if((restore&&!memcmp(saved,image,size))||(!restore&&!strcmp(installed.sha256,info.sha256))){printf("Requested firmware is already installed. No erase performed.\n");rc=0;goto free_backup;}
    }
    if(verify){uint8_t *readback=malloc(n);if(!readback){fprintf(stderr,"Out of memory.\n");goto free_backup;}if(sp_read(&s,SP_BASE,readback,n,progress,NULL)){fprintf(stderr,"%s\n",s.error);free(readback);goto free_backup;}if(memcmp(image,readback,n)){fprintf(stderr,"Installed FW2 differs from selected file.\n");free(readback);goto free_backup;}free(readback);puts("Byte-exact verification succeeded.");rc=0;goto free_backup;}
write:;
    sp_write_job job={&native,&s,&monitor,image,n,saved,restore,progress,NULL};
    if(sp_write_with_recovery(&job)){
        fprintf(stderr,"%s\n",s.error);
        if(s.write_started)fprintf(stderr,"FW2 is incomplete. After the power cycle the factory firmware is expected to start. Run repair to write FW2 again.\n");
        else fprintf(stderr,"No flash write started. Nothing erased.\n");
        goto free_backup;
    }
    puts("Programming and full erase-span readback succeeded.");rc=0;
free_backup: free(saved);
cleanup: if(sp_finish(&s)){fprintf(stderr,"Session cleanup errors: %u.\n",s.cleanup_errors);rc=1;}sp_macos_close(&native);puts("ISP session ended. Unplug monitor DC power for 10 seconds, then reconnect. If a secondary update appears, let it finish and power-cycle again. Factory fallback behavior has not been verified on this monitor.");
unlocked: sp_macos_release_awake(awake);sigaction(SIGINT,&old_int,NULL);sigaction(SIGTERM,&old_term,NULL);sigaction(SIGPIPE,&old_pipe,NULL);close(lockfd);free(image);return rc;
}
