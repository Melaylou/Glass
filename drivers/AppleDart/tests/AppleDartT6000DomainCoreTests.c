/* SPDX-License-Identifier: MIT */
/*
 * T6000 (j316c dart-apcie0) inherited SID-1 domain: read-only adoption gate and the SID-1 TLB
 * flush. Failure modes: ../FAILURE-MODES-T6000.md (T6-T12). The "measured" fixture is the state
 * Aura left on the 2026-12-09 23:38 boot (its AURL log line):
 *   tcr 0x1000080, ttbr 0x90012100, streams 0xffff, config 0x1e010000, error 0x0f000400.
 */
#include "../AppleDartT6000DomainCore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WORDS 0x100u
#define L1 UINT64_C(0x10012100000)

struct fixture {
    uint32_t reg[WORDS];
    unsigned writes;
    uint32_t write_offset[8];
    uint32_t write_value[8];
    unsigned busy_reads; /* STREAM_COMMAND reads that still report BUSY */
    int busy_forever;
    unsigned barriers;
};

static void check(int condition, const char *what)
{
    if (!condition) {
        printf("apple-dart-t6000-domain: FAIL: %s\n", what);
        exit(1);
    }
}

static int rd(void *ctx, uint32_t offset, uint32_t *value)
{
    struct fixture *f = ctx;

    check(offset < WORDS * 4u && (offset & 3u) == 0u, "read offset in range");
    *value = f->reg[offset / 4u];
    if (offset == NTASI_DART_T6000_STREAM_COMMAND_OFFSET) {
        if (f->busy_forever || f->busy_reads) {
            *value |= NTASI_DART_T6000_STREAM_COMMAND_BUSY;
            if (f->busy_reads)
                f->busy_reads--;
        } else {
            *value &= ~NTASI_DART_T6000_STREAM_COMMAND_BUSY;
        }
    }
    return 0;
}

static int wr(void *ctx, uint32_t offset, uint32_t value)
{
    struct fixture *f = ctx;

    check(f->writes < 8u, "bounded number of writes");
    f->write_offset[f->writes] = offset;
    f->write_value[f->writes] = value;
    f->writes++;
    f->reg[offset / 4u] = value;
    return 0;
}

static void barrier(void *ctx)
{
    ((struct fixture *)ctx)->barriers++;
}

static void stall(void *ctx)
{
    (void)ctx;
}

static void measured(struct fixture *f)
{
    memset(f, 0, sizeof(*f));
    f->reg[NTASI_DART_T6000_CONFIG_OFFSET / 4u] = 0x1e010000u;
    f->reg[NTASI_DART_T6000_ERROR_OFFSET / 4u] = 0x0f000400u;
    f->reg[NTASI_DART_T6000_ENABLED_STREAMS_OFFSET / 4u] = 0xffffu;
    f->reg[NTASI_DART_T6000_TCR_SID1_OFFSET / 4u] = 0x01000080u;
    f->reg[NTASI_DART_T6000_TTBR_SID1_OFFSET(0) / 4u] = 0x90012100u;
}

static struct ntasi_dart_t6000_io io_for(struct fixture *f)
{
    struct ntasi_dart_t6000_io io = {f, rd, wr, barrier, stall};
    return io;
}

static int validate(struct fixture *f)
{
    struct ntasi_dart_t6000_domain_snapshot snap;
    struct ntasi_dart_t6000_io io = io_for(f);
    unsigned writes_before = f->writes;
    int status = ntasi_dart_t6000_domain_validate_inherited(&snap, &io, L1);

    check(f->writes == writes_before, "validation never writes (T12)");
    return status;
}

