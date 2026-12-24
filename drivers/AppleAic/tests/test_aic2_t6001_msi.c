/* SPDX-License-Identifier: MIT */
/*
 * T6001 (j316c, M1 Max) MSI bank: AicHal/FAILURE-MODES-T6001-MSI.md F1-F6, F9.
 * Written before the T6001 profile existed.
 */
#include "../aic2_platform.h"
#include "../aic_native.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/*
 * The real j316c CSRT AIC2 vendor data (144-byte payload + 64-byte ALI2 tail),
 * copied byte for byte from mu Silicon/Apple/T600XFamilyPkg/AcpiTables/CSRT.aslc
 * (mu dd37439): the resource descriptor of length 0xdc, minus its 12-byte header.
 */
static const uint8_t kJ316cVendorData[208] = {
    0x41, 0x49, 0x43, 0x32, 0x90, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x01, 0x60, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x8e,
    0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x10, 0x8e, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00,
    0x0c, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00,
    0x01, 0x00, 0x00, 0x00, 0x0e, 0x07, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00,
    0x01, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x4a, 0x00, 0x00,
    0x00, 0x4a, 0x00, 0x00, 0x00, 0x4a, 0x00, 0x00, 0x00, 0x4a, 0x00, 0x00,
    0x0a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x4c, 0x49, 0x32, 0x01, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xe4, 0x03, 0x00, 0x00, 0x4d, 0x06, 0x00, 0x00,
    0xe5, 0x03, 0x00, 0x00, 0xa6, 0x04, 0x00, 0x00, 0xe3, 0x03, 0x00, 0x00,
    0xb7, 0x04, 0x00, 0x00, 0xe2, 0x03, 0x00, 0x00, 0xc8, 0x04, 0x00, 0x00,
    0xe1, 0x03, 0x00, 0x00, 0x55, 0x04, 0x00, 0x00, 0xdf, 0x03, 0x00, 0x00,
    0x49, 0x04, 0x00, 0x00,
};

/* ADT /arm-io/apcie on the j316c (macOS ioreg, 2026-12-10). */
#define J316C_ADT_MSI_VECTOR_OFFSET UINT32_C(0x62d)
#define J316C_ADT_MSI_VECTORS       UINT32_C(32)
#define J316C_ADT_MSI_ADDRESS       UINT64_C(0xfffff000)

static void test_constants_match_adt(void) /* F3 */
{
    assert(NTASI_AIC2_T6001_MSI_FIRST == J316C_ADT_MSI_VECTOR_OFFSET);
    assert(NTASI_AIC2_T6001_MSI_COUNT == J316C_ADT_MSI_VECTORS);
    assert(NTASI_AIC2_T6001_MSI_LAST == UINT32_C(1613));
    assert(NTASI_AIC2_T6001_MSI_ADDRESS == J316C_ADT_MSI_ADDRESS);
    assert(NTASI_AIC2_T6001_MSI_DATA == 0);
    assert(NTASI_AIC2_T6001_NR_IRQ == UINT32_C(1806));
}

static void test_real_csrt(void) /* F2, F4, F9 */
{
    struct ntasi_aic_native_firmware firmware;
    struct ntasi_aic_native_layout layout;
    uint32_t i;

    memset(&firmware, 0, sizeof(firmware));
    memset(&layout, 0, sizeof(layout));
    assert(ntasi_aic_native_from_payload(kJ316cVendorData, 144, &firmware,
                                         &layout) == NTASI_AIC_NATIVE_OK);
    assert((uint32_t)firmware.generation == 2u);
    assert(firmware.chip_id == UINT32_C(0x6001));
    assert(firmware.nr_irq == NTASI_AIC2_T6001_NR_IRQ);
    assert(ntasi_aic2_is_t6001_m1_max_msi_profile(
        (uint32_t)firmware.generation, firmware.chip_id, firmware.nr_irq));

    assert(ntasi_aic_native_parse_alias_tail(kJ316cVendorData + 144, 64,
                                             &layout.aliases) ==
           NTASI_AIC_NATIVE_OK);
    assert(layout.aliases.count == 6u);
    for (i = 0; i < layout.aliases.count; ++i) {
        uint32_t gsiv = layout.aliases.entries[i].published_gsiv;
        uint32_t phys = layout.aliases.entries[i].physical_irq;

        assert(!(gsiv >= NTASI_AIC2_T6001_MSI_FIRST &&
                 gsiv < NTASI_AIC2_T6001_MSI_LAST));
        assert(!(phys >= NTASI_AIC2_T6001_MSI_FIRST &&
                 phys < NTASI_AIC2_T6001_MSI_LAST));
        assert(gsiv < UINT32_C(1024));
    }
}

