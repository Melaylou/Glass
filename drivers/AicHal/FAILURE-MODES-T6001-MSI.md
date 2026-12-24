# AicHal T6001 (j316c, M1 Max) MSI bank: failure modes first

## Goal

Give Windows an MSI pool on T6001 so pci.sys can grant a PCIe device a message interrupt.
Today T6001 registers one StandardPin record [4, 1806), so the BCM4387 gets Code 12.

## Facts this rests on

- ADT `/arm-io/apcie` on this Mac: `msi-vector-offset` 0x62d = 1581, `#msi-vectors` 32,
  `msi-address` 0xfffff000. macOS's radio MSI is AIC line 0x62e = 1582. MSI data = line − 1581.
- Mu j316c CSRT (`T600XFamilyPkg/AcpiTables/CSRT.aslc`): AIC2, chip 0x6001, nr_irq 1806.
  AicHal compares nr_irq with the hardware MAXNUMIRQ on every boot and refuses a mismatch;
  Windows boots, so 1806 is a hardware fact.
- The same CSRT's ALI2 aliases: published 991–997, physical 1097, 1109, 1190, 1207, 1224, 1613.
- The T6020 path (same HAL code, other constants) has granted MSIs on J414s hardware
  (AppleSdhc problem=0 with an MSI).

## Design

- `aic2_platform.h`: T6001 constants and `ntasi_aic2_is_t6001_m1_max_msi_profile()`
  (generation 2, chip 0x6001, nr_irq 1806, all three exact).
- A portable builder and graft for any (first, last, nr_irq) bank, used by the HAL's non-T6020
  path (today T6031 only). The T6020 path stays byte-for-byte as it is.
- `NtasiQueryMsiBankProfile` returns T6001's bank; every existing consumer (line description,
  carrier graft, alias-vs-MSI check at registration, MSI counters) follows from that.
- Diagnostics: expected nr_irq and the "profile miss" mark also know 0x6001.

## Failure modes

| # | Failure | Handling | Covered by |
|---|---|---|---|
| F1 | Another chip (T6000 j316s, QEMU, T6002) is treated as T6001 | Predicate needs chip 0x6001 + gen 2 + nr_irq 1806 exactly | host test |
| F2 | T6001 with a different nr_irq | No bank; old single record; profile-miss mark | host test + code |
| F3 | Wrong MSI range (not the ADT's) | Constants pinned to the ADT values in a test | host test |
| F4 | An ALI2 alias overlaps the MSI range | Existing registration check fails closed (boot stops); the real j316c CSRT bytes are tested disjoint | host test (real CSRT) |
| F5 | Partition has a gap or overlap, or the graft moves the wrong edge | Builder output and graft tested exactly; bad inputs refused | host test |
| F6 | T6020/T6031 behaviour changes | T6020 path untouched; existing tests; T6031 values equal before/after | host test |
| F7 | Kernel 26300 rejects three records where it took one | Not testable on the host. Same records and private ABI as T6020 (proven on 26100/26200 J414s). Undo: restore the old DLL (Windows or WinPE) | hardware boot |
| F8 | MSIs granted but never delivered (Aura has not programmed the port decoder) | Expected until Aura step; identify needs no delivery | later step |
| F9 | A device already wired to a line in 1581–1612 | None found: every published line is < 1024 via ALI2, physical aliases outside the range | host test (real CSRT) |
