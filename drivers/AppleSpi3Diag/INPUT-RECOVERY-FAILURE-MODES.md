# AppleSpi3Diag: input recovery and record

On 2026-12-22 (j316c) the keyboard and trackpad stopped together at the end of
a session. The driver switches input off for good after three failed reads in a
row, and both devices share that switch. It kept no record, so whether this
happened is not proven.

`Device Parameters\InputRecovery` (DWORD): absent or 0 = behaviour of 0.22.1.0;
1 = recovery and record for one start, removed before the first use; 2 = always.

- **I1** the new code crashes Windows at start: the permission is removed and
  flushed when the device is added, so the next start runs the old behaviour.
- **I2** reads fail for a short time: retry with a growing pause (10 to 250 ms)
  and keep the ready interrupt armed; input returns with the next good read.
- **I3** reads fail for good: the pause bounds the load; input stays dead as
  before, but the record names the status codes.
- **I4** the ready line is asserted and no service pass ran since the last look
  (lost interrupt): the timer runs one pass and arms the interrupt again.
  A ready line that is asserted at that moment only is not counted: the timer
  looks again after 50 ms.
- **I5** timer and interrupt work read the bus at the same time: both hold the
  transport lock.
- **I6** the device stops while the timer runs or starts itself again: the
  timer checks a flag, and the stop path cancels it twice and waits.
- **I7** the machine is powered off hard: the record is flushed when an error
  or rescue was counted and once a minute; the last minute can be missing.
- **I8** the next start overwrites the record: the first write of a start moves
  the older one to `InputRecordPrev`.
- **I9** input is dead and the record shows no errors, a quiet ready line and
  regular writes: the fault is not in this driver's receive path.
- **I10** a permitted start leaves no record (j316c, 2026-12-22, 0.22.2.0: the
  permission was used up, no record followed). Each step now leaves its status:
  `InputStartRemove`, `InputStartFlush`, `InputStartFlushRetry` (only after a
  failed flush), `InputStartActive`, `InputStartTimer` (all bits set = not
  reached) and `InputStartTicks` (bit 0 the timer ran, bit 1 it was allowed to,
  bit 2 input was on).
- **I11** the first flush fails because the device is added early in the boot:
  flushed again when the device is running; if that fails too, this start keeps
  the old behaviour.
