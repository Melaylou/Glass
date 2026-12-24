/* SPDX-License-Identifier: MIT */

#include "../AppleNvmeScsiPolicyCore.h"

#include <stdio.h>

static int failures;

static void
check(bool condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        failures++;
    }
}

static void
test_parse(void)
{
    struct ntasi_apple_nvme_scsi_policy policy;

    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "profile=modern;sart=2", false) ==
              NTASI_APPLE_NVME_POLICY_OK && !policy.read_only,
          "standard package remains writable");
    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "profile=modern;sart=2;readonly=1", true) ==
              NTASI_APPLE_NVME_POLICY_OK && policy.read_only &&
              policy.read_only_required,
          "validation package accepts exact read-only token");
    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "profile=modern;sart=2", true) ==
              NTASI_APPLE_NVME_POLICY_ERR_READ_ONLY_REQUIRED,
          "validation package fails closed without token");
    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "profile=modern;sart=2;readonly=0", true) ==
              NTASI_APPLE_NVME_POLICY_ERR_ARGUMENT,
          "readonly=0 is not accepted by validation package");
    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "xreadonly=1;profile=modern;sart=2", true) ==
              NTASI_APPLE_NVME_POLICY_ERR_READ_ONLY_REQUIRED,
          "read-only token must be a complete field");
    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "readonly=1;readonly=1", true) ==
              NTASI_APPLE_NVME_POLICY_ERR_ARGUMENT,
          "duplicate read-only tokens are rejected");
}

static void
test_actions(void)
{
    static const uint8_t writes[] = {0x0a, 0x2a, 0xaa, 0x8a};
    static const uint8_t flushes[] = {0x35, 0x91};
    struct ntasi_apple_nvme_scsi_policy policy;
    size_t index;

    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "readonly=1", true) == NTASI_APPLE_NVME_POLICY_OK,
          "read-only policy initializes");
    for (index = 0; index < sizeof(writes); ++index) {
        check(ntasi_apple_nvme_scsi_policy_action(&policy, writes[index]) ==
                  NTASI_APPLE_NVME_SCSI_REJECT_WRITE,
              "all WRITE CDB widths are rejected");
    }
    for (index = 0; index < sizeof(flushes); ++index) {
        check(ntasi_apple_nvme_scsi_policy_action(&policy, flushes[index]) ==
                  NTASI_APPLE_NVME_SCSI_COMPLETE_NOOP,
              "synchronize-cache CDBs are no-op success");
    }
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x28) ==
              NTASI_APPLE_NVME_SCSI_PASSTHROUGH,
          "READ(10) remains enabled");
    check(ntasi_apple_nvme_scsi_device_specific(&policy) == 0x80,
          "mode-sense write-protect bit is set");
    check(ntasi_apple_nvme_scsi_caching_flags(&policy) == 0,
          "mode-sense WCE bit is clear");

    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, NULL, false) == NTASI_APPLE_NVME_POLICY_OK,
          "standard policy accepts absent argument string");
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x2a) ==
              NTASI_APPLE_NVME_SCSI_PASSTHROUGH,
          "standard policy preserves the QEMU write proof");
    check(ntasi_apple_nvme_scsi_caching_flags(&policy) == 0x04,
          "standard policy continues to advertise WCE");
}

