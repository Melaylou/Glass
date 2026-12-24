# SPDX-License-Identifier: MIT
"""AicHal T6001 after the 2026-12-10 upstream merge.

Upstream added a CarrierMaxOut result to NtasiQueryMsiBankProfile and made
NtasiGraftMsiLinePartition compare the carrier max against it. Before the
merge T6001 was checked against NTASI_AIC2_T6020_CARRIER_MAX. If the T6001
branch leaves CarrierMaxOut unset, ExpectedCarrierMax stays 0 and every T6001
graft returns -1 (no MSI line partition on j316c).
"""

import re
import unittest
from pathlib import Path

SRC = (Path(__file__).resolve().parent.parent / "drivers" / "AicHal" /
       "HalExtAppleInterruptController.c").read_text()


def block_after(marker):
    i = SRC.index(marker)
    j = SRC.index("return TRUE;", i)
    return SRC[i:j]


class AicHalT6001MergeContract(unittest.TestCase):
    def test_t6001_profile_reports_the_t6020_carrier_max(self):
        b = block_after("ntasi_aic2_is_t6001_m1_max_msi_profile(")
        self.assertRegex(b, r"\*CarrierMaxOut\s*=\s*NTASI_AIC2_T6020_CARRIER_MAX;")

    def test_t6001_kept_in_expected_nr_irq_and_mismatch_rule(self):
        self.assertIn("? NTASI_AIC2_T6001_NR_IRQ", SRC)
        self.assertRegex(SRC, r"chip_id == UINT32_C\(0x6020\) \|\|\s*Context->Firmware\.chip_id == UINT32_C\(0x6001\)")

    def test_virtual_timer_line_still_excluded_after_handoff(self):
        self.assertRegex(SRC, r"CarrierRemoved &&\s*FlatIrq != NtasiGtdtVirtualTimerLine\(Context\)\) \{\s*if \(Enabled && Context->Layout\.has_explicit_target\)")