int main(void)
{
    struct fixture f;
    struct ntasi_dart_t6000_io io;
    uint32_t ttbr = 0;

    /* TTBR encoding: VALID | PA >> 12, the value Aura wrote. */
    check(ntasi_dart_t6000_encode_ttbr(L1, &ttbr) == NTASI_DART_T6000_DOMAIN_OK &&
              ttbr == 0x90012100u,
          "encode TTBR for the measured carveout");
    check(ntasi_dart_t6000_encode_ttbr(L1 + 0x1000u, &ttbr) ==
              NTASI_DART_T6000_DOMAIN_ERR_ALIGN,
          "L1 must be 16 KiB aligned");
    check(ntasi_dart_t6000_encode_ttbr(UINT64_C(1) << 43, &ttbr) ==
              NTASI_DART_T6000_DOMAIN_ERR_ALIGN,
          "L1 beyond the TTBR address field is refused");

    measured(&f);
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_OK, "measured j316c state adopts");

    measured(&f);
    f.reg[NTASI_DART_T6000_CONFIG_OFFSET / 4u] |= NTASI_DART_T6000_CONFIG_LOCK;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_LOCKED, "T6 locked");

    measured(&f);
    f.reg[NTASI_DART_T6000_ERROR_OFFSET / 4u] |= NTASI_DART_T6000_ERROR_FLAG;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_FAULT_PENDING, "T7 fault pending");

    measured(&f);
    f.reg[NTASI_DART_T6000_ENABLED_STREAMS_OFFSET / 4u] = 0xfffdu;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_STREAM, "T8 SID 1 not enabled");

    measured(&f);
    f.reg[NTASI_DART_T6000_TCR_SID1_OFFSET / 4u] = 0x01000000u;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_TCR, "T8 translate off");

    measured(&f);
    f.reg[NTASI_DART_T6000_TCR_SID1_OFFSET / 4u] |= NTASI_DART_T6000_TCR_BYPASS_DART;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_TCR, "T8 bypass DART");

    measured(&f);
    f.reg[NTASI_DART_T6000_TCR_SID1_OFFSET / 4u] |= NTASI_DART_T6000_TCR_BYPASS_DAPF;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_TCR, "T8 bypass DAPF");

    measured(&f);
    f.reg[NTASI_DART_T6000_TTBR_SID1_OFFSET(0) / 4u] = 0x90012104u;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_READBACK, "T9 TTBR0 not our L1");

    measured(&f);
    f.reg[NTASI_DART_T6000_TTBR_SID1_OFFSET(0) / 4u] = 0x10012100u;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_READBACK, "T9 TTBR0 not valid");

    for (uint32_t i = 1; i < 4u; i++) {
        measured(&f);
        f.reg[NTASI_DART_T6000_TTBR_SID1_OFFSET(i) / 4u] = 0x80001000u;
        check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_TTBR, "T9 another TTBR valid");
    }

    measured(&f);
    f.busy_forever = 1;
    check(validate(&f) == NTASI_DART_T6000_DOMAIN_ERR_BUSY, "T10 command busy");

    /* T12: exactly two writes are permitted, both for SID 1. */
    check(ntasi_dart_t6000_write_is_permitted(NTASI_DART_T6000_STREAM_SELECT_OFFSET, 0x2u),
          "select SID 1 permitted");
    check(ntasi_dart_t6000_write_is_permitted(NTASI_DART_T6000_STREAM_COMMAND_OFFSET,
                                              NTASI_DART_T6000_STREAM_COMMAND_INVALIDATE),
          "invalidate permitted");
    check(!ntasi_dart_t6000_write_is_permitted(NTASI_DART_T6000_STREAM_SELECT_OFFSET, 0x3u),
          "select of other SIDs refused");
    check(!ntasi_dart_t6000_write_is_permitted(NTASI_DART_T6000_TCR_SID1_OFFSET, 0x80u),
          "TCR write refused");
    check(!ntasi_dart_t6000_write_is_permitted(NTASI_DART_T6000_TTBR_SID1_OFFSET(0), 0u),
          "TTBR write refused");

    /* Flush: select, barrier ordering, invalidate, then poll BUSY clear. */
    measured(&f);
    f.busy_reads = 3;
    io = io_for(&f);
    check(ntasi_dart_t6000_flush_sid1(&io, 16u) == NTASI_DART_T6000_DOMAIN_OK, "flush completes");
    check(f.writes == 2u && f.write_offset[0] == NTASI_DART_T6000_STREAM_SELECT_OFFSET &&
              f.write_value[0] == 0x2u &&
              f.write_offset[1] == NTASI_DART_T6000_STREAM_COMMAND_OFFSET &&
              f.write_value[1] == NTASI_DART_T6000_STREAM_COMMAND_INVALIDATE,
          "flush writes exactly select(SID1) then invalidate");
    check(f.barriers >= 2u, "barrier before select and before invalidate");

    measured(&f);
    f.busy_forever = 1;
    io = io_for(&f);
    check(ntasi_dart_t6000_flush_sid1(&io, 16u) == NTASI_DART_T6000_DOMAIN_ERR_TIMEOUT,
          "T11 flush times out, bounded");

    check(ntasi_dart_t6000_flush_sid1(NULL, 16u) == NTASI_DART_T6000_DOMAIN_ERR_ARGUMENT,
          "flush argument check");

    printf("apple-dart-t6000-domain: ok\n");
    return 0;
}
