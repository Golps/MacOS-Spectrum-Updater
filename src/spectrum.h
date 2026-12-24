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
/* The parts of Beta03 that a modified build must keep. The loader decides
 * whether FW2 may start. The components are copied into other chips. */
#define SP_BETA03_LOADER_SHA256 "5386154b866963e0f354c37605709d186f5c7eae9432401b1ac63eb80f43885b"
#define SP_BETA03_HEADER_SHA256 "d2214422c1640da71527915315934b9caf07d18caa507e98db376474b07cdf1b"
#define SP_BETA03_TABLE_SHA256 "bda64b3ea11f5873f859b0beeaf915021ab57e3e6c4494acf81cf3dd52f26094"
#define SP_BETA03_COMPONENTS_SHA256 "1d9743c02f3b1a89d052b0e6e33eee0b65b37be030de7da67eddd2f0634b39e3"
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
    bool transport_failed;  /* a USB request failed or came back short */
    bool access_refused;    /* every request arrived, the monitor kept the flash closed */
    bool write_started, write_verified;
    bool resume;            /* a reopened session continuing an unfinished write */
    bool repair;            /* the installed FW2 is already invalid */
    uint64_t begin_ms; /* monotonic start of ISP preflight, not USB discovery */
    uint8_t jedec[3];
    bool geometry_known;
    uint32_t flash_capacity; /* physical capacity; SP_LIMIT remains the FW2 bound */
    uint8_t pins[2], reg426, reg4, enabled_reg4;
    unsigned cleanup_errors;
} sp_session;
/* stock is set for a cataloged vendor release. custom is set for a modified
 * Beta03 that keeps everything the boot loader and the other chips rely on. */
typedef struct { size_t bytes, expanded_bytes; unsigned components; char sha256[65]; const char *stock; bool custom; } sp_image;
typedef void (*sp_progress)(void *, const char *, uint32_t, uint32_t);
int sp_validate_image(const uint8_t *, size_t, sp_image *, char *, size_t);
bool sp_fw2_all_ff(const uint8_t *, size_t);
/* The first block of every catalogued release is this one boot loader. */
bool sp_stock_loader(const uint8_t *, size_t);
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
/* Caller must already have durably saved the complete FW2. This engine
 * accepts only the FW2 interval and verifies every byte it erased. A block
 * that does not read back correctly is written again, up to three times. */
int sp_program(sp_session *, const uint8_t *, size_t, const uint8_t *, size_t, sp_progress, void *);
/* Recheck a complete, durable V107 snapshot against the reconnected monitor.
 * This entry point has no erase operation or restore mode. */
int sp_program_v107(sp_session *, const uint8_t *, size_t, const uint8_t *, size_t, sp_progress, void *);
int sp_restore(sp_session *, const uint8_t *, size_t, sp_progress, void *);
int sp_save_exclusive(const char *, const uint8_t *, size_t, char *, size_t);
int sp_load(const char *, uint8_t **, size_t *, size_t, char *, size_t);
#endif
