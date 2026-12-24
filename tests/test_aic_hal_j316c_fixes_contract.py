"""Contract tests for AicHal H1 (GTDT timer lookup) and H2 (GicV4 + 2 MiB align)."""

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
HAL_C = ROOT / "drivers" / "AicHal" / "HalExtAppleInterruptController.c"
HAL_H = ROOT / "drivers" / "AicHal" / "HalExtAppleInterruptController.h"


class AicHalJ316cFixesContractTests(unittest.TestCase):
    def test_h1_gtdt_virtual_timer_lookup(self) -> None:
        hal_c = HAL_C.read_text(encoding="utf-8")
        hal_h = HAL_H.read_text(encoding="utf-8")

        self.assertIn("GtdtVirtualTimerLine", hal_h)
        self.assertIn("NtasiGtdtVirtualTimerLine", hal_c)
        self.assertIn("0x54445447", hal_c, "H1: must read ACPI GTDT table")
        self.assertIn("Gtdt + 64", hal_c, "H1: must read VirtualTimerGSIV at GTDT+0x40")
        self.assertIn(
            "NTASI_GIC_GTDT_VIRTUAL_LINE",
            hal_c,
            "H1: must retain 27 as fallback when GTDT is absent/invalid",
        )
        # Ensure bridge sites no longer hardcode NTASI_GIC_GTDT_VIRTUAL_LINE
        # directly (outside its #define, NtasiGtdtVirtualTimerLine, and fallback init).
        raw_uses = re.findall(
            r"LinePriority\[NTASI_GIC_GTDT_VIRTUAL_LINE\]|"
            r"NtasiLineIsEnabled\([^)]*NTASI_GIC_GTDT_VIRTUAL_LINE|"
            r"\*Line\s*=\s*\(LONG\)NTASI_GIC_GTDT_VIRTUAL_LINE|"
            r"FlatIrq\s*==\s*NTASI_GIC_GTDT_VIRTUAL_LINE",
            hal_c,
        )
        self.assertEqual(raw_uses, [], f"H1: hardcoded bridge sites remain: {raw_uses}")

    def test_h2_gicv4_and_2mib_alignment(self) -> None:
        hal_c = HAL_C.read_text(encoding="utf-8")

        self.assertIn("NtasiIsGicCarrierKnownType", hal_c)
        self.assertIn("InterruptControllerGicV4", hal_c)
        self.assertEqual(
            hal_c.count("NtasiIsGicCarrierKnownType("),
            4,  # 1 definition + 3 call sites (Park, FinishDeferred, RemoveSocEntry)
            "H2: NtasiIsGicCarrierKnownType must be used at all 3 carrier checks",
        )
        self.assertIn(
            "((Vbar - Candidate->VectorsRva) & UINT64_C(0x1fffff)) != 0",
            hal_c,
            "H2: NtasiResolvePinnedKernel must require 2 MiB alignment before MZ probe",
        )


if __name__ == "__main__":
    unittest.main()