static void test_profile_predicate(void) /* F1, F2 */
{
    struct ntasi_aic2_csrt_v1 j316s = ntasi_aic2_t6000_j316s_fixture();
    struct ntasi_aic2_csrt_v1 t6020 = ntasi_aic2_t6020_m2_pro_fixture();

    assert(ntasi_aic2_is_t6001_m1_max_msi_profile(2u, 0x6001u, 1806u));
    assert(!ntasi_aic2_is_t6001_m1_max_msi_profile(2u, 0x6001u, 1805u));
    assert(!ntasi_aic2_is_t6001_m1_max_msi_profile(2u, 0x6001u, 1961u));
    assert(!ntasi_aic2_is_t6001_m1_max_msi_profile(3u, 0x6001u, 1806u));
    assert(!ntasi_aic2_is_t6001_m1_max_msi_profile(2u, 0x6000u, 1806u));
    assert(!ntasi_aic2_is_t6001_m1_max_msi_profile(2u, 0x6002u, 1806u));
    assert(!ntasi_aic2_is_t6001_m1_max_msi_profile(
        j316s.aic_version, j316s.chip_id, j316s.nr_irq));
    assert(!ntasi_aic2_is_t6001_m1_max_msi_profile(
        t6020.aic_version, t6020.chip_id, t6020.nr_irq));
    /* and the T6020 predicate does not take T6001 */
    assert(!ntasi_aic2_is_t6020_m2_pro_msi_profile(2u, 0x6001u, 1806u));
}

static void assert_range(const struct ntasi_aic2_hal_line_range *r,
                         uint32_t controller, uint32_t min, uint32_t max,
                         uint32_t type, uint32_t gsi_base, uint64_t address)
{
    assert(r->controller_id == controller);
    assert(r->min_line == min);
    assert(r->max_line == max);
    assert(r->type == type);
    assert(r->subtype == (type == NTASI_AIC2_HAL_LINE_MSI
                              ? NTASI_AIC2_HAL_LINE_SUBTYPE_V2M
                              : NTASI_AIC2_HAL_LINE_SUBTYPE_NONE));
    assert(r->controller_id_for_output == UINT32_C(1));
    assert(r->gsi_base == gsi_base);
    assert(r->msi_address == address);
    assert(r->msi_data == 0);
    assert(r->requires_generate_message == 0);
}

static void test_partition_and_graft(void) /* F5 */
{
    struct ntasi_aic2_hal_line_range r[NTASI_AIC2_T6020_LINE_RANGE_COUNT];

    assert(ntasi_aic2_build_msi_line_partition(
               1u, NTASI_AIC2_T6001_MSI_FIRST, NTASI_AIC2_T6001_MSI_LAST,
               NTASI_AIC2_T6001_NR_IRQ, NTASI_AIC2_T6001_MSI_ADDRESS,
               NTASI_AIC2_T6001_MSI_DATA, r, 3) == 0);
    assert_range(&r[0], 1u, 4u, 1581u, NTASI_AIC2_HAL_LINE_STANDARD_PIN, 4u, 0);
    assert_range(&r[1], 1u, 1581u, 1613u, NTASI_AIC2_HAL_LINE_MSI, 1581u,
                 UINT64_C(0xfffff000));
    assert_range(&r[2], 1u, 1613u, 1806u, NTASI_AIC2_HAL_LINE_STANDARD_PIN,
                 1613u, 0);

    assert(ntasi_aic2_graft_msi_line_partition(r, 3, 1024u, 0u) == 0);
    assert(r[0].min_line == 1024u && r[0].gsi_base == 1024u);
    assert(r[0].max_line == 1581u);
    assert(r[1].min_line == 1581u && r[1].max_line == 1613u);
    assert(r[2].min_line == 1613u && r[2].max_line == 1806u);
    assert(r[0].controller_id == 0u && r[1].controller_id == 0u &&
           r[2].controller_id == 0u);
    assert(r[1].controller_id_for_output == 1u);
}

