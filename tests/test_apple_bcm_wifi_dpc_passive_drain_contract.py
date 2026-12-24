"""Contract test for AppleBcmWifi MSI DPC passive drain on BACKPLANE."""

from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
HW_C = ROOT / "drivers" / "AppleBcmWifi" / "AppleBcmWifiHardware.c"
HW_H = ROOT / "drivers" / "AppleBcmWifi" / "AppleBcmWifiHardware.h"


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


class AppleBcmWifiDpcPassiveDrainContractTests(unittest.TestCase):
    def test_dpc_defers_to_passive_poll_timer_on_backplane(self) -> None:
        hw_c = HW_C.read_text(encoding="utf-8")
        dpc = _extract_function(hw_c, "AppleBcmWifiHwDpc")

        bp_idx = dpc.find("APPLE_BCM_WIFI_TCM_BACKEND_BACKPLANE")
        drain_idx = dpc.find("AppleBcmWifiHwServiceRingsHeld")
        self.assertNotEqual(bp_idx, -1, "P1: DPC must check BACKPLANE backend")
        self.assertNotEqual(drain_idx, -1, "non-BACKPLANE backends keep DPC drain")
        self.assertLess(bp_idx, drain_idx, "P1: BACKPLANE guard must precede ring drain")

        early = dpc[bp_idx:drain_idx]
        self.assertIn("MsiDpcDeferred", early, "P7: count deferred DPC runs")
        self.assertIn("Context->PollTimer", early, "P1: kick PASSIVE PollTimer")
        self.assertIn("WdfTimerStart", early, "P1: start PollTimer immediately")
        self.assertIn("PollStopping", early, "P2: respect PollStopping")
        self.assertIn("DisplayOff", early, "P2: respect DisplayOff")
        self.assertIn("MailboxMask", early, "P5: re-arm MailboxMask before returning")
        self.assertIn("AppleBcmWifiHwAccessEnd", early, "P4: release HwRundown before returning")
        self.assertIn("return;", early, "P1: return before AppleBcmWifiHwServiceRingsHeld")

    def test_repost_refusals_counted(self) -> None:
        hw_c = HW_C.read_text(encoding="utf-8")
        hw_h = HW_H.read_text(encoding="utf-8")

        self.assertIn("EventRepostRefused", hw_h)
        self.assertIn("RxRepostRefused", hw_h)
        self.assertIn("MsiDpcDeferred", hw_h)

        evt = _extract_function(hw_c, "AppleBcmWifiHandleEvent")
        rx = _extract_function(hw_c, "AppleBcmWifiHandleRxComplete")
        self.assertIn("EventRepostRefused", evt, "P7: count refused event reposts")
        self.assertIn("RxRepostRefused", rx, "P7: count refused RX reposts")

    def test_dpc_counters_reset_and_published(self) -> None:
        hw_c = HW_C.read_text(encoding="utf-8")
        wifi_c = (ROOT / "drivers" / "AppleBcmWifi" / "AppleBcmWifi.c").read_text(encoding="utf-8")

        start_dp = _extract_function(hw_c, "AppleBcmWifiHwStartDatapath")
        self.assertIn("InterlockedExchange(&hw->EventRepostRefused, 0)", start_dp)
        self.assertIn("InterlockedExchange(&hw->RxRepostRefused, 0)", start_dp)
        self.assertIn("InterlockedExchange(&hw->MsiDpcDeferred, 0)", start_dp)
        self.assertIn("AppleBcmWifiHwPublishDpcCounters", start_dp)

        pub = _extract_function(hw_c, "AppleBcmWifiHwPublishDpcCounters")
        self.assertIn('L"EventRepostRefused"', pub)
        self.assertIn('L"RxRepostRefused"', pub)
        self.assertIn('L"MsiDpcDeferred"', pub)
        self.assertIn("PASSIVE_LEVEL", pub)

        stop_fn = _extract_function(hw_c, "AppleBcmWifiHwStop")
        self.assertIn("AppleBcmWifiHwPublishDpcCounters", stop_fn)
        self.assertIn("AppleBcmWifiHwPublishDpcCounters", wifi_c)


if __name__ == "__main__":
    unittest.main()
