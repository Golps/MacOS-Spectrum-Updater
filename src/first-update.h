#ifndef SP_FIRST_UPDATE_H
#define SP_FIRST_UPDATE_H
#include "macos.h"
/* Ask for a DC power cycle and wait for the same monitor to come back on the
 * same port with a new registry ID. The USB device must be closed. Nothing has
 * been written yet, so SIGINT and SIGTERM cancel the wait. */
int sp_wait_for_cycle(const sp_bridge *,sp_bridge *,const sp_transport *,char *,size_t);
/* The CLI holds the exclusive session lock and macOS sleep assertion. */
int sp_install_v107(uint64_t,const uint8_t *,size_t,const char *,sp_progress,void *);
#endif
