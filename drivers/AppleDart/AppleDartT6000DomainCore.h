/* SPDX-License-Identifier: MIT */
#ifndef NTASI_APPLE_DART_T6000_DOMAIN_CORE_H
#define NTASI_APPLE_DART_T6000_DOMAIN_CORE_H

/*
 * T6000-class DART (M1 Pro/Max dart-apcie0, j316c): the read-only adoption gate for the SID-1
 * domain the loader armed (NWH2 ABI v3), and the SID-1 TLB flush. Register map from Aura
 * src/dart.c (inherited m1n1, MIT) and Linux drivers/iommu/apple-dart.c (t8020/t6000 layout).
 * Failure modes: FAILURE-MODES-T6000.md.
 */

#include <stddef.h>
#include <stdint.h>

#define NTASI_DART_T6000_STREAM_COMMAND_OFFSET 0x0020u
#define NTASI_DART_T6000_STREAM_SELECT_OFFSET 0x0034u
#define NTASI_DART_T6000_ERROR_OFFSET 0x0040u
#define NTASI_DART_T6000_CONFIG_OFFSET 0x0060u
#define NTASI_DART_T6000_ENABLED_STREAMS_OFFSET 0x00fcu
#define NTASI_DART_T6000_TCR_SID1_OFFSET 0x0104u
#define NTASI_DART_T6000_TTBR_SID1_OFFSET(i) (0x0210u + 4u * (uint32_t)(i))
#define NTASI_DART_T6000_REGISTER_SPAN 0x0220u

#define NTASI_DART_T6000_STREAM_COMMAND_BUSY 0x00000004u
#define NTASI_DART_T6000_STREAM_COMMAND_INVALIDATE 0x00100000u
#define NTASI_DART_T6000_ERROR_FLAG 0x80000000u
#define NTASI_DART_T6000_CONFIG_LOCK 0x00008000u
#define NTASI_DART_T6000_SID1_BIT 0x00000002u
#define NTASI_DART_T6000_TCR_TRANSLATE_ENABLE 0x00000080u
#define NTASI_DART_T6000_TCR_BYPASS_DART 0x00000100u
#define NTASI_DART_T6000_TCR_BYPASS_DAPF 0x00001000u
#define NTASI_DART_T6000_TTBR_VALID 0x80000000u
#define NTASI_DART_T6000_TTBR_SHIFT 12u
#define NTASI_DART_T6000_TTBR_ADDRESS_MASK 0x7fffffffu

enum {
    NTASI_DART_T6000_DOMAIN_OK = 0,
    NTASI_DART_T6000_DOMAIN_ERR_ARGUMENT = -300,
    NTASI_DART_T6000_DOMAIN_ERR_IO = -301,
    NTASI_DART_T6000_DOMAIN_ERR_ALIGN = -302,
    NTASI_DART_T6000_DOMAIN_ERR_LOCKED = -303,
    NTASI_DART_T6000_DOMAIN_ERR_FAULT_PENDING = -304,
    NTASI_DART_T6000_DOMAIN_ERR_BUSY = -305,
    NTASI_DART_T6000_DOMAIN_ERR_STREAM = -306,
    NTASI_DART_T6000_DOMAIN_ERR_TCR = -307,
    NTASI_DART_T6000_DOMAIN_ERR_TTBR = -308,
    NTASI_DART_T6000_DOMAIN_ERR_READBACK = -309,
    NTASI_DART_T6000_DOMAIN_ERR_TIMEOUT = -310,
    NTASI_DART_T6000_DOMAIN_ERR_WRITE_REFUSED = -311,
};

/* MMIO callbacks. read32/write32 return 0 on success. write32, barrier and stall are used only
 * by ntasi_dart_t6000_flush_sid1(); validation needs read32 alone. */
struct ntasi_dart_t6000_io {
    void *context;
    int (*read32)(void *context, uint32_t offset, uint32_t *value);
    int (*write32)(void *context, uint32_t offset, uint32_t value);
    void (*barrier)(void *context);
    void (*stall)(void *context);
};

struct ntasi_dart_t6000_domain_snapshot {
    uint32_t config;
    uint32_t error;
    uint32_t stream_command;
    uint32_t enabled_streams;
    uint32_t tcr_sid1;
    uint32_t ttbr_sid1[4];
};

int ntasi_dart_t6000_encode_ttbr(uint64_t l1_physical, uint32_t *ttbr);

/* Read-only. OK only when SID 1 translates through exactly `l1_physical` (FAILURE-MODES T6-T10). */
int ntasi_dart_t6000_domain_validate_inherited(
    struct ntasi_dart_t6000_domain_snapshot *snapshot,
    const struct ntasi_dart_t6000_io *io,
    uint64_t l1_physical);

/* The only two writes the driver may make on a T6000 DART (T12). */
int ntasi_dart_t6000_write_is_permitted(uint32_t offset, uint32_t value);

/* Select SID 1, invalidate, poll BUSY clear at most `max_polls` times (T11). */
int ntasi_dart_t6000_flush_sid1(const struct ntasi_dart_t6000_io *io, uint32_t max_polls);

#endif