static void test_fails_closed(void) /* F5 */
{
    struct ntasi_aic2_hal_line_range r[3];
    struct ntasi_aic2_hal_line_range before[3];

    assert(ntasi_aic2_build_msi_line_partition(1u, 1581u, 1613u, 1806u,
                                               0xfffff000u, 0u, NULL, 3) != 0);
    assert(ntasi_aic2_build_msi_line_partition(1u, 1581u, 1613u, 1806u,
                                               0xfffff000u, 0u, r, 2) != 0);
    assert(ntasi_aic2_build_msi_line_partition(1u, 4u, 36u, 1806u,
                                               0xfffff000u, 0u, r, 3) != 0);
    assert(ntasi_aic2_build_msi_line_partition(1u, 1613u, 1581u, 1806u,
                                               0xfffff000u, 0u, r, 3) != 0);
    assert(ntasi_aic2_build_msi_line_partition(1u, 1581u, 1581u, 1806u,
                                               0xfffff000u, 0u, r, 3) != 0);
    assert(ntasi_aic2_build_msi_line_partition(1u, 1581u, 1806u, 1806u,
                                               0xfffff000u, 0u, r, 3) != 0);
    assert(ntasi_aic2_build_msi_line_partition(1u, 1581u, 1613u, 1806u,
                                               0u, 0u, r, 3) != 0);

    assert(ntasi_aic2_build_msi_line_partition(1u, 1581u, 1613u, 1806u,
                                               0xfffff000u, 0u, r, 3) == 0);
    memcpy(before, r, sizeof(r));
    /* the carrier edge must fall inside the first standard range */
    assert(ntasi_aic2_graft_msi_line_partition(r, 3, 3u, 0u) != 0);
    assert(ntasi_aic2_graft_msi_line_partition(r, 3, 1581u, 0u) != 0);
    assert(ntasi_aic2_graft_msi_line_partition(r, 2, 1024u, 0u) != 0);
    assert(ntasi_aic2_graft_msi_line_partition(NULL, 3, 1024u, 0u) != 0);
    assert(memcmp(before, r, sizeof(r)) == 0);
}

static void test_t6020_unchanged(void) /* F6 */
{
    struct ntasi_aic2_hal_line_range a[3];
    struct ntasi_aic2_hal_line_range b[3];

    assert(ntasi_aic2_t6020_build_initial_line_partition(1u, a, 3) == 0);
    assert(ntasi_aic2_build_msi_line_partition(
               1u, NTASI_AIC2_T6020_MSI_FIRST, NTASI_AIC2_T6020_MSI_LAST,
               NTASI_AIC2_T6020_NR_IRQ, NTASI_AIC2_T6020_MSI_ADDRESS,
               NTASI_AIC2_T6020_MSI_DATA, b, 3) == 0);
    assert(memcmp(a, b, sizeof(a)) == 0);
}

int main(void)
{
    test_constants_match_adt();
    test_real_csrt();
    test_profile_predicate();
    test_partition_and_graft();
    test_fails_closed();
    test_t6020_unchanged();
    printf("test_aic2_t6001_msi: all tests passed\n");
    return 0;
}
