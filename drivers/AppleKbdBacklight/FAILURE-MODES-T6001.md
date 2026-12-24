# AppleKbdBacklight on j316c (T6001, M1 Max) — failure modes

Phase 2 step 2.3a (2026-12-10). Written before the code change.

## Facts

- Today the driver is installed on j316c and stops with Code 10
  (0xC0000182): mu's KBL0 (`NTAS0051`) gives PWM 0x39B030000/0x4000 and a
  PMGR page 0x28E580000/0x1000, and that pair is in no table.
- This Mac's ADT: `pwm0@9B030000` (`fpwm,t6000`) = 0x39B030000/0x4000,
  clock-gates 0x82. pmgr device 0x82 FPWM0 → PS register 0x28E580190,
  parent 0x80 SIO → 0x28E580180 (decoded from `devices`/`ps-regs`).
- T6020 uses the same PWM address but a different PMGR page
  (0x290280000, 0x1C0/0x1E8), so the pair must match exactly.

## Change

One more legacy layout: PWM 0x39B030000 + PMGR page 0x28E580000,
SIO 0x180, FPWM0 0x190. Nothing else changes.

## Failure modes

| # | Failure | Handling / sign |
|---|---|---|
| K1 | The new entry catches T6020's page or the reverse | Host test: T6020 pair still gives 0x1C0/0x1E8; T6001 pair gives 0x180/0x190 |
| K2 | Wrong PS offsets → writes hit another power domain | Offsets from this Mac's ADT; host test pins them |
| K3 | SIO's own parent (pmgr 0x7C) is off, so SIO never reaches active | Driver's bounded power-up fails → Code 10 again; nothing else changes |
| K4 | Raising SIO or FPWM0 disturbs the UART/SPMI on SIO | The driver only raises SIO, never lowers it (already true upstream) |
| K5 | PWM clock/period wrong → flicker or no light | mu `_DSD` 24 MHz / 40000 ns = ADT `kbd-backlight` values |
| K6 | Driver bugchecks at start | Demand-start PnP driver, not boot-start: Safe Mode or WinPE can disable it; the update is reversible with `pnputil` |
| K7 | Update touches other drivers | The install updates only `AppleKbdBacklight.inf` |
