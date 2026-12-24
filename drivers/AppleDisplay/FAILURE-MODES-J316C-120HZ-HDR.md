# Failure Modes: j316c 120 Hz and HDR Switches

Written before the code.

## Device-Tree Source for 1600 nits and 16x Headroom (j316c)
Measured directly from this MacBook Pro 16" (M1 Max, T6001, j316c) live `IODeviceTree`:
- `"LmaxProduct" = <00004006>` -> little-endian 16.16 fixed-point `0x06400000` = **1600.0 nits**.
- `"EDRPotentialHeadroom" = <00001000>` -> little-endian 16.16 fixed-point `0x00100000` = **16.0x** (`16000` in x1000).

## Unified Driver Display-Mode Path (vs December `e951b09e`)
In the unified driver (`AppleAgxWddm.sys`), `AppleDisplay.c` is compiled with `-DAPPLE_DISPLAY_EMBEDDED_LIBRARY`, so `AppleDisplayDirectDmmDisplayOnly()` (`AppleDisplay.c:3356`) unconditionally returns `FALSE` for all modes (60 Hz SDR, 120 Hz SDR, 60 Hz HDR, 120 Hz HDR). The driver takes the full-WDDM explicit-raster path (`AppleDisplayFillSignalInfo` using `asi_disp_timing_j516c_fixed(RefreshHz)`), never the display-only `asi_disp_signal_display_only` path.

## Failure Modes and Mitigations

F1. **Missing, zero, wrong-type, or non-1 registry values turning a mode on.**
    -> `asi_direct_opt_in_dword(present, type_is_dword, raw_value)` returns `1` ONLY when `present != 0 && type_is_dword != 0 && raw_value == 1u`. Missing, `0`, `2`, `0xffffffff`, `REG_SZ`, or wrong data length all return `0` (60 Hz / SDR).
F2. **`EnableFixed120Hz=1` (shipped in INF) enabling 120 Hz on j316c.**
    -> `AppleDisplay.c` does NOT consult `Fixed120Enabled` for `ASI_DCP_BOARD_J316C`; j316c always uses `AppleDisplayDirectOwnerRefreshHz()`.
F3. **Panel and Windows disagreeing when DCP firmware refuses 120 Hz.**
    -> `asi_direct_session_start()` starts with `active_refresh_hz = 60` and promotes to `120` ONLY when `s->requested_refresh_hz == 120u` AND `asi_dcp_v27_set_refresh_mode(&s->client, 120u, 0u) == ASI_DCP_H17G_CLIENT_OK && !s->crashed`. `AppleDisplayDirectOwnerRefreshHz()` returns `active_refresh_hz`, so if firmware refuses 120 Hz, both panel and Windows stay at 60 Hz.
F4. **HDR leaking when `J316cEnableHdr` is off.**
    -> Single resolved decision `session->hdr_enabled` (`0` or `1`) set once in `asi_direct_session_init()`, gating all three sites:
    1. `AppleDisplay.c` HDR EDID: uses `AppleDisplayDirectOwnerHdrCapable()` (when false -> 128-byte SDR EDID, `g_AppleDisplayHdrEdidValid = FALSE`).
    2. `AppleDisplayDirectOwnerHdrCapable()` (used at all 6 sites in `AppleAgxWddmDisplay.c`): requires `Run->Session->hdr_enabled != 0u`.
    3. `AppleDisplayDirectSessionCore.c` per-frame headroom (`asi_direct_session_present_scanout`): requires `session->hdr_enabled != 0u`; when `0`, `swap.edr_headroom_x1000` and `swap.edr_peak_nits` stay `0` even if the caller passes `fb->edr_headroom_x1000 > 1000`.
F5. **Mutating `const struct asi_dcp_board_config asi_dcp_board_j316c`.**
    -> `asi_dcp_board_j316c` remains `const` (with `preferred_refresh_hz = 60u`). The per-start choices are passed via `struct asi_direct_session_config` (`requested_refresh_hz`, `hdr_override`).
F6. **Changing behavior on other Macs (J516C, J514S, J313, J813, J815, J804).**
    -> `J316cEnable120Hz` and `J316cEnableHdr` are read and applied ONLY when `Board->board_id == ASI_DCP_BOARD_J316C`. Every other board resolves to its exact existing defaults.
F7. **Test boot cannot tell what was requested vs active.**
    -> At start (PASSIVE_LEVEL, on J316C), write `J316cRequested120Hz`, `J316cRequestedHdr`, `J316cActiveRefreshHz`, and `J316cActiveHdr` as `REG_DWORD` values in the same `Parameters` key as `DcpS2rEnable`.
F8. **INF enabling either switch by default.**
    -> Neither `J316cEnable120Hz` nor `J316cEnableHdr` appears in any `.inx` or `.inf`.
