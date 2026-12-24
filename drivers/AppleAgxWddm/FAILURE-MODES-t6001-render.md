# Multi-cluster G13 renders on firmware 27.2: failure modes

Written before the code. Scope: `core/agxw_g14_v27_2_job.c` (render unit scratch,
vertex command) and the fault ring in `km/AppleAgxWddmUnifiedRender.c`.
Reference: Linux `drivers/gpu/drm/asahi` (`buffer.rs new_scene`, `queue/render.rs
get_tiling_params`, `g14_v27_2_render.rs encode_vertex`).

T6001 has 4 clusters. Three sizes were those of the single-cluster M1.

| # | Failure | Consequence | Must hold |
|---|---|---|---|
| 1 | Preemption buffers sized for one cluster. Linux: 0x540 / 0x280 / 0x20 times (clusters + 1) when clusters > 1. With 4 clusters buffer 1 needs 0x1a40, its slot is 0x1000, so it runs over buffers 2 and 3. | GPU state of one buffer is overwritten by another. | Every buffer the job names is disjoint from the others and inside the unit's mapping, for 1 to 8 clusters. |
| 2 | User buffer of 0x1000. Linux: 0x10080 when clusters > 1. | Firmware list runs into the heap metadata. | As 1. |
| 3 | Vertex `unk_f0` is a constant 0x1c. Linux G13: 0x1c + align(meta1_blocks, 4). | Wrong parameter-buffer reserve for the job. | Equal to Linux's formula for every size; 0x1c on one cluster. |
| 4 | A larger scratch reaches the next unit's address or the compute buffers. | Map fails or aliases. | Units keep an unmapped gap (static assertion). |
| 5 | The scrub or the byte count keeps the old size. | One VM's data stays for the next. | Both use the one size constant. |

Fault ring (`AgxwFaultRing`, first 16 failures of a start):

| # | Failure | Must hold |
|---|---|---|
| 6 | Values of an earlier start are read as this start's. | The value is deleted when a start begins; absent means none recorded. |
| 7 | Recorded after recovery, when the registers and the inflight job are gone. | Recorded before recovery starts. |
| 8 | A stale firmware event is taken for this failure. | Each record keeps the running event count, so an unchanged count shows it. |
| 9 | "Not mapped" and "not looked up" read the same. | The lookup result is stored; it starts as "not looked up". |
| 10 | The ring overwrites the first failures with later ones. | Records stop at 16; the total keeps counting. |

## Firmware lock around context-table changes (0.1.960.5)

Written before the code. `handoff_lock` / `handoff_unlock` in `core/agxw_g14_v27_2_boot.c`.
Reference: Linux `mmu.rs Handoff::lock/unlock`; the 13.5 path (`km/AppleAgxWddmUat.c`) and
`core/agxw_agx3_boot.c` follow it already.

| # | Failure | Must hold |
|---|---|---|
| 11 | Release does not give the firmware its turn. Firmware that backed off waits until the driver's next change. | Release writes turn = 1, then lock_ap = 0. |
| 12 | Both sides want the lock and neither steps back. | While it is the firmware's turn the driver clears lock_ap and waits for turn = 0. |
| 13 | The driver sets the turn itself when it takes the lock. | Taking the lock never writes the turn. |
| 14 | The firmware never lets go. | One time limit for the whole attempt; on expiry lock_ap is 0 and the change is refused. |
| 15 | Both sides inside. | lock_ap is visible to the firmware before lock_fw is read. |

## Failure record, version 2 (0.1.960.5)

| # | Failure | Must hold |
|---|---|---|
| 16 | Early failures fill the ring and the silent hangs that come later are not kept (seen 2026-12-22: 65 reported failures, 7 silent hangs). | 12 records for the first failures, 4 only for hangs without a firmware report. |
| 17 | A hang record shows the fault registers of an earlier failure. | On a time limit the registers are read again before the record is made. |
| 18 | A compute failure shows the size and stream of the last render. | The record names the job kind and takes the stream address from the oldest unfinished job itself. |
| 19 | The command stream is not mapped, or its bytes cannot be read. | The byte count says how much was read; 0 = none. |
| 21 | Counters of an earlier start pass for this one. | The render count is cleared when a start begins. |
| 20 | A reader takes a half-written record. | The count goes up only after the record is complete. |

