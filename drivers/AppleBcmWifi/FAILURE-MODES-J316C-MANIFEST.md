# j316c firmware package and manifest (step 3d-1): failure modes first

## Facts this is built on (macOS on the target, 2026-12-10)

- AppleBCMWLANCore: ChipSet 4387, `chip='s=C2' module='M=TPHN m=4.7 V=u'`.
  `RequestedFiles`:
  - `C-4387__s-C2/madagascar.trx` (the base image, no antenna suffix);
  - `madagascar-X3.txcb`;
  - `madagascar-X3.clmb`;
  - `P-madagascar-X3_M-TPHN_V-u__m-4.7.txt`.
- ADT `wlan`: `module-instance` = madagascar, `wifi-antenna-sku-info` = "X3". There is no
  `madagascar.sig` in the store.
- Bluetooth (system_profiler): BCM_4387, firmware 24.2.643.5968. That is the store file
  `BCM4387C2_24.2.643.5968_…_MadagascarES2_…_USI_….bin`, plus the matching `.ptb`.
- Windows PCI: Wi-Fi `14e4:4433` rev 07, Bluetooth `14e4:5f71` (J414s has 5f72).
- ADT calibration properties: `wifi-calibration-msf` (2216 bytes),
  `bluetooth-taurus-calibration` and `-bf` (6360 bytes each).

## Contract

The schema-2 manifest gains a third machine: `J316c` / `apple,j316c` / `apple,madagascar`,
`14e4:4433` / `14e4:5f71` / `BCM4387`, family `C-4387__s-<rev>`. On this board the CLM and
TxCap names carry the antenna SKU (`madagascar-<sku>.clmb/.txcb`), because that is what macOS
loads. The firmware is the antenna-less `madagascar.trx`. J414s and J516c rules do not change.

## Failure modes

| # | Failure | Handling | Covered by |
|---|---|---|---|
| M1 | j316c identity with BCM4388 PCI/chip values (or the reverse) | "pci identity mismatch" | host test |
| M2 | Family prefix of the other chip (`C-4388__s-` on j316c) | family error | host test |
| M3 | CLM/TxCap for a different antenna, or antenna-less, on j316c | fixed-name error | host test |
| M4 | An antenna variant `.trx` (e.g. `madagascar-X3.trx`) | fixed-name error (macOS loads the base image) | host test |
| M5 | NVRAM of another board, antenna, module or version | NVRAM name errors | host test |
| M6 | Bluetooth file for another board or chip (e.g. a Tokara or BCM4388 name) | Bluetooth name error | host test |
| M7 | J414s/J516c manifests regress | existing tests unchanged and passing | host test |
| M8 | Staging tool cannot read a fact from macOS (no RequestedFiles, no ADT property) | stops, writes nothing | tool |
| M9 | A staged file differs from its manifest hash | stops; the driver re-verifies SHA-256 at load anyway | tool + driver |
| M10 | Apple firmware or per-unit calibration lands in a repo | the tool refuses output paths inside a git work tree | tool |
| M11 | Staged manifest is not accepted by the driver's own parser | the tool's output is run through `AppleBcmWifiManifestCheck` (the driver's parser) | E2E check |
