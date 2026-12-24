# AppleDart.sys on a T6000 DART (j316c, step 3c): failure modes first

## What changes

The NWH2 ABI v3 handoff (aura `docs/j316c-wlan-dart-step3a.md` / `-step3b.md`, Mu `a7fcda9`)
hands Windows SID 1 of `dart-apcie0` on j316c. That is a `dart,t6000` DART at 0x581008000
(ADT, verified with ioreg), not the J414s T8110 at 0x594000000. Mu's DRT0 publishes the base
in DRTB/DRTH and the new **DRTG** method (1 = T8110, 2 = T6000).

On the 2026-12-09 23:38 boot, AppleDart 0.8.0.0 bound to DRT0 and refused it in ACPI
discovery, before mapping anything (telemetry: `NTASI_DART_ACPI_ERR_DART_BASE_MISMATCH`).

T6000 support needs four things. Nothing else changes, because the T6000 and T8110 PTE
formats are the same parameter set in `AppleDartCore.c`.

1. **Discovery**: an optional DRTG (absent = 1). Generation 2 pins the j316c aperture
   0x581008000/+0x4000, exactly as generation 1 pins 0x594000000.
2. **Descriptor**: generation 1 accepts Version 2 with Reserved 0. Generation 2 accepts
   Version 3 with Reserved (DartGeneration) 2. Every other rule is shared.
3. **Inherited domain (read-only)**, T6000 registers (Aura `src/dart.c`, Linux `apple-dart.c`
   t8020/t6000):
   - CONFIG 0x60 bit 15 (LOCK) clear;
   - ERROR 0x40 bit 31 clear;
   - STREAM_COMMAND 0x20 BUSY (bit 2) clear;
   - ENABLED_STREAMS 0xFC bit 1 set;
   - TCR(1) 0x104 with TRANSLATE (bit 7) set and BYPASS_DART (bit 8) / BYPASS_DAPF (bit 12)
     clear. Other TCR bits are allowed, because iBoot leaves bit 24 set and Aura keeps it;
   - TTBR(1,0) 0x210 == VALID (bit 31) | L1 >> 12;
   - TTBR(1,1..3) 0x214..0x21C not valid.
4. **TLB flush (the only writes)**: STREAM_SELECT 0x34 = BIT(1), then STREAM_COMMAND 0x20 =
   INVALIDATE (bit 20), then poll 0x20 until BUSY (bit 2) clears, bounded. This is the same
   sequence as Aura `dart_t8020_tlb_invalidate` and Linux `apple_dart_t8020_hw_stream_command`.

## Failure modes

| # | Failure | What the code does | Covered by |
|---|---|---|---|
| T1 | DRTG absent (old Mu) | Generation 1, J414s behaviour unchanged | discovery |
| T2 | DRTG is 2 but DRTB is not 0x581008000 (wrong board, truncation) | `DART_BASE_MISMATCH` before any mapping | host test (acpi) |
| T3 | DRTG has an unknown value | Fail closed, nothing mapped | discovery |
| T4 | v2 descriptor under generation 2, or v3 under generation 1 | Version error | host test (handoff) |
| T5 | v3 descriptor whose DartGeneration is not 2 | Reserved-field error | host test (handoff) |
| T6 | DART locked by iBoot | `LOCKED`, nothing written | host test (t6000) |
| T7 | A fault is pending | `FAULT_PENDING`, nothing written | host test (t6000) |
| T8 | SID 1 not enabled, translate off, or bypass set | `TCR`/`STREAM` error | host test (t6000) |
| T9 | TTBR(1,0) does not point at this carveout's L1, or another TTBR is valid | `READBACK`/`TTBR` error: not our domain | host test (t6000) |
| T10 | A stream command is busy at adoption | `BUSY` | host test (t6000) |
| T11 | The flush never completes | Bounded poll, then `TIMEOUT`, provider fails closed (as T8110) | host test (t6000) |
| T12 | A write to any other offset or value | Write-permission predicate per generation; validation is read-only | host test (t6000: no write during validate) |
| T13 | STREAM_SELECT left pointing at SID 1 | Harmless: the next command selects again. Only AppleDart issues commands on this DART while Windows runs | — |
| T14 | No MSI decoder (3a does not program it) | Not this driver's concern: AppleBcmWifi polls (3d) | — |
