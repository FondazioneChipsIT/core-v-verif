/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//                                                                                                                         //
//  This test program was written by following the official OpenHW's docs provided for "CORE-V Verification Strategy"      //
//  as of 03/12/2026                                                                                                       //
//                                                                                                                         //
//  Author: Riccardo Giani (UniBo)                                                                                         //
//  Description: this testcase verifies the RISC-V Zawrs extension instructions (wrs.nto, wrs.sto) on CV32E40PX,           //
//               divided into two sections:                                                                                //
//                 - Block 1: standalone tests that do NOT require the conflict_agent                                      //
//                 - Block 2: contention/invalidation tests that DO require the conflict_agent                             //
//                                                                                                                         //
/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----- VERY IMPORTANT -----
// This test MUST be ran using the top wrapper cv32e40px_top_zalrsc_conflict.sv,
// where 1 core cv32e40px, 1 obi_atop_resolver and 1 conflict_agent are instanciated
// (see the QUICK USAGE TIP at the beginning of the top wrapper).
// Compile with Zawrs enabled in -march (e.g., -march=rv32ima_zicsr_zifencei_zawrs).
// --------------------------

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

// Memory-mapped control/status registers of the conflict_agent (here also called tb_contender)
#define TB_CONTENDER_BASE_ADDR   0x16000000U
#define TB_CONTENDER_ADDR_REG    (*(volatile uint32_t *)(TB_CONTENDER_BASE_ADDR + 0x0U))
#define TB_CONTENDER_WDATA_REG   (*(volatile uint32_t *)(TB_CONTENDER_BASE_ADDR + 0x4U))
#define TB_CONTENDER_RDATA_REG   (*(volatile uint32_t *)(TB_CONTENDER_BASE_ADDR + 0x4U))
#define TB_CONTENDER_CTRL_REG    (*(volatile uint32_t *)(TB_CONTENDER_BASE_ADDR + 0x8U))

// Operating modes and status bitfields for TB_CONTENDER_CTRL_REG
#define TB_MODE_OFF              0x0U
#define TB_MODE_REACTIVE         0x1U
#define TB_MODE_PREEMPT_LR       0x2U
#define TB_MODE_EXEC_SC          0x3U
#define TB_CTRL_ARM_BIT          (1U << 8)
#define TB_STAT_SC_FAIL_BIT      (1U << 2)
#define TB_STAT_BUSY_BIT         (1U << 3)
#define TB_STAT_CNT_SHIFT        16U
#define TB_STAT_CNT_MASK         0xFFU

// Global variables on which the Word (.w) load-reserved / store-conditional operations will be executed
volatile int32_t mem_w_a __attribute__((aligned(4)));
volatile int32_t mem_w_b __attribute__((aligned(4)));

// Helper function to wait until the testbench contender finishes its active OBI sequence
static inline void wait_contender_idle(void)
{
    while ((TB_CONTENDER_CTRL_REG & TB_STAT_BUSY_BIT) != 0U) {
        __asm__ volatile ("nop");
    }
}