static void
test_range_parse(void)
{
    struct ntasi_apple_nvme_scsi_policy policy;

    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "profile=modern;write_ranges=100-199,300-300", false) ==
              NTASI_APPLE_NVME_POLICY_OK &&
              policy.write_range_count == 2u &&
              policy.write_ranges[0].first_lba == 100u &&
              policy.write_ranges[0].last_lba == 199u &&
              policy.write_ranges[1].first_lba == 300u &&
              policy.write_ranges[1].last_lba == 300u &&
              policy.read_range_count == 0u,
          "write ranges parse, single-LBA range allowed");
    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "read_ranges=0-18446744073709551615", false) ==
              NTASI_APPLE_NVME_POLICY_OK &&
              policy.read_range_count == 1u &&
              policy.read_ranges[0].last_lba == UINT64_MAX,
          "read range accepts the full 64-bit LBA space");
    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "write_ranges=1-1,2-2,3-3,4-4,5-5,6-6,7-7,8-8", false) ==
              NTASI_APPLE_NVME_POLICY_OK && policy.write_range_count == 8u,
          "eight ranges are accepted");

    static const char *const bad[] = {
        "write_ranges=",
        "write_ranges=1-1,2-2,3-3,4-4,5-5,6-6,7-7,8-8,9-9",
        "write_ranges=200-100",
        "write_ranges=100",
        "write_ranges=-100",
        "write_ranges=100-",
        "write_ranges=100-200,",
        "write_ranges=,100-200",
        "write_ranges=100-200,,300-400",
        "write_ranges=0x10-0x20",
        "write_ranges= 1-2",
        "write_ranges=+1-2",
        "write_ranges=1-18446744073709551616",
        "write_ranges=1-2;write_ranges=3-4",
        "read_ranges=1-2;read_ranges=3-4",
    };
    size_t index;

    for (index = 0; index < sizeof(bad) / sizeof(bad[0]); ++index) {
        if (ntasi_apple_nvme_scsi_policy_init(&policy, bad[index], false) !=
            NTASI_APPLE_NVME_POLICY_ERR_ARGUMENT) {
            fprintf(stderr, "FAIL: malformed range accepted: %s\n", bad[index]);
            failures++;
        }
    }

    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "write_ranges=100-199", false) ==
              NTASI_APPLE_NVME_POLICY_OK &&
          ntasi_apple_nvme_scsi_policy_init(&policy, "profile=modern", false) ==
              NTASI_APPLE_NVME_POLICY_OK &&
          policy.write_range_count == 0u,
          "re-init clears ranges from an earlier policy");
}

static void
test_range_fence(void)
{
    struct ntasi_apple_nvme_scsi_policy policy;
    const uint64_t total = 1000000u;

    check(ntasi_apple_nvme_scsi_policy_init(&policy, NULL, false) ==
              NTASI_APPLE_NVME_POLICY_OK &&
              ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 5u, 8u, total) &&
              ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, 999990u, 10u, total),
          "no ranges leaves all I/O allowed");

    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "write_ranges=1000-1999,5000-5999;read_ranges=1000-1999", false) ==
              NTASI_APPLE_NVME_POLICY_OK,
          "fenced policy initializes");
    check(ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 1000u, 1000u, total),
          "write filling a range exactly is allowed");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 999u, 2u, total),
          "write starting before a range is denied");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 1999u, 2u, total),
          "write running past a range is denied");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 1500u, 4000u, total),
          "write spanning two ranges is denied");
    check(ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 5999u, 1u, total),
          "write to the last LBA of the second range is allowed");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 0u, 1u, total),
          "write to the primary GPT outside the ranges is denied");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(
              &policy, true, UINT64_MAX, 2u, total),
          "write whose end overflows the LBA space is denied");
    check(ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 1000u, 0u, total),
          "zero-length transfer is not fenced");

    check(ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, 1200u, 8u, total),
          "read inside a read range is allowed");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, 5000u, 8u, total),
          "read outside the read ranges is denied");
    check(ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, 0u, 34u, total),
          "primary GPT read is always allowed");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, 0u, 35u, total),
          "read past the primary GPT is fenced");
    check(ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, total - 33u, 33u, total),
          "backup GPT read is always allowed");
    check(!ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, total - 34u, 1u, total),
          "read just before the backup GPT is fenced");

    check(ntasi_apple_nvme_scsi_policy_init(
              &policy, "readonly=1;write_ranges=1000-1999", false) ==
              NTASI_APPLE_NVME_POLICY_OK &&
              !ntasi_apple_nvme_scsi_policy_io_allowed(&policy, true, 1000u, 1u, total) &&
              ntasi_apple_nvme_scsi_policy_io_allowed(&policy, false, 5000u, 1u, total),
          "read-only wins over write ranges, reads stay open");
}

/* Example window (the numbers of one real J316c Windows partition). A real build
 * takes its own Mac's window from tools/readgate/layouts/. */
#define WT_FIRST 111921664ull
#define WT_COUNT 8905728ull

