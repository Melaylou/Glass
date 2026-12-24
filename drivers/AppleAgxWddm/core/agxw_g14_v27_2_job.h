/* SPDX-License-Identifier: MIT */
#ifndef AGXW_G14_V27_2_JOB_H
#define AGXW_G14_V27_2_JOB_H
/*
 * J313 (T8103, Apple M1 G13G, macOS 27.2.1 / 26B131 / RTKit v12)
 * render & compute job engine, WDK-free and polled.
 *
 * Dispatched from core/agxw_agx3_job.c when boot->config.is_g14_v27_2 != 0.
 * Implements Linux's hardware-verified g14_v27_2 (26B131) G13G render/compute
 * submission, tiling parameter calculation, dynamic parameter buffer growth
 * (InitBuffer Rebuild/Grow + synchronous GrowTVB reply), persistent TA/FS/CP
 * queues, 48-slot double-buffered command pool, and 4-phase same-boot recovery.
 */
#include <stddef.h>
#include <stdint.h>
#include "agxw_agx3_job.h"

#if defined(__cplusplus)
extern "C" {
#endif

int agxw_g14_v27_2_job_open(struct agxw_g17_job *job, struct agxw_g17_boot *boot,
                            const struct agxw_g17_job_ops *ops, const uint8_t *gfx_data_view,
                            const struct agxw_g17_job_vm *vm, const void *first,
                            size_t first_bytes);

int agxw_g14_v27_2_job_open_compute(struct agxw_g17_job *job, struct agxw_g17_boot *boot,
                                    const struct agxw_g17_job_ops *ops,
                                    const uint8_t *gfx_data_view,
                                    const struct agxw_g17_job_vm *vm, const void *first,
                                    size_t first_bytes);

int agxw_g14_v27_2_job_prepare_graphics(struct agxw_g17_job *job, const void *command,
                                        size_t bytes);

int agxw_g14_v27_2_job_check_command(
    struct agxw_g17_job *job, const void *command, size_t command_bytes, int compare,
    int (*vm_covers)(void *context, uint64_t va, uint64_t size, int write), void *vm_context,
    struct agxw_g17_job_refusal *refusal);

int agxw_g14_v27_2_job_check_compute(struct agxw_g17_job *job, const void *payload, size_t bytes);

int agxw_g14_v27_2_job_check_compute_vm(struct agxw_g17_job *job,
                                        struct agxw_kernel_uat_mapper *mapper, const void *payload,
                                        size_t bytes);

int agxw_g14_v27_2_job_check_render_vm(struct agxw_g17_job *job,
                                       struct agxw_kernel_uat_mapper *mapper, const void *payload,
                                       size_t bytes);

int agxw_g14_v27_2_job_submit(struct agxw_g17_job *job, const void *command, size_t command_bytes,
                              uint64_t tag, const struct agxw_g17_job_expect *expect);

int agxw_g14_v27_2_job_submit_compute(struct agxw_g17_job *job, const void *payload, size_t bytes,
                                      uint64_t tag);

void agxw_g14_v27_2_job_set_usc_base(struct agxw_g17_job *job, uint64_t usc_base);
void agxw_g14_v27_2_job_set_barriers(struct agxw_g17_job *job, uint32_t submit_fence,
                                     uint16_t vdm_barrier, uint16_t cdm_barrier);
void agxw_g14_v27_2_job_set_barriers_ctx(struct agxw_g17_job *job, uint32_t submit_fence,
                                         uint32_t context_id, uint16_t vdm_barrier,
                                         uint16_t cdm_barrier);
void agxw_g14_v27_2_job_set_cluster_ta_mode(struct agxw_g17_job *job, uint32_t mode);

int agxw_g14_v27_2_job_service(struct agxw_g17_job *job, uint64_t *tag);
int agxw_g14_v27_2_job_recover(struct agxw_g17_job *job);
void agxw_g14_v27_2_job_fail_stop(struct agxw_g17_job *job, int status, uint64_t detail);

int agxw_g14_v27_2_job_retirement_proven(struct agxw_g17_job *job);
int agxw_g14_v27_2_job_generation_retired_proven(struct agxw_g17_job *job, uint32_t generation);
int agxw_g14_v27_2_job_compute_generation_retired_proven(struct agxw_g17_job *job,
                                                         uint32_t generation);
int agxw_g14_v27_2_job_can_pipeline(const struct agxw_g17_job *job, const void *command,
                                    size_t bytes);
int agxw_g14_v27_2_job_can_pipeline_compute(const struct agxw_g17_job *job);
int agxw_g14_v27_2_job_can_pipeline_compute_cmd(const struct agxw_g17_job *job, const void *payload,
                                                size_t bytes);
int agxw_g14_v27_2_job_needs_settle(const struct agxw_g17_job *job);
int agxw_g14_v27_2_job_tail_needs_settle(const struct agxw_g17_job *job);
int agxw_g14_v27_2_job_read_timestamps(const struct agxw_g17_job *job, uint32_t generation,
                                       uint64_t *ta_start, uint64_t *ta_end,
                                       uint64_t *frag_start, uint64_t *frag_end);
int agxw_g14_v27_2_job_read_compute_timestamps(const struct agxw_g17_job *job, uint32_t generation,
                                               uint64_t *start_out, uint64_t *end_out);
int agxw_g14_v27_2_job_handoff_ready(struct agxw_g17_job *job);

uint32_t agxw_g14_v27_2_job_collect_objects(struct agxw_g17_job *job,
                                            const struct agxw_g17_job_object **out,
                                            uint32_t capacity);

int agxw_g14_v27_2_job_scrub(struct agxw_g17_job *job);

int agxw_g14_v27_2_job_rebind_ex(struct agxw_g17_job *job, const struct agxw_g17_job_vm *vm,
                                 uint32_t flags);

int agxw_g14_v27_2_job_handoff_fast(struct agxw_g17_job *job, const struct agxw_g17_job_vm *vm);

int agxw_g14_v27_2_job_ta_split_ready_at(const struct agxw_g17_job *job,
                                         uint32_t expected_outer_head);

void agxw_g14_v27_2_job_stall_progress(struct agxw_g17_job *job, int snapshot_trace,
                                       struct agxw_g17_stall_progress *out);

/* The queues and the oldest unfinished job as they are now (before recovery). Index 0 tiler,
 * 1 fragment, 2 compute; a cursor triple is retired, fetched, written. */
#define AGXW_G14V27_HANG_RENDER 1u
#define AGXW_G14V27_HANG_COMPUTE 2u
struct agxw_g14v27_hang_evidence
{
    uint32_t cursors[3][3];
    uint32_t stamps[3];
    uint32_t expected[3]; /* 0: nothing unfinished in that queue */
    uint32_t kind;        /* AGXW_G14V27_HANG_*, 0 = no job */
    uint32_t phase;       /* firmware recovery phase */
    uint32_t abandoned;   /* recoveries so far that gave up on the firmware */
    uint32_t orders;
    uint32_t renders;
    uint32_t computes;
    uint32_t generation;  /* of the oldest job, among its kind */
    uint64_t stream_base; /* the oldest job's own command stream */
    uint64_t stream_end;  /* compute only */
};
void agxw_g14_v27_2_job_hang_evidence(const struct agxw_g17_job *job,
                                      struct agxw_g14v27_hang_evidence *out);

/* The newest jobs of all kinds, passed ones too, in memory of the caller (which outlives a job
 * state): the first jobs in places of their own, later ones in a ring, and counters over all.
 * Written under the caller's lock; host memory only. */
#define AGXW_G14V27_HISTORY_MAGIC UINT32_C(0x31484A41) /* 'AJH1' */
#define AGXW_G14V27_HISTORY_FIRST 96u
#define AGXW_G14V27_HISTORY_LAST 128u
enum agxw_g14v27_history_result {
    AGXW_G14V27_JOB_UNFINISHED = 0,
    AGXW_G14V27_JOB_PASSED = 1,
    AGXW_G14V27_JOB_FAILED = 2, /* the oldest job when a recovery began */
    AGXW_G14V27_JOB_DROPPED = 3 /* in flight behind it */
};
#define AGXW_G14V27_JOBF_SLOT_REUSED 1u   /* a pool slot that had been used before */
#define AGXW_G14V27_JOBF_ROOT_CHANGED 2u  /* other page tables than the job before */
#define AGXW_G14V27_JOBF_TTBAT_WRITTEN 4u /* the context slot was written since the job before */
#define AGXW_G14V27_JOBF_FIRST 8u         /* first job since a recovery or a new job state */
#define AGXW_G14V27_JOBF_AFTER_RENDER 16u /* the job before was a render */
#define AGXW_G14V27_JOBF_OVERLAPPED 32u   /* sent while another job was unfinished */
struct agxw_g14v27_history_job
{
    uint64_t ttb0;
    uint64_t sent; /* host counter */
    uint64_t done; /* seen finished, or given up */
    uint64_t hw_start; /* written by the GPU; 0 = never */
    uint64_t hw_end;
    uint64_t detail;     /* compute: stream address; render: width << 32 | height << 16 | layers */
    uint32_t fence;
    uint32_t generation; /* among its kind */
    uint8_t kind;        /* AGXW_G14V27_HANG_* */
    uint8_t result;      /* enum agxw_g14v27_history_result */
    uint8_t pool_slot;
    uint8_t flags;       /* AGXW_G14V27_JOBF_* */
    uint16_t renders;    /* sent since the last recovery, before this job; saturating */
    uint16_t computes;
};
struct agxw_g14v27_job_history
{
    uint32_t magic;
    uint32_t record_bytes;
    uint32_t total;      /* jobs recorded */
    uint32_t sessions;   /* job states seen */
    uint32_t recoveries; /* begun */
    uint32_t ticks_per_us;
    uint32_t renders;    /* since the last recovery */
    uint32_t computes;
    uint32_t prev_kind;  /* 0: none since the last recovery */
    uint32_t prev_writes;
    uint64_t prev_ttb0;
    /* Finished jobs. [0 render, 1 compute] [0 passed, 1 failed] ... */
    uint32_t by_previous[2][2][3][2]; /* before: 0 none, 1 render, 2 compute; root changed */
    uint32_t by_render_since[2][2][2]; /* a render since the last recovery */
    uint32_t by_slot_reused[2][2][2];
    uint32_t dropped[2];
    struct agxw_g14v27_history_job first[AGXW_G14V27_HISTORY_FIRST];
    struct agxw_g14v27_history_job last[AGXW_G14V27_HISTORY_LAST];
};
/* Jobs that failed, and compute jobs finished without their stamp, in places of their own: the
 * first of each kind and the newest. Index 0 tiler, 1 fragment, 2 compute, as in the evidence. */
#define AGXW_G14V27_FAILURES_KEPT 16u
struct agxw_g14v27_job_failure
{
    struct agxw_g14v27_history_job job;
    uint32_t number;   /* job number of the record above */
    uint32_t recovery; /* which one, 0: none (finished without its stamp) */
    uint32_t cursors[3][3]; /* retired, fetched, written */
    uint32_t stamps[3];
    uint32_t fw_stamps[3]; /* the firmware's own */
    uint32_t expected[3];  /* this job's; 0: not its queue */
    uint32_t phase;
    uint32_t reserved;
    uint64_t stamp_seen; /* unstamped only: when the stamp was seen after all, 0 = never */
};
struct agxw_g14v27_job_failures
{
    uint32_t record_bytes;
    uint32_t failed;    /* and dropped with a failed one */
    uint32_t unstamped;
    uint32_t ticks_per_us;
    struct agxw_g14v27_job_failure failed_first[AGXW_G14V27_FAILURES_KEPT];
    struct agxw_g14v27_job_failure failed_last[AGXW_G14V27_FAILURES_KEPT];
    struct agxw_g14v27_job_failure unstamped_first[AGXW_G14V27_FAILURES_KEPT];
    struct agxw_g14v27_job_failure unstamped_last[AGXW_G14V27_FAILURES_KEPT];
};
/* Cheap; to be called before each submit. NULL: nothing is recorded. */
void agxw_g14_v27_2_job_set_history(struct agxw_g17_job *job,
                                    struct agxw_g14v27_job_history *history,
                                    struct agxw_g14v27_job_failures *failures);

/* The programs a compute stream starts. Both walks stay inside the bytes given and end at the
 * first word they do not know. Formats: Mesa cmdbuf.xml, CDM Launch Word 0/1 and USC words.
 * agxw_g14_v27_2_cdm_pipelines: the pipeline offsets (from the program base) of the first `cap`
 * launches; returns how many launches it saw.
 * agxw_g14_v27_2_usc_code: the offsets of the main program and the preshader a pipeline names,
 * 0 if not found; returns 1 if the list was read to its end. */
uint32_t agxw_g14_v27_2_cdm_pipelines(const uint8_t *stream, uint32_t bytes, uint32_t *offsets,
                                      uint32_t cap);
uint32_t agxw_g14_v27_2_usc_code(const uint8_t *pipeline, uint32_t bytes, uint32_t code[2]);
/* The words of a pipeline that name memory (uniform, uniform high, texture, sampler), first `cap`
 * into words; returns how many it saw. agxw_g14_v27_2_usc_address: the address in such a word. */
uint32_t agxw_g14_v27_2_usc_inputs(const uint8_t *pipeline, uint32_t bytes, uint64_t *words,
                                   uint32_t cap);
uint64_t agxw_g14_v27_2_usc_address(uint64_t word);
/* The program base in use for this job's streams. */
uint64_t agxw_g14_v27_2_job_usc_base(const struct agxw_g17_job *job);

uint32_t agxw_g14_v27_2_job_copy_fault_work_regs(const struct agxw_g17_job *job, uint8_t *dst,
                                                 size_t dst_cap, uint32_t *out_cdm_len);

#if defined(__cplusplus)
}
#endif
#endif /* AGXW_G14_V27_2_JOB_H */
