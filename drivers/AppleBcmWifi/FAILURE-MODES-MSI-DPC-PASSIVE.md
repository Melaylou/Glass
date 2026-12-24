# AppleBcmWifi: MSI DPC hands the drain to PASSIVE on BACKPLANE (j316c)

Ported from `feat/j316c-bringup` (`d7e0717d`, 0.159). Evidence: j316c msi-wifi-04 (2026-12-16).
- On the `BACKPLANE` TCM backend, `AppleBcmWifiRingSubmit` refuses any submit above `PASSIVE_LEVEL`. The MSI DPC drains the completion rings at `DISPATCH_LEVEL`.
- `AppleBcmWifiHandleEvent` and `AppleBcmWifiHandleRxComplete` repost their buffer and previously discarded a refusal. Only 8 event buffers exist, so scans stalled and firmware trapped.

## Failure modes and mitigations

P1. DPC drain at `DISPATCH_LEVEL` on the `BACKPLANE` backend: every consumed event and RX buffer repost is refused and lost, starving the event channel.
    -> On `APPLE_BCM_WIFI_TCM_BACKEND_BACKPLANE`, `AppleBcmWifiHwDpc` does not call `AppleBcmWifiHwServiceRingsHeld`. It kicks `Context->PollTimer` (`WdfExecutionLevelPassive`) with `WDF_REL_TIMEOUT_IN_MS(0)`, which drains and reposts at `PASSIVE_LEVEL`. Other backends keep the DPC drain.
P2. `PollTimer == NULL`, `PollStopping`, or `DisplayOff != 0`.
    -> The DPC still does not drain at `DISPATCH_LEVEL`; nothing is consumed so no buffers are lost.
P3. Latency when the poll timer has backed off to `PollIdleIntervalMs`.
    -> Clear `Context->PollTimerBackedOff = FALSE` before starting `PollTimer` with `0` ms so the passive drain runs immediately.
P4. Teardown / rundown imbalance (`AppleBcmWifiHwAccessBegin` without `AppleBcmWifiHwAccessEnd`).
    -> The early return in `AppleBcmWifiHwDpc` re-arms `MailboxMask` (if `hw->FirmwareRunning`) and calls `AppleBcmWifiHwAccessEnd(Context)` before returning.
P5. Interrupt mask stays 0 after the ISR masked it.
    -> `AppleBcmWifiHwDpc` still re-arms `MAILBOXMASK` (`IntD2HDoorbell | IntFn0`) while `hw->FirmwareRunning`.
P6. FN0 mailbox data (deep-sleep and halt notifications).
    -> `AppleBcmWifiHwPollService` already reads `AppleBcmWifiHandleMailboxData` on every PASSIVE pass while firmware runs, so it moves with the drain.
P7. Silent repost refusals.
    -> Count `EventRepostRefused`, `RxRepostRefused`, and `MsiDpcDeferred` (`InterlockedIncrement`) in `APPLE_BCM_WIFI_HARDWARE`.
