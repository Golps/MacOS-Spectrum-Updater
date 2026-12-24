#ifndef SP_MACOS_H
#define SP_MACOS_H
#include "spectrum.h"
#include <IOKit/usb/IOUSBLib.h>
typedef struct { IOUSBDeviceInterface500 **usb; uint64_t registry; bool opened; } sp_macos;
typedef struct {
    uint64_t registry;
    uint32_t location;
    char product[256], serial[256];
} sp_bridge;
/* Return 1 for one directly paired bridge, 0 for absence, -1 on ambiguity
   or registry error. This check only enumerates, never opens the device. */
int sp_macos_single_bridge(sp_bridge *,char *,size_t);
/* Describe one bridge by registry ID. Return 1 if found, 0 if absent. */
int sp_macos_describe(uint64_t,sp_bridge *);
/* Find the bridge that came back on the same port with the same product and
   serial number. Return 1 for exactly one match, otherwise 0. */
int sp_macos_find_again(const sp_bridge *,sp_bridge *);
/* True on a MacBook whose lid is closed. */
bool sp_macos_lid_closed(void);
int sp_macos_list(void);
int sp_macos_open(uint64_t,sp_macos *,sp_transport *,char *,size_t);
int sp_macos_open_paired_hub(uint64_t,sp_macos *,sp_transport *,char *,size_t);
uint32_t sp_macos_keep_awake(char *,size_t);
void sp_macos_release_awake(uint32_t);
void sp_macos_close(sp_macos *);
#endif
