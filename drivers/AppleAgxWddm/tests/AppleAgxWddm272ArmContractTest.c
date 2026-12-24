/* SPDX-License-Identifier: MIT */
/* Host contract test (H1, H2): verifies that AppleAgxWddm272.inx ships unarmed
 * (refused by agxw_unified_admit) and that the exact hex constants parsed from
 * arm-j316c-272.ps1 are admitted by agxw_unified_admit() with zero blockers
 * and accepted by tritonFdGateDecide() for dwm.exe and general apps. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../core/agxw_unified_admission.h"
#include "../core/agxw_unified_noprod.h"
#include "../../../umd/compat/tritonFdGate.h"

static int parse_ps1_hex(const char *path, const char *var_name, uint32_t *out)
{
    FILE *f = fopen(path, "r");
    char line[512];
    int found = 0;

    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        char *p = strstr(line, var_name);
        if (!p)
            continue;
        char *eq = strchr(p, '=');
        if (!eq)
            continue;
        unsigned long v = strtoul(eq + 1, NULL, 0);
        *out = (uint32_t)v;
        found = 1;
        break;
    }
    fclose(f);
    return found;
}

static int file_contains(const char *path, const char *needle)
{
    FILE *f = fopen(path, "r");
    char line[512];
    int found = 0;

    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == ';')
            continue;
        if (strstr(line, needle)) {
            found = 1;
            break;
        }
    }
    fclose(f);
    return found;
}

int main(int argc, char **argv)
{
#ifndef AGXW272_INX_PATH
#define AGXW272_INX_PATH "drivers/AppleAgxWddm/AppleAgxWddm272.inx"
#endif
#ifndef AGXW272_PS1_PATH
#define AGXW272_PS1_PATH "drivers/AppleAgxWddm/arm-j316c-272.ps1"
#endif
    const char *inx_path = argc > 1 ? argv[1] : AGXW272_INX_PATH;
    const char *ps1_path = argc > 2 ? argv[2] : AGXW272_PS1_PATH;
    uint32_t unified_arm = 0, dcp_arm = 0, lift = 0;
    struct agxw_unified_arms arms;
    struct agxw_unified_admission adm;

    /* 1. INF must ship unarmed (H2) and must match only ACPI\AURA6001 (F1). */
    if (file_contains(inx_path, "AgxwUnifiedArm") ||
        file_contains(inx_path, "DcpSessionArm") ||
        file_contains(inx_path, "AgxwUnifiedPersist") ||
        file_contains(inx_path, "DcpSessionPersist")) {
        fprintf(stderr, "FAIL: %s must not write arm/persist values in AddReg\n", inx_path);
        return 1;
    }
    if (file_contains(inx_path, "NTAS0024") ||
        file_contains(inx_path, "Khronos\\Vulkan\\Drivers")) {
        fprintf(stderr, "FAIL: %s must not match NTAS0024 or write machine-wide Vulkan key\n", inx_path);
        return 1;
    }
    if (!file_contains(inx_path, "ACPI\\AURA6001") ||
        !file_contains(inx_path, "AddService = AppleAgxWddm272")) {
        fprintf(stderr, "FAIL: %s must match ACPI\\AURA6001 with service AppleAgxWddm272\n", inx_path);
        return 1;
    }

    /* 2. Unarmed INF values must be refused by agxw_unified_admit(). */
    memset(&arms, 0, sizeof(arms));
    if (agxw_unified_admit(&arms, &adm) != AGXW_UNIFIED_MODE_NONE ||
        adm.refusal != AGXW_UNIFIED_REFUSE_NOT_ARMED) {
        fprintf(stderr, "FAIL: unarmed INF was not refused with NOT_ARMED (mode=%u refusal=%u)\n",
                adm.mode, adm.refusal);
        return 1;
    }

    /* 3. Parse exact constants from arm-j316c-272.ps1 and run through agxw_unified_admit(). */
    if (!parse_ps1_hex(ps1_path, "$AGXW_UNIFIED_ARM", &unified_arm) ||
        !parse_ps1_hex(ps1_path, "$DCP_SESSION_ARM_GATE8", &dcp_arm) ||
        !parse_ps1_hex(ps1_path, "$AGXW_FIRST_DRAW_LIFT", &lift)) {
        fprintf(stderr, "FAIL: could not parse arm constants from %s\n", ps1_path);
        return 1;
    }

    /* Unified arm alone (without DcpSessionArm) must be refused (regression guard for H1). */
    arms.unified_arm = unified_arm;
    arms.dcp_session_arm = 0;
    if (agxw_unified_admit(&arms, &adm) != AGXW_UNIFIED_MODE_NONE ||
        adm.refusal != AGXW_UNIFIED_REFUSE_DCP_ARM) {
        fprintf(stderr, "FAIL: missing DcpSessionArm was not refused with DCP_ARM\n");
        return 1;
    }

    /* Both arms from arm-j316c-272.ps1 must be admitted with 0 blockers. */
    arms.unified_arm = unified_arm;
    arms.dcp_session_arm = dcp_arm;
    if (agxw_unified_admit(&arms, &adm) != AGXW_UNIFIED_MODE_FULL_NO_PRODUCER ||
        adm.blocked_after != 0u || adm.refusal != 0u) {
        fprintf(stderr, "FAIL: arm-j316c-272.ps1 arms rejected (mode=%u blocked=0x%x refusal=%u)\n",
                adm.mode, adm.blocked_after, adm.refusal);
        return 1;
    }

    /* 4. Triton gate check: DisplayOnly (no lift) refuses dwm.exe; GpuOneBoot (lift) admits dwm.exe and apps. */
    const uint16_t dwm_name[] = { 'd','w','m','.','e','x','e' };
    const uint16_t app_name[] = { 'v','k','c','u','b','e','.','e','x','e' };
    struct triton_fd_gate_in gin;
    memset(&gin, 0, sizeof(gin));
    gin.key_open = 1;
    gin.image = dwm_name;
    gin.image_len = 7;
    if (tritonFdGateDecide(&gin) != TRITON_FD_REFUSE) {
        fprintf(stderr, "FAIL: DisplayOnly must refuse dwm.exe in Triton\n");
        return 1;
    }
    gin.umd.present = 1;
    gin.umd.value = lift;
    gin.all.present = 1;
    gin.all.value = lift;
    if (tritonFdGateDecide(&gin) != TRITON_FD_ADMIT_DWM) {
        fprintf(stderr, "FAIL: GpuOneBoot must admit dwm.exe in Triton\n");
        return 1;
    }
    gin.image = app_name;
    gin.image_len = 10;
    if (tritonFdGateDecide(&gin) != TRITON_FD_ADMIT_ALL) {
        fprintf(stderr, "FAIL: GpuOneBoot must admit non-dwm apps in Triton\n");
        return 1;
    }

    printf("AppleAgxWddm272ArmContractTest: PASS (unified_arm=0x%08x dcp_arm=0x%08x lift=0x%08x)\n",
           unified_arm, dcp_arm, lift);
    return 0;
}
