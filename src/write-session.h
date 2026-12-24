#ifndef SP_WRITE_SESSION_H
#define SP_WRITE_SESSION_H
#include "macos.h"
typedef struct {
    sp_macos *native;
    sp_session *session;       /* open, identified and already backed up */
    const sp_bridge *monitor;  /* where the session was opened */
    const uint8_t *image;
    size_t bytes;
    const uint8_t *saved;      /* the complete FW2 as it was read */
    bool restore;              /* image is a complete FW2 region */
    sp_progress progress;
    void *context;
} sp_write_job;
/* A monitor that just regained power can reset its hub again while the scaler
 * starts, so one failed attempt proves nothing. */
#define SP_STARTUP_LIMIT_MS (20u*1000u)
#define SP_RECONNECT_LIMIT_MS (10u*60u*1000u)
/* Find the monitor on its old port, open it and get flash access. Retries
 * until the limit while the scaler is not ready or USB keeps dropping. The
 * chip must match. On failure the device may still be open for cleanup. */
int sp_open_unlocked(const sp_bridge *,sp_macos *,sp_session *,const uint8_t jedec[3],uint32_t limit_ms);
/* Get flash access and write. If the monitor refuses access, guide the person
 * through a DC power cycle and use the short window after it. If USB fails
 * once writing has begun, wait for the same monitor and carry on. */
int sp_write_with_recovery(sp_write_job *);
#endif