static void
test_write_fence(void)
{
    struct ntasi_apple_nvme_scsi_policy policy;
    struct ntasi_apple_nvme_scsi_policy ro;

    check(ntasi_apple_nvme_scsi_policy_init(&policy, "profile=modern;sart=3",
                                            false) == NTASI_APPLE_NVME_POLICY_OK,
          "fence: init");
    check(ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 0, 1),
          "fence: unarmed policy allows writes (standard build unchanged)");
    check(ntasi_apple_nvme_scsi_policy_set_write_window(&policy, WT_FIRST,
                                                        WT_COUNT, 4096) ==
              NTASI_APPLE_NVME_POLICY_OK && policy.write_window,
          "fence: arms");

    /* inside */
    check(ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, WT_FIRST, 1),
          "fence: first block allowed");
    check(ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                     WT_FIRST + WT_COUNT - 1, 1),
          "fence: last block allowed");
    check(ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, WT_FIRST,
                                                     (uint32_t)WT_COUNT),
          "fence: whole window in one write allowed");
    /* outside, one block off on each side */
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                      WT_FIRST - 1, 1),
          "fence: block before the window refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                      WT_FIRST - 1, 2),
          "fence: write straddling the start refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                      WT_FIRST + WT_COUNT, 1),
          "fence: block after the window refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                      WT_FIRST + WT_COUNT - 1, 2),
          "fence: write straddling the end refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, WT_FIRST,
                                                      (uint32_t)WT_COUNT + 1),
          "fence: one block too long refused");
    /* the partitions that matter most */
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 0, 1),
          "fence: protective MBR / LBA 0 refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 1, 1),
          "fence: primary GPT header refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 128006, 8),
          "fence: macOS container (disk0s2) refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 109602310, 1),
          "fence: ESP refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 109724672, 1),
          "fence: neighbouring partition refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 120827419, 1),
          "fence: RecoveryOS refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096, 122138132, 1),
          "fence: backup GPT header refused");
    /* wrap and degenerate */
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                      UINT64_MAX, 2),
          "fence: lba+blocks wrap refused");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                      WT_FIRST + 1, UINT32_MAX),
          "fence: huge block count refused");
    check(ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                     WT_FIRST + WT_COUNT, 0),
          "fence: zero-block write at the end touches nothing, allowed");
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 4096,
                                                      WT_FIRST + WT_COUNT + 1, 0),
          "fence: zero-block write past the end refused");
    /* block size */
    check(!ntasi_apple_nvme_scsi_policy_write_allowed(&policy, 512, WT_FIRST, 1),
          "fence: other media block size refuses everything");
    /* other media-changing opcodes */
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x42) ==
              NTASI_APPLE_NVME_SCSI_REJECT_WRITE, "fence: UNMAP refused");
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x93) ==
              NTASI_APPLE_NVME_SCSI_REJECT_WRITE, "fence: WRITE SAME16 refused");
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x04) ==
              NTASI_APPLE_NVME_SCSI_REJECT_WRITE, "fence: FORMAT UNIT refused");
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x2e) ==
              NTASI_APPLE_NVME_SCSI_REJECT_WRITE, "fence: WRITE AND VERIFY refused");
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x2a) ==
              NTASI_APPLE_NVME_SCSI_PASSTHROUGH,
          "fence: WRITE10 passes to the range check");
    check(ntasi_apple_nvme_scsi_policy_action(&policy, 0x28) ==
              NTASI_APPLE_NVME_SCSI_PASSTHROUGH, "fence: READ10 unaffected");
    /* arming errors */
    check(ntasi_apple_nvme_scsi_policy_set_write_window(&policy, 5, 0, 4096) ==
              NTASI_APPLE_NVME_POLICY_ERR_ARGUMENT, "fence: empty window refused");
    check(ntasi_apple_nvme_scsi_policy_set_write_window(&policy, UINT64_MAX, 2,
                                                        4096) ==
              NTASI_APPLE_NVME_POLICY_ERR_ARGUMENT, "fence: wrapping window refused");
    check(ntasi_apple_nvme_scsi_policy_set_write_window(&policy, 5, 5, 0) ==
              NTASI_APPLE_NVME_POLICY_ERR_ARGUMENT, "fence: zero block size refused");
    check(ntasi_apple_nvme_scsi_policy_init(&ro, "readonly=1", true) ==
              NTASI_APPLE_NVME_POLICY_OK &&
              ntasi_apple_nvme_scsi_policy_set_write_window(&ro, 5, 5, 4096) ==
              NTASI_APPLE_NVME_POLICY_ERR_ARGUMENT &&
              !ntasi_apple_nvme_scsi_policy_write_allowed(&ro, 4096, 5, 1),
          "fence: read-only policy cannot be widened by a window");
}

int
main(void)
{
    test_parse();
    test_actions();
    test_range_parse();
    test_range_fence();
    test_write_fence();
    if (failures != 0)
        return 1;
    puts("apple-nvme-scsi-policy: fail-closed read-only + write-fence contract passed");
    return 0;
}