int main(int argc, char *argv[])
{
    int32_t loaded_val;
    int32_t sc_status;
    int test_failed = 0;

    uint32_t ctrl_stat;
    uint32_t contender_sc_status;
    uint32_t contender_cnt_before;
    uint32_t contender_cnt_after;
    int32_t  contender_lr_rdata;

    // Ensure conflict_agent is completely disabled throughout Block 1
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    /////////////////////////////////////////////
    //                                         //
    //  ZAWRS STANDALONE TESTS (NO CONTENDER)  //
    //                                         //
    /////////////////////////////////////////////

    printf("\n===== ZAWRS STANDALONE TESTS =====\n");

    // --- 1) TEST WRS.NTO WITHOUT ACTIVE RESERVATION (IMMEDIATE NOP COMPLETION) ---
    //
    // Syntax: wrs.nto
    //
    // Description:
    // No reservation is currently active in obi_atop_resolver (rsv_valid_i == 0).
    // According to the RISC-V Zawrs specification, wrs.nto must NOT enter SLEEP (which would
    // otherwise cause an infinite stall since no timeout exists for wrs.nto) and must complete
    // immediately as a NOP without altering memory state.
    mem_w_a = 10;
    int32_t marker_a = 0;

    __asm__ volatile (
        "wrs.nto\n\t"
        "li %0, 1"
        : "=&r" (marker_a)
        :
        : "memory"
    );

    // --- Self-Checking ---
    if (marker_a == 1 && mem_w_a == 10) {
        printf("\nWRS_NTO_NO_RESERVATION: PASSED\n");
    } else {
        printf("\nWRS_NTO_NO_RESERVATION: FAILED\n");
        printf("Expected: marker_a=1, memory_data=10\n");
        printf("Actual:   marker_a=%ld, memory_data=%ld\n",
               (long)marker_a, (long)mem_w_a);
        test_failed = 1;
    }

    // --- 2) TEST WRS.STO WITHOUT ACTIVE RESERVATION (IMMEDIATE NOP COMPLETION) ---
    //
    // Syntax: wrs.sto
    //
    // Description:
    // With no active reservation in obi_atop_resolver (rsv_valid_i == 0), wrs.sto must bypass
    // the SLEEP state and retire immediately as a NOP.
    mem_w_a = 20;
    int32_t marker_b = 0;

    __asm__ volatile (
        "wrs.sto\n\t"
        "li %0, 1"
        : "=&r" (marker_b)
        :
        : "memory"
    );

    // --- Self-Checking ---
    if (marker_b == 1 && mem_w_a == 20) {
        printf("\nWRS_STO_NO_RESERVATION: PASSED\n");
    } else {
        printf("\nWRS_STO_NO_RESERVATION: FAILED\n");
        printf("Expected: marker_b=1, memory_data=20\n");
        printf("Actual:   marker_b=%ld, memory_data=%ld\n",
               (long)marker_b, (long)mem_w_a);
        test_failed = 1;
    }

    // --- 3) TEST WRS.STO WITH ACTIVE RESERVATION (SHORT TIMEOUT WAKEUP & RESERVATION PRESERVED) ---
    //
    // Syntax: lr.w rd, (rs1)
    //         wrs.sto
    //         sc.w rd, rs2, (rs1)
    //
    // Description:
    // The core acquires a reservation on 'mem_w_a' via lr.w (rsv_valid_i == 1) and immediately
    // executes wrs.sto. The controller flushes the pipeline, enters SLEEP (core_sleep_o == 1),
    // and counts ungated clock cycles until WRS_STO_TIMEOUT expires. Upon wakeup, the reservation
    // in obi_atop_resolver must still be intact, allowing the subsequent sc.w to succeed
    // (sc_status == 0) and update 'mem_w_a'.
    mem_w_a = 30;
    int32_t store_val_w = 45;
    sc_status = -1;

    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
        "wrs.sto\n\t"
        "sc.w %1, %2, (%3)"
        : "=&r" (loaded_val), "=&r" (sc_status)       // %0: rd (lr.w), %1: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_a)           // %2: rs2, %3: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (loaded_val == 30 && sc_status == 0 && mem_w_a == 45) {
        printf("\nWRS_STO_TIMEOUT_WAKEUP: PASSED\n");
    } else {
        printf("\nWRS_STO_TIMEOUT_WAKEUP: FAILED\n");
        printf("Expected: loaded_val=30, sc_status=0, memory_data=45\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a);
        test_failed = 1;
    }

    // --- 4) TEST WRS.NTO AFTER SC.W CONSUMES RESERVATION ---
    //
    // Syntax: lr.w rd, (rs1)
    //         sc.w rd, rs2, (rs1)
    //         wrs.nto
    //
    // Description:
    // Completing sc.w clears reservation_q.valid in obi_atop_resolver. Executing wrs.nto
    // immediately after sc.w must observe rsv_valid_i == 0 once the pipeline flushes and
    // proceed directly to DECODE without stalling in SLEEP.
    mem_w_a          = 50;
    store_val_w      = 65;
    sc_status        = -1;
    int32_t marker_c = 0;

    __asm__ volatile (
        "lr.w %0, (%4)\n\t"
        "sc.w %1, %3, (%4)\n\t"
        "wrs.nto\n\t"
        "li %2, 1"
        : "=&r" (loaded_val), "=&r" (sc_status), "=&r" (marker_c)
        : "r" (store_val_w), "r" (&mem_w_a)
        : "memory"
    );

    // --- Self-Checking ---
    if (loaded_val == 50 && sc_status == 0 && mem_w_a == 65 && marker_c == 1) {
        printf("\nWRS_NTO_AFTER_SC_RELEASE: PASSED\n");
    } else {
        printf("\nWRS_NTO_AFTER_SC_RELEASE: FAILED\n");
        printf("Expected: loaded_val=50, sc_status=0, memory_data=65, marker_c=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, marker_c=%ld\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a, (long)marker_c);
        test_failed = 1;
    }

    // --- 5) TEST UNPRIVILEGED U-MODE EXECUTION OF WRS.NTO AND WRS.STO ---
    //
    // Syntax: [Drop to U-mode via mret]
    //         wrs.nto
    //         lr.w rd, (rs1) -> wrs.sto -> sc.w rd, rs2, (rs1)
    //         ecall [Trap into 256-byte aligned local M-mode handler]
    //
    // Description:
    // Unlike WFI (which traps when mstatus.TW=1), Zawrs instructions are unprivileged and
    // must execute legally in U-mode without triggering an Illegal Instruction exception
    // (mcause = 2). The test drops to U-mode via mret, executes wrs.nto and lr.w + wrs.sto + sc.w,
    // and returns to M-mode via ecall into a local .balign 256 trap handler.
    mem_w_a     = 70;
    store_val_w = 85;
    sc_status   = -1;
    loaded_val  = 0;

    uint32_t old_mtvec;
    uint32_t handler_addr;
    uint32_t mstatus_post;
    uint32_t actual_cause = 0xFFFFFFFFU; // sentinel value

    __asm__ volatile (
        "la   %[h_addr], 2f\n\t"                   // 1. compute address of local trap handler
        "andi %[h_addr], %[h_addr], -4\n\t"        // 2. force MODE = 00 (direct mode)
        "csrr %[old_vec], mtvec\n\t"               // 3. save old BSP mtvec
        "csrw mtvec, %[h_addr]\n\t"                // 4. set new mtvec (256-byte aligned, no truncation)

        "la   t0, 1f\n\t"                          // 5. set U-mode entry point in mepc
        "csrw mepc, t0\n\t"
        "li   t0, 0x1800\n\t"
        "csrc mstatus, t0\n\t"                     // 6. clear mstatus.MPP -> 2'b00 (U-mode, if PULP_SECURE=1)
        "csrr %[mstat], mstatus\n\t"               // 7. read back mstatus to check if U-mode is implemented
        "mret\n\t"                                 // 8. drop to U-mode and jump to 1:

        "1:\n\t"                                   // <-- UNPRIVILEGED U-MODE CODE
        "wrs.nto\n\t"                              //    wrs.nto without reservation (must not trap or stall)
        "lr.w %[val_out], (%[addr])\n\t"           //    acquire reservation
        "wrs.sto\n\t"                              //    wrs.sto sleep + short-timeout wakeup
        "sc.w %[sc_out], %[val_in], (%[addr])\n\t" //    complete sc.w in U-mode
        "ecall\n\t"                                // 9. trap back into M-mode handler
        "j    3f\n\t"                              //    skip handler if trap not taken

        ".balign 256\n\t"                          // <-- required hardware alignment for CV32E40PX mtvec[7:2]=0
        "2:\n\t"                                   // <-- LOCAL TRAP HANDLER (back in M-mode)
        "csrr %[cause], mcause\n\t"                // 10. read exception cause (8 = U-mode ecall, 11 = M-mode ecall)
        "li   t0, 0x1800\n\t"
        "csrs mstatus, t0\n\t"                     // 11. restore mstatus.MPP = 2'b11 (M-mode)

        "3:\n\t"                                   // <-- RESTORE & END
        "csrw mtvec, %[old_vec]"                   // 12. restore original BSP mtvec
        : [val_out] "=&r" (loaded_val),
          [sc_out]  "=&r" (sc_status),
          [old_vec] "=&r" (old_mtvec),
          [h_addr]  "=&r" (handler_addr),
          [mstat]   "=&r" (mstatus_post),
          [cause]   "+r"  (actual_cause)
        : [val_in]  "r"   (store_val_w),
          [addr]    "r"   (&mem_w_a)
        : "t0", "memory"
    );

    // Expected mcause is 8 if U-mode is supported (MPP cleared to 0), or 11 if M-mode only (PULP_SECURE=0)
    uint32_t expected_cause = (((mstatus_post >> 11) & 0x3U) == 0U) ? 8U : 11U;

    // --- Self-Checking ---
    if (actual_cause == expected_cause && loaded_val == 70 && sc_status == 0 && mem_w_a == 85) {
        printf("\nWRS_UMODE_UNPRIVILEGED: PASSED\n");
    } else {
        printf("\nWRS_UMODE_UNPRIVILEGED: FAILED\n");
        printf("Expected: mcause=%lu, loaded_val=70, sc_status=0, memory_data=85\n",
               (unsigned long)expected_cause);
        printf("Actual:   mcause=%lu, loaded_val=%ld, sc_status=%ld, memory_data=%ld\n",
               (unsigned long)actual_cause, (long)loaded_val,
               (long)sc_status, (long)mem_w_a);
        test_failed = 1;
    }

    /////////////////////////////////////////////
    //                                         //
    //  ZAWRS CONFLICT TESTS (WITH CONTENDER)  //
    //                                         //
    /////////////////////////////////////////////

    printf("\n===== ZAWRS CONFLICT TESTS =====\n");

    // --- 6) TEST WRS.NTO WAKEUP ON REACTIVE RESERVATION INVALIDATION ---
    //
    // Syntax: lr.w rd, (rs1)
    //         wrs.nto
    //         sc.w rd, rs2, (rs1)
    //
    // Description:
    // The contender is configured in REACTIVE mode (mode = 1). When the core executes lr.w on
    // 'mem_w_a', it acquires the reservation and immediately enters SLEEP on wrs.nto. The
    // contender snoops the core's lr.w and issues an LR -> SC pair on 'mem_w_a': the contender's
    // SC clears reservation_q.valid in obi_atop_resolver, dropping rsv_valid_i to 0. This wakes
    // the core from wrs.nto sleep, and the core's subsequent sc.w fails (sc_status != 0).
    mem_w_a               = 10;
    store_val_w           = 25;
    int32_t contender_val = 99;
    sc_status             = 0;

    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    contender_cnt_before   = (TB_CONTENDER_CTRL_REG >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG  = TB_MODE_REACTIVE;

    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
        "wrs.nto\n\t"
        "sc.w %1, %2, (%3)"
        : "=&r" (loaded_val), "=&r" (sc_status)       // %0: rd (lr.w), %1: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_a)           // %2: rs2, %3: rs1 (address)
        : "memory"
    );

    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    contender_cnt_after = (ctrl_stat >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // --- Self-Checking ---
    if (loaded_val == 10 && sc_status != 0 && mem_w_a == 10 &&
        contender_sc_status == 1U && (contender_cnt_after == (contender_cnt_before + 1U))) {
        printf("\nWRS_NTO_REACTIVE_INVALIDATION: PASSED\n");
    } else {
        printf("\nWRS_NTO_REACTIVE_INVALIDATION: FAILED\n");
        printf("Expected: loaded_val=10, sc_status!=0, memory_data=10, contender_sc=1, cnt_delta=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, contender_sc=%lu, cnt_delta=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a,
               (unsigned long)contender_sc_status,
               (unsigned long)(contender_cnt_after - contender_cnt_before));
        test_failed = 1;
    }

    // --- 7) TEST WRS.STO EARLY WAKEUP ON REACTIVE RESERVATION INVALIDATION ---
    //
    // Syntax: lr.w rd, (rs1)
    //         wrs.sto
    //         sc.w rd, rs2, (rs1)
    //
    // Description:
    // Similar to Test 6, but using wrs.sto under REACTIVE snooping mode. The contender's
    // reactive SC invalidates the core's reservation before the short-timeout counter expires,
    // waking the core early via !rsv_valid_i and causing the following sc.w to fail.
    mem_w_a       = 15;
    store_val_w   = 35;
    contender_val = 88;
    sc_status     = 0;

    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    contender_cnt_before   = (TB_CONTENDER_CTRL_REG >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG  = TB_MODE_REACTIVE;

    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
        "wrs.sto\n\t"
        "sc.w %1, %2, (%3)"
        : "=&r" (loaded_val), "=&r" (sc_status)       // %0: rd (lr.w), %1: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_a)           // %2: rs2, %3: rs1 (address)
        : "memory"
    );

    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    contender_cnt_after = (ctrl_stat >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // --- Self-Checking ---
    if (loaded_val == 15 && sc_status != 0 && mem_w_a == 15 &&
        contender_sc_status == 1U && (contender_cnt_after == (contender_cnt_before + 1U))) {
        printf("\nWRS_STO_REACTIVE_INVALIDATION: PASSED\n");
    } else {
        printf("\nWRS_STO_REACTIVE_INVALIDATION: FAILED\n");
        printf("Expected: loaded_val=15, sc_status!=0, memory_data=15, contender_sc=1, cnt_delta=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, contender_sc=%lu, cnt_delta=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a,
               (unsigned long)contender_sc_status,
               (unsigned long)(contender_cnt_after - contender_cnt_before));
        test_failed = 1;
    }

    // --- 8) TEST WRS.NTO WHEN RESERVATION IS HELD BY CONTENDER (COREAID FILTERING) ---
    //
    // Syntax: [Contender: LR.W on (rs1)]
    //         lr.w rd, (rs1)
    //         wrs.nto
    //         sc.w rd, rs2, (rs1)
    //         [Contender: SC.W on (rs1)]
    //
    // Description:
    // First, the contender pre-acquires the reservation on 'mem_w_b' (PREEMPT_LR, aid = 1).
    // Next, the core executes lr.w on 'mem_w_b': obi_atop_resolver keeps reservation_q owned by
    // aid = 1, so rsv_valid_o (which checks reservation_q.requester == CoreAid) remains 0.
    // Consequently, the core's wrs.nto must NOT enter an infinite SLEEP and must proceed directly
    // to sc.w (which fails and invalidates the line), followed by contender's EXEC_SC (also fails).
    mem_w_b       = 50;
    store_val_w   = 80;
    contender_val = 123;
    sc_status     = 0;

    // Step 8a: Pre-acquire reservation on '&mem_w_b' from the contender agent (aid = 1)
    TB_CONTENDER_ADDR_REG  = (uint32_t)(uintptr_t)&mem_w_b;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    TB_CONTENDER_CTRL_REG  = TB_CTRL_ARM_BIT | TB_MODE_PREEMPT_LR;
    wait_contender_idle();
    contender_lr_rdata = (int32_t)TB_CONTENDER_RDATA_REG;

    // Step 8b: Core executes lr.w + wrs.nto + sc.w while contender holds reservation_q
    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
        "wrs.nto\n\t"
        "sc.w %1, %2, (%3)"
        : "=&r" (loaded_val), "=&r" (sc_status)       // %0: rd (lr.w), %1: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_b)           // %2: rs2, %3: rs1 (address)
        : "memory"
    );

    // Step 8c: Contender attempts to close its reservation with SC.W
    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_EXEC_SC;
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // --- Self-Checking ---
    if (loaded_val == 50 && sc_status != 0 && mem_w_b == 50 &&
        contender_lr_rdata == 50 && contender_sc_status == 1U) {
        printf("\nWRS_NTO_PREEMPTIVE_OTHER_AID: PASSED\n");
    } else {
        printf("\nWRS_NTO_PREEMPTIVE_OTHER_AID: FAILED\n");
        printf("Expected: loaded_val=50, sc_status!=0, memory_data=50, contender_lr=50, contender_sc=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, contender_lr=%ld, contender_sc=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_b,
               (long)contender_lr_rdata, (unsigned long)contender_sc_status);
        test_failed = 1;
    }

    // --- 9) TEST CONTENTION ON DIFFERENT MEMORY ADDRESSES WITH WRS.STO ---
    //
    // Syntax: lr.w rd, (rs1_a)
    //         [Contender: LR.W + SC.W on (rs1_b)]
    //         wrs.sto
    //         sc.w rd, rs2, (rs1_a)
    //
    // Description:
    // The core acquires the reservation on 'mem_w_a', while the contender performs PREEMPT_LR
    // and EXEC_SC on a different word address ('mem_w_b'). Because 'mem_w_b' does not match
    // reservation_q.addr[31:2], rsv_valid_o stays 1: wrs.sto enters SLEEP, wakes up cleanly
    // on its short timeout, and the core's sc.w on 'mem_w_a' succeeds.
    mem_w_a       = 100;
    mem_w_b       = 200;
    store_val_w   = 150;
    contender_val = 250;
    sc_status     = 1;

    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_ADDR_REG  = (uint32_t)(uintptr_t)&mem_w_b;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;

    // Step 9a: Core acquires reservation on '&mem_w_a'
    __asm__ volatile (
        "lr.w %0, (%1)"
        : "=&r" (loaded_val)
        : "r" (&mem_w_a)
        : "memory"
    );

    // Step 9b: Contender attempts LR + SC on '&mem_w_b'
    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_PREEMPT_LR;
    wait_contender_idle();
    contender_lr_rdata = (int32_t)TB_CONTENDER_RDATA_REG;

    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_EXEC_SC;
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // Step 9c: Core executes wrs.sto (wakes via timeout) and completes sc.w on '&mem_w_a'
    __asm__ volatile (
        "wrs.sto\n\t"
        "sc.w %0, %1, (%2)"
        : "=&r" (sc_status)
        : "r" (store_val_w), "r" (&mem_w_a)
        : "memory"
    );

    // --- Self-Checking ---
    if (loaded_val == 100 && sc_status == 0 && mem_w_a == 150 && mem_w_b == 200 &&
        contender_lr_rdata == 200 && contender_sc_status == 1U) {
        printf("\nWRS_STO_DIFF_ADDR_NO_INVALIDATION: PASSED\n");
    } else {
        printf("\nWRS_STO_DIFF_ADDR_NO_INVALIDATION: FAILED\n");
        printf("Expected: loaded_val=100, sc_status=0, mem_a=150, mem_b=200, contender_lr=200, contender_sc=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, mem_a=%ld, mem_b=%ld, contender_lr=%ld, contender_sc=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a, (long)mem_w_b,
               (long)contender_lr_rdata, (unsigned long)contender_sc_status);
        test_failed = 1;
    }

    // --- 10) TEST IDIOMATIC ZAWRS SPIN-WAIT & RETRY LOOP ---
    //
    // Syntax: retry: lr.w rd, (rs1) -> wrs.nto -> sc.w rd, rs2, (rs1) -> bnez rd, retry
    //
    // Description:
    // End-to-end software synchronization idiom using Zawrs. On attempt 1, REACTIVE mode is
    // enabled so the contender invalidates the reservation while the core is waiting in wrs.nto;
    // the core wakes up, observes sc_status != 0, disables contention for the next pass, and
    // retries the LR -> WRS.STO (bounded completion without contender) -> SC sequence,
    // committing the final value cleanly.
    mem_w_a       = 400;
    store_val_w   = 500;
    contender_val = 600;
    int32_t attempts = 0;

    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    TB_CONTENDER_CTRL_REG  = TB_MODE_REACTIVE;

    do {
        attempts++;
        if (attempts == 1) {
            // Attempt 1: contended lr.w + wrs.nto (woken by contender invalidation) + sc.w (fails)
            __asm__ volatile (
                "lr.w %0, (%3)\n\t"
                "wrs.nto\n\t"
                "sc.w %1, %2, (%3)"
                : "=&r" (loaded_val), "=&r" (sc_status)
                : "r" (store_val_w), "r" (&mem_w_a)
                : "memory"
            );
            wait_contender_idle();
            TB_CONTENDER_CTRL_REG = TB_MODE_OFF;
        } else {
            // Attempt 2: uncontended lr.w + wrs.sto (woken by short timeout) + sc.w (succeeds)
            __asm__ volatile (
                "lr.w %0, (%3)\n\t"
                "wrs.sto\n\t"
                "sc.w %1, %2, (%3)"
                : "=&r" (loaded_val), "=&r" (sc_status)
                : "r" (store_val_w), "r" (&mem_w_a)
                : "memory"
            );
        }
    } while (sc_status != 0 && attempts < 4);

    // --- Self-Checking ---
    if (attempts == 2 && loaded_val == 400 && sc_status == 0 && mem_w_a == 500) {
        printf("\nWRS_SPINWAIT_RETRY_LOOP: PASSED\n");
    } else {
        printf("\nWRS_SPINWAIT_RETRY_LOOP: FAILED\n");
        printf("Expected: attempts=2, loaded_val=400, sc_status=0, memory_data=500\n");
        printf("Actual:   attempts=%ld, loaded_val=%ld, sc_status=%ld, memory_data=%ld\n",
               (long)attempts, (long)loaded_val, (long)sc_status, (long)mem_w_a);
        test_failed = 1;
    }

    ///////////////////////////
    //                       //
    //  FINAL RESULT REPORT  //
    //                       //
    ///////////////////////////

    printf("\n===== FINAL RESULT REPORT =====\n");

    if (test_failed) {
        printf("\nZAWRS_CONFLICT_TEST: FAILED\n\n");
        return EXIT_FAILURE;
    } else {
        printf("\nZAWRS_CONFLICT_TEST: PASSED\n\n");
        return EXIT_SUCCESS;
    }
}
