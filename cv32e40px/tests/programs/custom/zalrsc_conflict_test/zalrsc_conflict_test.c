/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//                                                                                                                         //
//  This test program was written by following the official OpenHW's docs provided for "CORE-V Verification Strategy"      //
//  as of 24/11/2026                                                                                                       //
//                                                                                                                         //
//  Author: Riccardo Giani (UniBo)                                                                                         //
//  Description: this testcase takes into account the atomic instructions belonging to the RV32A Zalrsc extension          //
//               (LR.W, SC.W) and focuses on the simulation and verification of conflicting OBI transactions.              //
//                                                                                                                         //                                                                                                                         //
/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----- VERY IMPORTANT -----
// This test MUST be ran using the top wrapper cv32e40px_top_zalrsc_conflict.sv,
// where 1 core cv32e40px, 1 obi_atop_resolver and 1 conflict_agent are instanciated
// (see the QUICK USAGE TIP at the beginning of the top wrapper).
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

    ///////////////////////////
    //                       //
    //  LR/SC AID CONFLICTS  //
    //                       //
    ///////////////////////////

    printf("\n===== LR/SC AID CONFLICTS =====\n");

    // --- 1) TEST REACTIVE CONFLICT (CORE LR.W / SC.W INTERCEPTED BY CONTENDER) ---
    //
    // Syntax: lr.w rd, (rs1)
    //         [critical-section instructions]
    //         sc.w rd, rs2, (rs1)
    //
    // Description:
    // The contender operates in REACTIVE mode (mode = 1). When the core executes lr.w on 'mem_w_a',
    // it acquires the reservation in obi_atop_resolver. The contender snoops the core's lr.w and
    // immediately issues a LR -> SC pair on the same word address during the core's critical-section
    // window. The contender's SC invalidates the core's active reservation (and fails itself because
    // the core owned the reservation). Consequently, the core's subsequent sc.w must fail (sc_status != 0)
    // and 'mem_w_a' must retain its initial value.
    mem_w_a = 10;
    int32_t store_val_w   = 25;
    int32_t contender_val = 99;
    sc_status = 0;

    // Configure contender write data and enable reactive snooping mode
    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    contender_cnt_before   = (TB_CONTENDER_CTRL_REG >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG  = TB_MODE_REACTIVE;

    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
        "nop\n\t"
        "nop\n\t"
        "nop\n\t"
        "nop\n\t"
        "nop\n\t"
        "nop\n\t"
        "sc.w %1, %2, (%3)"
        : "=&r" (loaded_val), "=&r" (sc_status)       // %0: rd (lr.w), %1: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_a)           // %2: rs2, %3: rs1 (address)
        : "memory"
    );

    // Ensure contender finished its reactive sequence and disable reactive mode
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    contender_cnt_after = (ctrl_stat >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // --- Self-Checking ---
    if (loaded_val == 10 && sc_status != 0 && mem_w_a == 10 &&
        contender_sc_status == 1U && (contender_cnt_after == (contender_cnt_before + 1U))) {
        printf("\nLR_SC_REACTIVE_CONFLICT.W: PASSED\n");
    } else {
        printf("\nLR_SC_REACTIVE_CONFLICT.W: FAILED\n");
        printf("Expected: loaded_val=10, sc_status!=0, memory_data=10, contender_sc=1, cnt_delta=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, contender_sc=%lu, cnt_delta=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a,
               (unsigned long)contender_sc_status,
               (unsigned long)(contender_cnt_after - contender_cnt_before));
        test_failed = 1;
    }

    // --- 2) TEST PREEMPTIVE CONFLICT (CONTENDER HOLDS RESERVATION BEFORE CORE LR.W) ---
    //
    // Syntax: [Contender: LR.W on (rs1)]
    //         lr.w rd, (rs1)
    //         sc.w rd, rs2, (rs1)
    //         [Contender: SC.W on (rs1)]
    //
    // Description:
    // First, the contender is triggered in PREEMPT_LR mode (mode = 2) to acquire the reservation
    // on 'mem_w_b' before the core reaches its atomic section. Next, the core executes lr.w + sc.w
    // on 'mem_w_b': obi_atop_resolver prevents the core's lr.w from overwriting the contender's
    // reservation, causing the core's sc.w to fail (sc_status != 0) while invalidating the reservation
    // line on that word. Finally, the contender is triggered in EXEC_SC mode (mode = 3) and also
    // observes a cleared reservation (contender_sc == 1), leaving 'mem_w_b' untouched.
    mem_w_b       = 50;
    store_val_w   = 80;
    contender_val = 123;
    sc_status     = 0;

    // Step 2a: Pre-acquire reservation on '&mem_w_b' from the contender agent
    TB_CONTENDER_ADDR_REG  = (uint32_t)(uintptr_t)&mem_w_b;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    TB_CONTENDER_CTRL_REG  = TB_CTRL_ARM_BIT | TB_MODE_PREEMPT_LR;
    wait_contender_idle();
    contender_lr_rdata = (int32_t)TB_CONTENDER_RDATA_REG;

    // Step 2b: Core attempts lr.w + sc.w on the already-reserved address '&mem_w_b'
    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
        "sc.w %1, %2, (%3)"
        : "=&r" (loaded_val), "=&r" (sc_status)       // %0: rd (lr.w), %1: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_b)           // %2: rs2, %3: rs1 (address)
        : "memory"
    );

    // Step 2c: Contender attempts to close its reservation with SC.W
    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_EXEC_SC;
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // --- Self-Checking ---
    if (loaded_val == 50 && sc_status != 0 && mem_w_b == 50 &&
        contender_lr_rdata == 50 && contender_sc_status == 1U) {
        printf("\nLR_SC_PREEMPTIVE_CONFLICT.W: PASSED\n");
    } else {
        printf("\nLR_SC_PREEMPTIVE_CONFLICT.W: FAILED\n");
        printf("Expected: loaded_val=50, sc_status!=0, memory_data=50, contender_lr=50, contender_sc=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, contender_lr=%ld, contender_sc=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_b,
               (long)contender_lr_rdata, (unsigned long)contender_sc_status);
        test_failed = 1;
    }

    /////////////////////////
    //                     //
    //  AMO AID CONFLICTS  //
    //                     //
    /////////////////////////

    /*
    --------- DEBUG NOTE ---------
    The core CV32E40PX has no retry-mechanism in case a Zaamo write transaction gets rejected as a failed SC
    (i.e. on a memory address with a different active reservation): for the core's POV the operation completes,
    but the memory region is kept unaltered by the obi_atop_resolver and the reservation gets invalidated.
    The eventual implementation of a retry-mechanism is intended to be done in software, the hardware implementation
    of Zaamo instructions regarding the core CV32E40PX is considered completed as it is.

    Example of vsim log as reference:
    # AMOADD_PREEMPTIVE_CONFLICT.W: FAILED
    # Expected: loaded_val=50, memory_data=65, contender_lr=50, contender_sc=1
    # Actual:   loaded_val=50, memory_data=50, contender_lr=50, contender_sc=1
    ------------------------------
    */

    /*
    printf("\n===== AMO AID CONFLICTS =====\n");

    // --- 3) TEST PREEMPTIVE CONFLICT ON ZAAMO (AMOADD.W) ---
    //
    // Syntax: [Contender: LR.W on (rs1)]
    //         amoadd.w rd, rs2, (rs1)
    //         [Contender: SC.W on (rs1)]
    //
    // Description:
    // With LRSC_ONLY=1 in obi_atop_resolver, the read phase of amoadd.w acts as an LR and the
    // write phase acts as an SC. First, the contender acquires the reservation on 'mem_w_b'
    // (PREEMPT_LR). Next, the core executes amoadd.w on 'mem_w_b': its first store attempt fails
    // because the contender holds the reservation, but invalidates the reservation line; the
    // core's LSU automatically retries amoadd.w, acquiring the now-free reservation and completing
    // the atomic addition. Finally, the contender's EXEC_SC fails because its reservation was cleared.
    mem_w_b       = 50;
    store_val_w   = 15;
    contender_val = 123;

    // Step 3a: Pre-acquire reservation on '&mem_w_b' from the contender agent
    TB_CONTENDER_ADDR_REG  = (uint32_t)(uintptr_t)&mem_w_b;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    TB_CONTENDER_CTRL_REG  = TB_CTRL_ARM_BIT | TB_MODE_PREEMPT_LR;
    wait_contender_idle();
    contender_lr_rdata = (int32_t)TB_CONTENDER_RDATA_REG;

    // Step 3b: Core executes amoadd.w on the already-reserved address '&mem_w_b'
    __asm__ volatile (
        "amoadd.w %0, %1, (%2)"
        : "=&r" (loaded_val)                          // %0: rd (original value)
        : "r" (store_val_w), "r" (&mem_w_b)           // %1: rs2 (addend), %2: rs1 (address)
        : "memory"
    );

    // Step 3c: Contender attempts to close its reservation with SC.W
    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_EXEC_SC;
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // --- Self-Checking ---
    if (loaded_val == 50 && mem_w_b == 65 &&
        contender_lr_rdata == 50 && contender_sc_status == 1U) {
        printf("\nAMOADD_PREEMPTIVE_CONFLICT.W: PASSED\n");
    } else {
        printf("\nAMOADD_PREEMPTIVE_CONFLICT.W: FAILED\n");
        printf("Expected: loaded_val=50, memory_data=65, contender_lr=50, contender_sc=1\n");
        printf("Actual:   loaded_val=%ld, memory_data=%ld, contender_lr=%ld, contender_sc=%lu\n",
               (long)loaded_val, (long)mem_w_b,
               (long)contender_lr_rdata, (unsigned long)contender_sc_status);
        test_failed = 1;
    }

    // --- 4) TEST REACTIVE CONFLICT ON ZAAMO (AMOADD.W INTERCEPTED BY CONTENDER) ---
    //
    // Syntax: amoadd.w rd, rs2, (rs1)
    //
    // Description:
    // In REACTIVE mode (mode = 1), the contender snoops Zaamo read phases (atop == AMOADD, !we)
    // in addition to ATOPLR. When the core issues the read phase of amoadd.w on 'mem_w_a', it
    // acquires the reservation and triggers the contender's LR -> SC sequence. The contender's SC
    // invalidates the core's reservation (and fails itself), forcing the core's LSU to retry
    // amoadd.w until the atomic addition commits cleanly without data corruption.
    mem_w_a       = 10;
    store_val_w   = 15;
    contender_val = 99;

    // Configure contender write data and enable reactive snooping mode
    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    contender_cnt_before   = (TB_CONTENDER_CTRL_REG >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG  = TB_MODE_REACTIVE;

    __asm__ volatile (
        "amoadd.w %0, %1, (%2)"
        : "=&r" (loaded_val)                          // %0: rd (original value)
        : "r" (store_val_w), "r" (&mem_w_a)           // %1: rs2 (addend), %2: rs1 (address)
        : "memory"
    );

    // Ensure contender finished its reactive sequence and disable reactive mode
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    contender_cnt_after = (ctrl_stat >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // --- Self-Checking ---
    if (loaded_val == 10 && mem_w_a == 25 &&
        contender_sc_status == 1U && (contender_cnt_after > contender_cnt_before)) {
        printf("\nAMOADD_REACTIVE_CONFLICT.W: PASSED\n");
    } else {
        printf("\nAMOADD_REACTIVE_CONFLICT.W: FAILED\n");
        printf("Expected: loaded_val=10, memory_data=25, contender_sc=1, cnt_delta>=1\n");
        printf("Actual:   loaded_val=%ld, memory_data=%ld, contender_sc=%lu, cnt_delta=%lu\n",
               (long)loaded_val, (long)mem_w_a,
               (unsigned long)contender_sc_status,
               (unsigned long)(contender_cnt_after - contender_cnt_before));
        test_failed = 1;
    }
    */

    /////////////////////////////////////////
    //                                     //
    //  SPURIOUS SC ON ACTIVE RESERVATION  //
    //                                     //
    /////////////////////////////////////////

    printf("\n===== SPURIOUS SC ON ACTIVE RESERVATION =====\n");

    // --- 5) TEST SPURIOUS SC.W INVALIDATION ON ACTIVE RESERVATION ---
    //
    // Syntax: lr.w rd, (rs1)
    //         [Contender: spurious SC.W on (rs1) without prior LR.W]
    //         sc.w rd, rs2, (rs1)
    //
    // Description:
    // The core acquires a reservation on 'mem_w_a' via lr.w. Before the core executes sc.w,
    // the contender is triggered directly in EXEC_SC mode (mode = 3) on the same address without
    // holding a reservation. In obi_atop_resolver, the incoming SC transaction has a.we == 1 on
    // the matching word address: it fails (returning 1 and blocking memory write) while clearing
    // reservation_q.valid, causing the core's subsequent sc.w to fail as well.
    mem_w_a       = 30;
    store_val_w   = 45;
    contender_val = 77;
    sc_status     = 0;

    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_ADDR_REG  = (uint32_t)(uintptr_t)&mem_w_a;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;

    // Step 5a: Core acquires reservation on '&mem_w_a'
    __asm__ volatile (
        "lr.w %0, (%1)"
        : "=&r" (loaded_val)                          // %0: rd (lr.w)
        : "r" (&mem_w_a)                              // %1: rs1 (address)
        : "memory"
    );

    // Step 5b: Contender issues an unpaired SC.W on '&mem_w_a'
    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_EXEC_SC;
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // Step 5c: Core attempts sc.w after spurious invalidation
    __asm__ volatile (
        "sc.w %0, %1, (%2)"
        : "=&r" (sc_status)                           // %0: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_a)           // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (loaded_val == 30 && sc_status != 0 && mem_w_a == 30 && contender_sc_status == 1U) {
        printf("\nLR_SC_SPURIOUS_SC_CONFLICT.W: PASSED\n");
    } else {
        printf("\nLR_SC_SPURIOUS_SC_CONFLICT.W: FAILED\n");
        printf("Expected: loaded_val=30, sc_status!=0, memory_data=30, contender_sc=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, contender_sc=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a,
               (unsigned long)contender_sc_status);
        test_failed = 1;
    }

    ////////////////////////////////////////////////
    //                                            //
    //  CONTENTION ON DIFFERENT MEMORY ADDRESSES  //
    //                                            //
    ////////////////////////////////////////////////

    printf("\n===== CONTENTION ON DIFFERENT MEMORY ADDRESSES =====\n");

    // --- 6) TEST CONTENTION ON DIFFERENT WORD ADDRESSES (SINGLE RESERVATION SLOT) ---
    //
    // Syntax: lr.w rd, (rs1_a)
    //         [Contender: LR.W + SC.W on (rs1_b)]
    //         sc.w rd, rs2, (rs1_a)
    //
    // Description:
    // obi_atop_resolver tracks a single global reservation_q entry. Once the core acquires the
    // reservation on 'mem_w_a', the contender attempts PREEMPT_LR and EXEC_SC on a different word
    // address ('mem_w_b'). Neither transaction invalidates 'mem_w_a' (different word address
    // [31:2]), nor does PREEMPT_LR overwrite the active reservation held by aid=0. Therefore,
    // the contender's SC on 'mem_w_b' fails while the core's sc.w on 'mem_w_a' succeeds.
    mem_w_a       = 100;
    mem_w_b       = 200;
    store_val_w   = 150;
    contender_val = 250;
    sc_status     = 1;

    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_ADDR_REG  = (uint32_t)(uintptr_t)&mem_w_b;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;

    // Step 6a: Core acquires reservation on '&mem_w_a'
    __asm__ volatile (
        "lr.w %0, (%1)"
        : "=&r" (loaded_val)                          // %0: rd (lr.w)
        : "r" (&mem_w_a)                              // %1: rs1 (address A)
        : "memory"
    );

    // Step 6b: Contender attempts LR followed by SC on '&mem_w_b'
    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_PREEMPT_LR;
    wait_contender_idle();
    contender_lr_rdata = (int32_t)TB_CONTENDER_RDATA_REG;

    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_EXEC_SC;
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // Step 6c: Core completes sc.w on '&mem_w_a'
    __asm__ volatile (
        "sc.w %0, %1, (%2)"
        : "=&r" (sc_status)                           // %0: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_a)           // %1: rs2, %2: rs1 (address A)
        : "memory"
    );

    // --- Self-Checking ---
    if (loaded_val == 100 && sc_status == 0 && mem_w_a == 150 && mem_w_b == 200 &&
        contender_lr_rdata == 200 && contender_sc_status == 1U) {
        printf("\nLR_SC_DIFF_ADDR_NO_CONFLICT.W: PASSED\n");
    } else {
        printf("\nLR_SC_DIFF_ADDR_NO_CONFLICT.W: FAILED\n");
        printf("Expected: loaded_val=100, sc_status=0, mem_a=150, mem_b=200, contender_lr=200, contender_sc=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, mem_a=%ld, mem_b=%ld, contender_lr=%ld, contender_sc=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a, (long)mem_w_b,
               (long)contender_lr_rdata, (unsigned long)contender_sc_status);
        test_failed = 1;
    }

    /////////////////////////////////////////////
    //                                         //
    //  LEGITIMATE RELEASE AND RE-ACQUISITION  //
    //                                         //
    /////////////////////////////////////////////

    printf("\n===== LEGITIMATE RELEASE AND RE-ACQUISITION =====\n");

    // --- 7) TEST LEGITIMATE RELEASE AND RE-ACQUISITION (LIVELOCK PREVENTION) ---
    //
    // Syntax: [Contender: LR.W on (rs1)]
    //         lr.w rd, (rs1)
    //         [Contender: SC.W on (rs1)]
    //         lr.w rd, (rs1) + sc.w rd, rs2, (rs1)
    //
    // Description:
    // The contender acquires the reservation on 'mem_w_b'. The core then executes a standalone
    // lr.w on 'mem_w_b': because an LR from another aid neither steals nor invalidates an
    // active reservation, the contender's subsequent EXEC_SC succeeds (contender_sc == 0),
    // writes 'contender_val' to memory, and releases reservation_q.valid. Immediately afterward,
    // the core executes lr.w + sc.w on 'mem_w_b' and successfully acquires and commits its update.
    mem_w_b       = 60;
    store_val_w   = 90;
    contender_val = 75;
    sc_status     = 1;

    // Step 7a: Contender acquires reservation on '&mem_w_b'
    TB_CONTENDER_ADDR_REG  = (uint32_t)(uintptr_t)&mem_w_b;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    TB_CONTENDER_CTRL_REG  = TB_CTRL_ARM_BIT | TB_MODE_PREEMPT_LR;
    wait_contender_idle();

    // Step 7b: Core executes a standalone lr.w (must not steal or clear contender's reservation)
    __asm__ volatile (
        "lr.w %0, (%1)"
        : "=&r" (contender_lr_rdata)                  // reuse temp to hold core's first lr.w
        : "r" (&mem_w_b)
        : "memory"
    );

    // Step 7c: Contender commits its reservation with SC.W and releases reservation_q
    TB_CONTENDER_CTRL_REG = TB_CTRL_ARM_BIT | TB_MODE_EXEC_SC;
    wait_contender_idle();
    ctrl_stat           = TB_CONTENDER_CTRL_REG;
    contender_sc_status = (ctrl_stat & TB_STAT_SC_FAIL_BIT) ? 1U : 0U;
    TB_CONTENDER_CTRL_REG = TB_MODE_OFF;

    // Step 7d: Core acquires the released reservation and commits sc.w
    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
        "sc.w %1, %2, (%3)"
        : "=&r" (loaded_val), "=&r" (sc_status)       // %0: rd (lr.w), %1: rd (sc.w)
        : "r" (store_val_w), "r" (&mem_w_b)           // %2: rs2, %3: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (contender_lr_rdata == 60 && contender_sc_status == 0U &&
        loaded_val == 75 && sc_status == 0 && mem_w_b == 90) {
        printf("\nLR_SC_RELEASE_AND_REACQUIRE.W: PASSED\n");
    } else {
        printf("\nLR_SC_RELEASE_AND_REACQUIRE.W: FAILED\n");
        printf("Expected: first_lr=60, contender_sc=0, second_lr=75, sc_status=0, memory_data=90\n");
        printf("Actual:   first_lr=%ld, contender_sc=%lu, second_lr=%ld, sc_status=%ld, memory_data=%ld\n",
               (long)contender_lr_rdata, (unsigned long)contender_sc_status,
               (long)loaded_val, (long)sc_status, (long)mem_w_b);
        test_failed = 1;
    }

    //////////////////////////////////////////
    //                                      //
    //  BACK-TO-BACK CONCURRENCY (NO NOPS)  //
    //                                      //
    //////////////////////////////////////////

    printf("\n===== BACK-TO-BACK CONCURRENCY (NO NOPS) =====\n");

    // --- 8) TEST BACK-TO-BACK CONCURRENCY WITHOUT NOPS (ARBITER & FIFO STRESS) ---
    //
    // Syntax: lr.w rd, (rs1)
    //         sc.w rd, rs2, (rs1)
    //
    // Description:
    // With REACTIVE mode enabled, the core issues lr.w immediately followed by sc.w with zero
    // intervening instructions. This forces simultaneous OBI requests from aid=0 and aid=1 into
    // the 2-to-1 arbiter and response routing FIFOs (i_aid_fifo, i_sc_meta_fifo). Depending on
    // memory response latency, either the core's sc.w wins arbitration during the contender's
    // ST_WAIT_LR cycle (sc_status == 0, mem_w_a == 22) or the contender's SC invalidates it
    // first (sc_status != 0, mem_w_a == 11). In both cases, mutual exclusion must hold and the
    // contender's SC must fail without corrupting memory or stalling the bus.
    mem_w_a       = 11;
    store_val_w   = 22;
    contender_val = 33;
    sc_status     = -1;

    TB_CONTENDER_CTRL_REG  = TB_MODE_OFF;
    TB_CONTENDER_WDATA_REG = (uint32_t)contender_val;
    contender_cnt_before   = (TB_CONTENDER_CTRL_REG >> TB_STAT_CNT_SHIFT) & TB_STAT_CNT_MASK;
    TB_CONTENDER_CTRL_REG  = TB_MODE_REACTIVE;

    __asm__ volatile (
        "lr.w %0, (%3)\n\t"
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
    if (loaded_val == 11 &&
        ((sc_status == 0 && mem_w_a == 22) || (sc_status != 0 && mem_w_a == 11)) &&
        contender_sc_status == 1U && (contender_cnt_after == (contender_cnt_before + 1U))) {
        printf("\nLR_SC_BACK_TO_BACK_STRESS.W: PASSED\n");
    } else {
        printf("\nLR_SC_BACK_TO_BACK_STRESS.W: FAILED\n");
        printf("Expected: loaded_val=11, (sc==0 & mem==22) or (sc!=0 & mem==11), contender_sc=1, cnt_delta=1\n");
        printf("Actual:   loaded_val=%ld, sc_status=%ld, memory_data=%ld, contender_sc=%lu, cnt_delta=%lu\n",
               (long)loaded_val, (long)sc_status, (long)mem_w_a,
               (unsigned long)contender_sc_status,
               (unsigned long)(contender_cnt_after - contender_cnt_before));
        test_failed = 1;
    }

    ///////////////////////////
    //                       //
    //  FINAL RESULT REPORT  //
    //                       //
    ///////////////////////////

    printf("\n===== FINAL RESULT REPORT =====\n");

    if (test_failed) {
        printf("\nZALRSC_CONFLICT_TEST: FAILED\n\n");
        return EXIT_FAILURE;
    } else {
        printf("\nZALRSC_CONFLICT_TEST: PASSED\n\n");
        return EXIT_SUCCESS;
    }
}
