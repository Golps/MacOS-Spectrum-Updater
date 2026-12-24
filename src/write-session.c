/* The part of an installation, restore or repair between a saved backup and a
 * verified write. The engine in protocol.c only knows one open USB session.
 * This file decides when another one may be opened to finish the same write. */
#include "write-session.h"
#include "first-update.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void tell(const char *line){puts(line);fflush(stdout);}
static int fail(sp_session *s,const char *why){snprintf(s->error,sizeof s->error,"%s",why);return -1;}

int sp_open_unlocked(const sp_bridge *monitor,sp_macos *native,sp_session *s,const uint8_t jedec[3],uint32_t limit_ms){
    const sp_transport clock=s->io;
    const uint64_t start=clock.clock_ms(clock.context);
    char err[sizeof s->error]="The monitor did not come back.";
    for(;;){
        sp_bridge now={0};
        if(sp_macos_find_again(monitor,&now)&&!sp_macos_open(now.registry,native,&s->io,err,sizeof err)){
            s->transport_failed=s->access_refused=false;
            bool started=!sp_begin(s);
            if(started&&memcmp(jedec,s->jedec,sizeof s->jedec))
                return fail(s,"The flash chip is not the one seen before reconnecting. Stopped.");
            if(started&&!sp_flash_setup(s))return 0;
            /* Only a scaler that is not ready yet, or a hub that reset again
               while the scaler started, is worth another try. */
            if(started&&!s->transport_failed)return -1;
            snprintf(err,sizeof err,"%s",s->error);
            if(clock.clock_ms(clock.context)-start>=limit_ms)return -1;
            sp_macos_close(native);
        }else if(clock.clock_ms(clock.context)-start>=limit_ms)return fail(s,err);
        s->io=clock;
        clock.sleep_ms(clock.context,250);
    }
}

/* Nothing has been written when this runs. ad-walker, issue #3: factory V107
 * allows flash access only for a short time after DC power returns. */
static int access_after_power_cycle(sp_write_job *job){
    sp_session *s=job->session;sp_bridge again={0};
    const sp_transport clock=s->io;
    const bool repair=s->repair;
    uint8_t jedec[3];memcpy(jedec,s->jedec,sizeof jedec);
    if(!job->monitor->location)return -1;
    tell("Flash access refused by the running firmware. It may be granted right after a DC power cycle.");
    sp_finish(s);sp_macos_close(job->native);
    memset(s,0,sizeof *s);s->io=clock;s->repair=repair;
    char err[sizeof s->error]={0};
    if(sp_wait_for_cycle(job->monitor,&again,&clock,err,sizeof err))return fail(s,err);
    tell("Monitor detected again. Keep power and USB connected.");
    /* No other traffic before the enable: the window is short. */
    if(sp_open_unlocked(job->monitor,job->native,s,jedec,SP_STARTUP_LIMIT_MS))return -1;
    /* The backup must still describe this monitor before anything is erased. */
    uint8_t page[SP_PAGE];
    for(uint32_t at=0;at<SP_LIMIT-SP_BASE;at+=SP_PAGE){
        if(sp_read(s,SP_BASE+at,page,SP_PAGE,NULL,NULL))return -1;
        if(memcmp(page,job->saved+at,SP_PAGE))return fail(s,"FW2 differs from its saved copy after the power cycle. Nothing erased.");
        if(job->progress&&at%SP_BLOCK==0)job->progress(job->context,"Rechecking",at+SP_PAGE,SP_LIMIT-SP_BASE);
    }
    return 0;
}

/* Writing has begun, so FW2 is already incomplete and finishing it can only
 * help. With the cable out the scaler stays stopped. If the monitor lost power
 * instead, its factory copy starts and the write continues from there. */
static int reconnect(sp_write_job *job){
    sp_session *s=job->session;
    uint8_t jedec[3];memcpy(jedec,s->jedec,sizeof jedec);
    if(!job->monitor->location)return -1;
    fprintf(stderr,"%s\n",s->error);
    tell("USB connection lost while writing. Keep monitor power connected. Reconnect USB to the same port. The update continues by itself.");
    s->resume=true;
    for(unsigned refusals=0;refusals<600;refusals++){
        s->flash_ready=false;
        sp_macos_close(job->native);
        if(!sp_open_unlocked(job->monitor,job->native,s,jedec,SP_RECONNECT_LIMIT_MS)){
            tell("USB connection restored. Continuing the same write.");
            return 0;
        }
        if(!s->access_refused)return -1;
        /* The monitor restarted and its window has closed. A new DC cycle
           opens it again, and this loop then finds it. */
        if(!refusals)tell("Flash access refused after the restart. Unplug monitor DC power for 10 seconds, then reconnect it. The update continues by itself.");
        s->io.sleep_ms(s->io.context,1000);
    }
    return -1;
}

int sp_write_with_recovery(sp_write_job *job){
    sp_session *s=job->session;
    if(sp_flash_setup(s)&&(!s->access_refused||access_after_power_cycle(job)))return -1;
    for(unsigned drops=0;;drops++){
        int rc=job->restore?sp_restore(s,job->image,job->bytes,job->progress,job->context)
                           :sp_program(s,job->image,job->bytes,job->saved,SP_LIMIT-SP_BASE,job->progress,job->context);
        if(!rc)return 0;
        if(!s->write_started||!s->transport_failed||drops==5||reconnect(job))return -1;
    }
}
