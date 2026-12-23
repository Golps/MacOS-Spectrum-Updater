#ifndef SP_FIRST_UPDATE_H
#define SP_FIRST_UPDATE_H
#include "spectrum.h"
/* The CLI holds the exclusive session lock and macOS sleep assertion. */
int sp_install_v107(uint64_t,const uint8_t *,size_t,const char *,sp_progress,void *);
#endif
