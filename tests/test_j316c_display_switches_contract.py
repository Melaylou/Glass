"""Contract tests for j316c 120 Hz and HDR opt-in switches."""

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
DISP_C = ROOT / "drivers" / "AppleDisplay" / "AppleDisplay.c"
PLAT_C = ROOT / "drivers" / "AppleDisplay" / "AppleDisplayDirectSessionPlatform.c"
CORE_C = ROOT / "drivers" / "AppleDisplay" / "AppleDisplayDirectSessionCore.c"
DISP_INX = ROOT / "drivers" / "AppleDisplay" / "AppleDisplay.inx"
WDDM_INX = ROOT / "drivers" / "AppleAgxWddm" / "AppleAgxWddm.inx"


def _extract_function(text: str, name: str) -> str:
    match = re.search(rf"\b{re.escape(name)}\s*\([^)]*\)\s*\{{", text)
    assert match is not None, f"{name} not found"
    start = match.start()
    depth = 0
    for idx in range(match.end() - 1, len(text)):
        ch = text[idx]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return text[start : idx + 1]
    raise AssertionError(f"unterminated function {name}")


class J316cDisplaySwitchesContractTests(unittest.TestCase):
    def test_inf_never_ships_j316c_switches(self) -> None:
        for inx in (DISP_INX, WDDM_INX):
            if inx.exists():
                text = inx.read_text(encoding="utf-8")
                self.assertNotIn("J316cEnable120Hz", text)
                self.assertNotIn("J316cEnableHdr", text)

    def test_platform_reads_switches_and_writes_start_record(self) -> None:
        plat = PLAT_C.read_text(encoding="utf-8")
        self.assertIn('L"J316cEnable120Hz"', plat)
        self.assertIn('L"J316cEnableHdr"', plat)
        self.assertIn("asi_direct_opt_in_dword", plat)
        self.assertIn('L"J316cRequested120Hz"', plat)
        self.assertIn('L"J316cRequestedHdr"', plat)
        self.assertIn('L"J316cActiveRefreshHz"', plat)
        self.assertIn('L"J316cActiveHdr"', plat)

        hdr_fn = _extract_function(plat, "AppleDisplayDirectOwnerHdrCapable")
        self.assertIn("ASI_DCP_BOARD_J316C", hdr_fn)
        self.assertIn("hdr_enabled", hdr_fn)

    def test_apple_display_uses_owner_refresh_and_hdr_capable_for_j316c(self) -> None:
        disp = DISP_C.read_text(encoding="utf-8")
        # j316c must use AppleDisplayDirectOwnerRefreshHz() directly (not gated
        # on EnableFixed120Hz / Fixed120Enabled).
        self.assertIn("OwnerBoardPre->board_id == ASI_DCP_BOARD_J316C", disp)
        # HDR EDID must follow AppleDisplayDirectOwnerHdrCapable().
        self.assertIn("AppleDisplayDirectOwnerHdrCapable()", disp)

    def test_session_core_gates_120hz_and_headroom_on_resolved_policy(self) -> None:
        core = CORE_C.read_text(encoding="utf-8")
        self.assertIn("s->requested_refresh_hz == 120u", core)
        self.assertIn("session->hdr_enabled", core)


if __name__ == "__main__":
    unittest.main()