## Shader record (0.1.960.6)

Written before the code. `AgxwFaultShaders`: for each recorded compute failure, the programs its
stream starts, looked at before the job was sent and again when it failed. It refuses nothing.
Reference for the walk: Mesa `cmdbuf.xml` (CDM Launch, USC words) and the zero-program check of the
G14 path (`km/AppleAgxWddmSubmitSync.c`).

| # | Failure | Must hold |
|---|---|---|
| 22 | The program was empty when the job was sent and was filled in later; the record made at the failure shows good code. | Looked at both times; both results are in the record. |
| 23 | "Empty", "not mapped" and "not looked at" read the same. | A result code per program; it starts as "not looked at". |
| 24 | The look before sending belongs to another job that used the same stream address. | Matched by job number and stream address; no match is said so. |
| 25 | Damaged stream or pipeline words lead the walk out of the bytes read, or to a wrong address. | Every step is checked against the bytes read; an unknown word ends the walk; an address is used only if the page tables map it. |
| 26 | The stream starts more programs than are kept and the failing one is not among them. | The number of programs seen is stored next to the number kept. |
| 27 | Nothing failed, so nothing says whether empty programs were sent. | Counters of jobs and programs looked at, empty and unreadable, written also without a failure. |
| 28 | The added record breaks the readers of `AgxwFaultRing`. | A value of its own, below 16344 bytes; `AgxwFaultRing` keeps its layout. |
| 29 | Values of an earlier start are read as this start's. | Deleted when a start begins. |

## Shader record, version 2 (0.1.960.7)

