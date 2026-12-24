/* SPDX-License-Identifier: MIT */
#include "AppleDartT6000DomainCore.h"

#include <string.h>

int ntasi_dart_t6000_encode_ttbr(uint64_t l1_physical, uint32_t *ttbr)
{
    uint64_t field;

    if (ttbr == NULL)
        return NTASI_DART_T6000_DOMAIN_ERR_ARGUMENT;
    /* 16 KiB L1, and the PA >> 12 field must fit below VALID (bit 31). */
    if ((l1_physical & UINT64_C(0x3fff)) != 0u)
        return NTASI_DART_T6000_DOMAIN_ERR_ALIGN;
    field = l1_physical >> NTASI_DART_T6000_TTBR_SHIFT;
    if (field == 0u || field > NTASI_DART_T6000_TTBR_ADDRESS_MASK)
        return NTASI_DART_T6000_DOMAIN_ERR_ALIGN;
    *ttbr = NTASI_DART_T6000_TTBR_VALID | (uint32_t)field;
    return NTASI_DART_T6000_DOMAIN_OK;
}

static int read_snapshot(struct ntasi_dart_t6000_domain_snapshot *s,
                         const struct ntasi_dart_t6000_io *io)
{
    uint32_t i;

    if (io->read32(io->context, NTASI_DART_T6000_CONFIG_OFFSET, &s->config) != 0 ||
        io->read32(io->context, NTASI_DART_T6000_ERROR_OFFSET, &s->error) != 0 ||
        io->read32(io->context, NTASI_DART_T6000_STREAM_COMMAND_OFFSET,
                   &s->stream_command) != 0 ||
        io->read32(io->context, NTASI_DART_T6000_ENABLED_STREAMS_OFFSET,
                   &s->enabled_streams) != 0 ||
        io->read32(io->context, NTASI_DART_T6000_TCR_SID1_OFFSET, &s->tcr_sid1) != 0)
        return NTASI_DART_T6000_DOMAIN_ERR_IO;
    for (i = 0; i < 4u; i++)
        if (io->read32(io->context, NTASI_DART_T6000_TTBR_SID1_OFFSET(i),
                       &s->ttbr_sid1[i]) != 0)
            return NTASI_DART_T6000_DOMAIN_ERR_IO;
    return NTASI_DART_T6000_DOMAIN_OK;
}

int ntasi_dart_t6000_domain_validate_inherited(
    struct ntasi_dart_t6000_domain_snapshot *snapshot,
    const struct ntasi_dart_t6000_io *io,
    uint64_t l1_physical)
{
    uint32_t expected_ttbr = 0;
    uint32_t i;
    int status;

    if (snapshot == NULL || io == NULL || io->read32 == NULL)
        return NTASI_DART_T6000_DOMAIN_ERR_ARGUMENT;
    memset(snapshot, 0, sizeof(*snapshot));
    status = ntasi_dart_t6000_encode_ttbr(l1_physical, &expected_ttbr);
    if (status != NTASI_DART_T6000_DOMAIN_OK)
        return status;
    status = read_snapshot(snapshot, io);
    if (status != NTASI_DART_T6000_DOMAIN_OK)
        return status;

    if (snapshot->config & NTASI_DART_T6000_CONFIG_LOCK)
        return NTASI_DART_T6000_DOMAIN_ERR_LOCKED;
    if (snapshot->error & NTASI_DART_T6000_ERROR_FLAG)
        return NTASI_DART_T6000_DOMAIN_ERR_FAULT_PENDING;
    if (snapshot->stream_command & NTASI_DART_T6000_STREAM_COMMAND_BUSY)
        return NTASI_DART_T6000_DOMAIN_ERR_BUSY;
    if ((snapshot->enabled_streams & NTASI_DART_T6000_SID1_BIT) == 0u)
        return NTASI_DART_T6000_DOMAIN_ERR_STREAM;
    /* iBoot leaves undocumented TCR bits (bit 24 measured); only translate and bypass matter. */
    if ((snapshot->tcr_sid1 & NTASI_DART_T6000_TCR_TRANSLATE_ENABLE) == 0u ||
        (snapshot->tcr_sid1 &
         (NTASI_DART_T6000_TCR_BYPASS_DART | NTASI_DART_T6000_TCR_BYPASS_DAPF)) != 0u)
        return NTASI_DART_T6000_DOMAIN_ERR_TCR;
    for (i = 1; i < 4u; i++)
        if (snapshot->ttbr_sid1[i] & NTASI_DART_T6000_TTBR_VALID)
            return NTASI_DART_T6000_DOMAIN_ERR_TTBR;
    if (snapshot->ttbr_sid1[0] != expected_ttbr)
        return NTASI_DART_T6000_DOMAIN_ERR_READBACK;
    return NTASI_DART_T6000_DOMAIN_OK;
}

int ntasi_dart_t6000_write_is_permitted(uint32_t offset, uint32_t value)
{
    return (offset == NTASI_DART_T6000_STREAM_SELECT_OFFSET &&
            value == NTASI_DART_T6000_SID1_BIT) ||
           (offset == NTASI_DART_T6000_STREAM_COMMAND_OFFSET &&
            value == NTASI_DART_T6000_STREAM_COMMAND_INVALIDATE);
}

static int permitted_write(const struct ntasi_dart_t6000_io *io, uint32_t offset, uint32_t value)
{
    if (!ntasi_dart_t6000_write_is_permitted(offset, value))
        return NTASI_DART_T6000_DOMAIN_ERR_WRITE_REFUSED;
    if (io->write32(io->context, offset, value) != 0)
        return NTASI_DART_T6000_DOMAIN_ERR_IO;
    return NTASI_DART_T6000_DOMAIN_OK;
}

int ntasi_dart_t6000_flush_sid1(const struct ntasi_dart_t6000_io *io, uint32_t max_polls)
{
    uint32_t poll;
    int status;

    if (io == NULL || io->read32 == NULL || io->write32 == NULL || io->barrier == NULL ||
        io->stall == NULL || max_polls == 0u)
        return NTASI_DART_T6000_DOMAIN_ERR_ARGUMENT;

    /* Page-table stores visible before the DART is told to drop its TLB (m1n1 dma_wmb). */
    io->barrier(io->context);
    status = permitted_write(io, NTASI_DART_T6000_STREAM_SELECT_OFFSET,
                             NTASI_DART_T6000_SID1_BIT);
    if (status != NTASI_DART_T6000_DOMAIN_OK)
        return status;
    io->barrier(io->context);
    status = permitted_write(io, NTASI_DART_T6000_STREAM_COMMAND_OFFSET,
                             NTASI_DART_T6000_STREAM_COMMAND_INVALIDATE);
    if (status != NTASI_DART_T6000_DOMAIN_OK)
        return status;

    for (poll = 0; poll < max_polls; poll++) {
        uint32_t command = 0;

        if (io->read32(io->context, NTASI_DART_T6000_STREAM_COMMAND_OFFSET, &command) != 0)
            return NTASI_DART_T6000_DOMAIN_ERR_IO;
        if ((command & NTASI_DART_T6000_STREAM_COMMAND_BUSY) == 0u)
            return NTASI_DART_T6000_DOMAIN_OK;
        io->stall(io->context);
    }
    return NTASI_DART_T6000_DOMAIN_ERR_TIMEOUT;
}
