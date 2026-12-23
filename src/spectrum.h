#ifndef SPECTRUM_H
#define SPECTRUM_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#define SP_BASE 0x400000u
#define SP_LIMIT 0x800000u
#define SP_BLOCK 0x10000u
#define SP_PAGE 256u
/* First installation is a separate, single-source, single-target operation.
 * Neither the factory image nor a snapshot is a normal install/restore input. */
#define SP_V107_SIZE 0x145774u
#define SP_V107_SHA256 "f39c7e1ed524d18b758064d50580d384a6420110289152d3602c749f5f66d0e2"
#define SP_BETA03_SIZE 0x148474u
#define SP_BETA03_SHA256 "d9be1e1c7aad81813faa7490a200fe6cfb83d0f371169f4ff94b829ea64c5ce3"
typedef struct {
    void *context;
    ssize_t (*control)(void *, uint8_t, uint8_t, uint16_t, uint16_t, void *, uint16_t, uint32_t);
    uint64_t (*clock_ms)(void *);
    void (*sleep_ms)(void *, uint32_t);
} sp_transport;
typedef struct {
    sp_transport io;
    char error[256];
    bool pins_saved[2], isp_attempted, debug_attempted, step_attempted;
    bool reg426_saved, reg4_saved;
    bool flash_ready, v107_session, first_page_attempted;
    uint64_t begin_ms; /* monotonic start of ISP preflight, not USB discovery */
    uint8_t jedec[3];
    bool geometry_known;
    uint32_t flash_capacity; /* physical capacity; SP_LIMIT remains the FW2 bound */
    uint8_t pins[2], reg426, reg4, enabled_reg4;
    unsigned cleanup_errors;
} sp_session;
typedef struct { size_t bytes, expanded_bytes; unsigned components; char sha256[65]; const char *stock; } sp_image;
typedef void (*sp_progress)(void *, const char *, uint32_t, uint32_t);
int sp_validate_image(const uint8_t *, size_t, sp_image *, char *, size_t);
bool sp_fw2_all_ff(const uint8_t *, size_t);
int sp_validate_v107_pair(const uint8_t *, size_t, const uint8_t *, size_t, char *, size_t);
int sp_validate_backup(const uint8_t *, size_t, sp_image *, char *, size_t);
uint32_t sp_crc32(const uint8_t *, size_t);
uint16_t sp_crc16(const uint8_t *, size_t);
void sp_sha256(const uint8_t *, size_t, char out[65]);
int sp_request(sp_session *, uint8_t, uint8_t, uint16_t, uint16_t, void *, uint16_t);
int sp_begin(sp_session *);
int sp_check_scaler_signature(sp_session *);
int sp_finish(sp_session *);
int sp_read(sp_session *, uint32_t, uint8_t *, size_t, sp_progress, void *);
int sp_flash_setup(sp_session *);
/* Caller must already have durably backed up and verified the complete FW2.
 * This engine accepts only the FW2 interval and verifies all erased bytes.
 */
int sp_program(sp_session *, const uint8_t *, size_t, const uint8_t *, size_t, sp_progress, void *);
/* Recheck a complete, durable V107 snapshot against the reconnected monitor.
 * This entry point has no erase operation or restore mode. */
static inline bool sp_v107_geometry(const sp_session *s){
    return s->geometry_known && s->flash_capacity>=SP_LIMIT &&
           s->jedec[0]==0xc2 && s->jedec[1]==0x20 && (s->jedec[2]==0x17 || s->jedec[2]==0x18);
}
int sp_program_v107(sp_session *, const uint8_t *, size_t, const uint8_t *, size_t, sp_progress, void *);
int sp_restore(sp_session *, const uint8_t *, size_t, sp_progress, void *);
int sp_save_exclusive(const char *, const uint8_t *, size_t, char *, size_t);
int sp_load(const char *, uint8_t **, size_t *, size_t, char *, size_t);
#endif