Written before the code. The GPU reads some pages through a driver-owned 16 KiB copy ("shadow
page") of four 4 KiB Windows pages. The record now says whether such a copy was out of date.

| # | Failure | Must hold |
|---|---|---|
| 30 | An empty program is recorded, but not whether the copy is out of date or the code was never written. | For a shadow page the same bytes of the Windows pages are read too; the result says same or different. |
| 31 | The GPU wrote the shadow page, so it is newer than its source, and is taken for out of date. | Pages with GPU writes and pages whose shadow is the original are marked and never counted as out of date. |
| 32 | "Not a shadow page", "shadow, not compared" and "shadow, same" read the same. | A flag for each. |
| 33 | The comparison changes what the GPU sees and hides the fault. | It only cleans and reads the source pages, which the GPU does not use for a shadow page; the shadow is not written, no copy is started, no ownership or dirty state changes. |
| 34 | The general read goes through the CPU cache and shows bytes the shadow page does not hold. | The shadow is also read through the driver's own mapping; a difference between the two is flagged. |
| 35 | The preshader is empty or not mapped and the program looks good. | Main program and preshader each have their own result; "no preshader" is told apart from "not reached". |
| 36 | A full-refresh request is skipped because the process's count of shadow pages is zero, and nothing shows whether that count is right. | Requests and skips are counted with the reason; jobs that use a shadow page while the count says zero are counted apart. |
| 37 | The looks hold the lock long enough to change the test. | Total and longest time before sending are in the record. |
| 38 | The value outgrows the registry's 16344 bytes. | Checked when the driver is built. |

## Reset clears old scheduler requests, and waits by the clock (0.1.960.8)

Written before the code. Seen 2026-12-22 09:58: a preempt request from before a reset was answered
after it, and Windows stopped with 0x119 (1, 0x120, 0x121). Reference: the older reset path,
`AgxwCompletionAbandonAfterDmaStopLocked`.

| # | Failure | Must hold |
|---|---|---|
| 39 | A preempt request from before the reset is answered after it. | The reset empties the request queue and its transaction. |
| 40 | The worker answers between the moment the reset drops the old jobs and the moment it empties the queue. | The reset owns the preempt drain before it drops anything and gives it back only after the queue is empty. |
| 41 | A submit held behind the request, or one already on its way, reaches the GPU after the reset. | Admission is closed first and submits under way are waited for; held and dependent submits are discarded, not completed. |
| 42 | Admission stays closed after the reset and no job is ever sent again. | It is reopened on every path on which the queue was emptied. |
| 43 | The reset waits for ever for the worker or a submit. | One second each, by the clock, outside DeviceLock; an expiry is counted and nothing the worker owns is touched. |
| 44 | CPU-finished paging results are thrown away and paging stops. | The paging queue is not touched (as the older path keeps it at a reset). |
| 45 | The 6.5 s wait lasts 27 s, because sleeps are counted. | Interrupt time decides. |
| 46 | When the wait ends the GPU is switched off, or jobs of other processes stay queued across the reset. | The job is given up exactly as when its own time limit ends (result -9), then everything is dropped. |

## CPU cache clean before compute jobs, and what a failing job reads (0.1.960.8)

| # | Failure | Must hold |
|---|---|---|
| 47 | Pages Windows maps write-combined are touched through a cached mapping. | Only pages the binding registry proves write-back, checked again for this process, address and page. |
| 48 | The clean does nothing on this CPU, so the test proves nothing. | Clean by address (`dc cvac`), the primitive the shadow copies already use; not `KeFlushIoBuffers`, which may skip the work and interrupts all CPUs. |
| 49 | "Nothing needed cleaning", "failed" and "stopped early" read the same. | Separate counters, and the count of the failing job in its record. |
| 50 | The clean holds the lock so long that it changes the result by timing alone. | Limit of 50 ms a job; total and longest time recorded; it can be switched off (`AgxwComputeClean` = 0) to compare with the same driver. |
| 51 | A clean that fails refuses the job. | It never refuses anything. |
| 52 | Damaged pipeline words lead to a wrong read. | Same bounds as 25; an address is used only if the page tables map it. |
| 53 | One pipeline with many inputs hides the others. | The room is shared between the programs of the stream, uniforms first (they hold addresses); the number seen is stored. |
| 54 | A number in the data is taken for an address. | The record gives the page entry behind it, or "not mapped"; it claims nothing more. |
| 55 | The record breaks the readers of the older values, or outgrows 16344 bytes. | A value of its own, size checked when the driver is built, deleted when a start begins. |

## Job records the firmware reads, kept as Linux keeps them (0.1.960.9)

Written before the code. Reference: Linux e4f5a140 `gpu/v27_2.rs` (CommandPool, channels) and
`g14_v27_2.rs` (free_slots, retire_slot).

| # | Failure | Must hold |
|---|---|---|
| 56 | The firmware reads an old submission, stream or tracking record from its own cache. | Submission rings, streams and tracking are mapped uncached for the firmware, as in Linux. |
| 57 | The host rewrites a record the firmware still reads after it unlinked the slot. | Commands, streams, tracking, cursors and stamps all have two buffers; the next job of a slot takes the one not published last. |
| 58 | Retirement, the link test or the timestamps look at the spare buffer. | They use the buffer published last; only encoding uses the spare. |
| 59 | The cursor of an earlier job is still in the buffer and unlinks the slot too early. | The cursor is cleared before each use. |
| 60 | A slot whose record the firmware has not written yet is given out. | Such slots are skipped while others are free. |
| 61 | A failed job never gets its record; slots are lost one by one until no job can be sent. | After a completed recovery no slot waits for a record; with nothing in flight, a slot that only waits is given out as before. Never stricter than 0.1.960.8 on an idle GPU. |
| 62 | The last free slots are taken while others are unsettled and every slot ends up linked. | A further job is held back while others run, unless two slots stay free after it (the next render needs two). |
| 62a | A held-back job is refused; the kernel driver does not retry a refused job but breaks the process or gives up the GPU. | The question "may another job be sent" says no, and the job waits in the queue as for any other reason; allocation refuses nothing 0.1.960.8 would have sent. |

## Record of the newest jobs, passed ones too (0.1.960.9)

| # | Failure | Must hold |
|---|---|---|
| 63 | Only failures are recorded, so "always fails after a render" cannot be checked. | Every job is recorded with kind, result and what ran before it; counters cover all jobs, also after the ring wrapped. |
| 64 | Compute and render, or "failed" and "dropped with another job", read the same. | A field for the kind; results: unfinished, passed, failed (oldest at the recovery), dropped with it. |
| 65 | The first failures are overwritten by later jobs. | The first 96 jobs have places of their own. |
| 66 | A job finishes after its place was reused and writes into another job's record. | The place is found by job number and refused if the number is too old. |
| 67 | A page table change between two jobs is missed after a recovery. | Counted where slot 5 is written, not at the hand-off; the page root of each job is stored as well. |
| 68 | The record changes the job. | It writes only host memory and reads only what the driver already reads. |
| 69 | A new job state after a cold restart continues counts of the old one. | A new session is counted and starts with "nothing before". |
| 70 | The value outgrows 16344 bytes. | Checked when the driver is built. |

## One context slot per address space (0.1.960.10)

Written before the code. Seen 2026-12-22 12:00: all programs shared context slot 5 and its root was
replaced at each program change. The first job after a change failed 66 of 66 times without a recovery
before it; the same stream passed when a recovery came first. Reference: Linux e4f5a140 `mmu.rs`
(`bind_inner`, `VmInner::drop`), `g14_v27_2_render.rs` (`prepare`), `g14_v27_2.rs` (`pump`).

| # | Failure | Must hold |
|---|---|---|
| 71 | A slot in use gets another root. | A slot belongs to one process and root while a device uses it. A program change writes no slot. A root that moves on an idle device takes another slot. |
| 72 | Devices of one process with one root get different slots, and overlap or flushes between them break. | Same process and root: same slot, counted. |
| 73 | A returned slot is given out again at once. | The slot returned longest ago is taken, never used ones first. |
| 74 | Windows frees a root a slot still names. | The last user leaving points the slot at the empty root and flushes it before the destroy returns; if that fails the slot is never given out again. |
| 75 | A page table change of a program that is not current is not flushed, because it used to be flushed at the next switch. | It is flushed in the slot of that process as soon as the slot names its root, and a switch flushes the incoming slot too. |
| 76 | A page table page recycled from one process to another is still cached under the first one's slot. | Everything is flushed before such a page is used again. |
| 77 | The job names the old slot after a hand-off. | The hand-off sets the job's slot together with its roots, before anything is encoded or flushed. |
| 78 | The firmware uses the drawing memory (parameter buffer) with the slot of the program before. | After a change of slot or root the next render rebuilds the binding, as Linux does when a buffer slot changed hands and as we do after a recovery. |
| 79 | No slot is free. | The set-root call says so for this device only; nothing in use is taken away. |
| 80 | After a power loss the driver believes slots are still written. | The restart forgets what was written, not who owns which slot. |
| 81 | A recovery or a reset empties the slot of a live process. | They only end "current"; the slot goes with its last device. |
| 82 | Other chips change behaviour. | Only the 27.2 G13/G14 backend uses this; the others keep the shared slot. |

## No overlapping renders on 27.2 (0.1.960.10)

| # | Failure | Must hold |
|---|---|---|
| 83 | A render sent while another runs never finishes, and no job runs after it (1 of 1 on record). Linux overlaps only on one queue, after the first tiler is done, with the second fragment held back and the command's fragment barriers set; we checked none of these. | A render waits for the one before it. |
| 84 | The waiting render is refused and breaks its process. | "May another be sent" says no; it stays queued (as 62a). |

## Finishing a compute job as Linux does (0.1.960.11)

Written before the code. Seen in 10 first hangs over five starts: every queue had retired = fetched =
written, one finish stamp was missing, no recovery was asked for. 6 were compute, 4 render. Reference:
Linux e4f5a140 `g14_v27_2.rs` (`service_locked`): a compute job is done when the retired position passed
it, the stamp is not asked for. `render_done` asks for position and stamp of both queues. Why the stamp
stays missing is not known.

| # | Failure | Must hold |
|---|---|---|
| 85 | A compute job the GPU finished waits for a stamp that never comes, and Windows resets the GPU. | The retired position alone finishes it. |
| 86 | The job is finished, but the "is the GPU idle" proof still asks for the stamp: no hand-off, no destroy. | Same rule in every place that reads the compute stamp as proof. |
| 87 | A compute job is finished before the GPU is done with it. | Never before the retired position passed it, also when the stamp is there or the ring wrapped. |
| 88 | A job the firmware stopped is taken for finished, since it leaves the queue without its stamp. | The firmware's reports and the recovery phase are read first, as in Linux; then nothing is finished here. |
| 89 | Renders change too. | A render needs position and stamp of both queues, as before. |
| 90 | The missing stamps are no longer seen, and the cause is never found. | Each one is recorded with GPU times and the firmware's own stamp, and whether the stamp came later. |
| 91 | A stamp that is only a moment late is recorded as missing. | Position first, then a barrier, then the stamp; a later arrival is noted in the record. |

## Record of failed jobs (0.1.960.11)

| # | Failure | Must hold |
|---|---|---|
| 92 | The failed job is pushed out by the next 128 jobs (3 of 3 on 2026-12-22 12:37). | Places of its own: the first 16 and the newest 16. |
| 93 | The queues are read after the recovery changed them. | Read before the recovery touches anything. |
| 94 | Jobs without a stamp push out the failed ones. | Separate places. |

## Record of frame times (0.1.960.11)

| # | Failure | Must hold |
|---|---|---|
| 95 | It is not visible where a frame was lost. | Three times per frame: Windows asked, sent to the panel, shown. The largest part above its normal length is named. |
| 96 | A still desktop counts as lost frames. | A gap over 250 ms is a pause, counted apart. |
| 97 | The times of one frame are mixed with another's. | Found by the flip's own number; if it is not there the frame is counted as unmatched, nothing is guessed. |
| 98 | The record slows the frames it measures. | No lock, no wait, host memory only; written to the registry at most every 10 s. |
| 99 | A video in the middle of the start is overwritten by later frames. | Counters per 10 s over 21 minutes, and separate places for late frames. |

## Finished pictures only (0.1.960.12)

Written before the code. Seen on 2026-12-22 (video, 60 fps): for one refresh the panel shows a picture dwm
is still drawing. On generation 13 the graphics library handed a picture over as soon as its drawing was
given to Windows, and the kernel driver only knows of drawing that has reached it. A later step that still
waits in the Windows scheduler is not known, so the picture goes out between two steps. Reference: our 13.5
library (`7f727499`, Glass#120): "G13 needs completion before handoff, including linear scanout".

| # | Failure | Must hold |
|---|---|---|
| 100 | A picture is shown before all its steps are drawn. | The library waits until the GPU finished all of them, then hands it over. |
| 101 | The wait never ends after a GPU reset. | The wait looks at the device each 1 ms and stops when it was removed; there is a deadline. |
| 102 | It cannot be told from a record whether 100 still happens. | The kernel driver counts drawing that reaches the picture Windows asked for last. Once per submission, not per page. |

## Speed of the GPU (0.1.960.12)

| # | Failure | Must hold |
|---|---|---|
| 103 | A made-up speed is reported (388 MHz in every record so far: the firmware's word counts in hundredths, the reader took it for a step and fell back to step 1). | Words and scale as in Linux (`PERF_WORDS`: state 0x38, target 0x50, power 0x218, hundredths). A value outside the table is reported as it is, without a frequency. |
| 104 | An old value is read from the CPU cache. | The memory is mapped write-combined (`AgxwG17GraphAllocate`), so every read is from memory; Linux maps it cached and invalidates first (`fresh_word`). |
| 105 | One sample at an idle moment is taken for the speed while drawing. | Counted per finished render, with the drawing time, per step. |
