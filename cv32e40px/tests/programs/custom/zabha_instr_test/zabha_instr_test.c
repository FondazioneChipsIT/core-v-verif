/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//                                                                                                                         //
//  This test program was written by following the official OpenHW's docs provided for "CORE-V Verification Strategy"      //
//  as of 19/10/2026                                                                                                       //
//                                                                                                                         //
//  Author: Riccardo Giani (UniBo)                                                                                         //
//  Description: this testcase takes into account the atomic instructions belonging to the RV32A Zabha extension           //
//               (AMOSWAP.[B|H], AMOADD.[B|H], AMOAND.[B|H], AMOOR.[B|H], AMOXOR.[B|H], AMOMAX[U].[B|H], AMOMIN[U].[B|H])  //
//                                                                                                                         //
/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----- VERY IMPORTANT -----
// This testcase can be ran using two different top wrappers (see the QUICK USAGE TIP at the beginning of the top wrappers):
// - when using "cv32e40px_top_default.sv" the obi_atop_resolver IS NOT instanciated, which means that
//   the read/write phases of Zabha instructions are treated as normal load/store operations;
// - when using "cv32e40px_top_zalrsc.sv" the obi_atop_resolver IS instanciated, which means that
//   the read/write phases of Zabha instructions are remapped as LR/SC operations.
// --------------------------

// ----- VERY IMPORTANT -----
// This testcase needs a different toolchain than the Zaamo and Zalrsc instuction testcases:
// < export CV_SW_TOOLCHAIN=/srv/home/riccardo.giani/opt/riscv/riscv-embecosm-embedded-rocky8-20260906 >
// < export CV_SW_PREFIX=riscv32-unknown-elf- >
//
// Launch this test specifying the risc-v march, otherwise the Zabha extension won't be recognized:
// < make test TEST=zabha_instr_test USE_ISS=NO COMP=NO RISCV_MARCH=rv32imac_zicsr_zifencei_zabha >
// --------------------------

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

// ----- GLOBAL VARIABLES -----
// OPCODE & EXECUTION PIPELINE
// Byte (.b)
volatile int8_t mem_b_swap, mem_b_add, mem_b_and, mem_b_or, mem_b_xor, mem_b_max, mem_b_min;
volatile uint8_t mem_b_maxu, mem_b_minu;
// Halfword (.h)
volatile int16_t mem_h_swap, mem_h_add, mem_h_and, mem_h_or, mem_h_xor, mem_h_max, mem_h_min;
volatile uint16_t mem_h_maxu, mem_h_minu;

// OPERATION-SPECIFIC EDGE CASES
volatile int8_t   mem_b_add_ovf, mem_b_add_udf, mem_b_and_comp, mem_b_xor_zero, mem_b_max_cross, mem_b_min_cross, mem_b_min_ext, mem_b_swap_ext;
volatile uint8_t  mem_b_maxu_pol, mem_b_minu_pol;
volatile int16_t  mem_h_add_ovf, mem_h_add_udf, mem_h_and_comp, mem_h_xor_zero, mem_h_max_cross, mem_h_min_cross, mem_h_min_ext, mem_h_swap_ext;
volatile uint16_t mem_h_maxu_pol, mem_h_minu_pol;

// REGISTER-SPECIFIC EDGE CASES
volatile int8_t  mem_b_rd_x0, mem_b_rs2_x0, mem_b_rd_rs2, mem_b_rd_rs1, mem_b_all_alias;
volatile int16_t mem_h_rd_x0, mem_h_rs2_x0, mem_h_rd_rs2, mem_h_rd_rs1, mem_h_all_alias;
// ----------------------------

int main(int argc, char *argv[])
{
    int32_t original_val;
    uint32_t original_val_unsigned;
    int test_failed = 0;

    //////////////////////////////////////
    //                                  //
    //  OPCODE & EXECUTION IN PIPELINE  //
    //                                  //
    //////////////////////////////////////

    printf("\n===== OPCODE & EXECUTION IN PIPELINE =====\n");

    // ==========================================
    //            BYTE (.B) INSTRUCTIONS
    // ==========================================

    // --- 1) TEST AMOSWAP.B ---
    //
    // Syntax: amoswap.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_swap' in 'original_val', 
    // then unconditionally writes 'swap_val_b' into memory
    mem_b_swap = 10;
    int8_t swap_val_b = 25;

    __asm__ volatile (
        "amoswap.b %0, %1, (%2)"
        : "=&r" (original_val)                    // %0: rd
        : "r" (swap_val_b), "r" (&mem_b_swap)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == 10 && mem_b_swap == 25) {
        printf("\nAMO_SWAP.B: PASSED\n");
    } else {
        printf("\nAMO_SWAP.B: FAILED\n");
        printf("Expected: original_val=10, memory_data=25\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_swap);
        test_failed = 1;
    }

    // --- 2) TEST AMOADD.B ---
    //
    // Syntax: amoadd.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_add' in 'original_val', 
    // then sums 'add_val_b' and saves the new result in memory
    mem_b_add = 10;
    int8_t add_val_b = 5;

    __asm__ volatile (
        "amoadd.b %0, %1, (%2)"
        : "=&r" (original_val)                  // %0: rd
        : "r" (add_val_b), "r" (&mem_b_add)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == 10 && mem_b_add == 15) {
        printf("\nAMO_ADD.B: PASSED\n");
    } else {
        printf("\nAMO_ADD.B: FAILED\n");
        printf("Expected: original_val=10, memory_data=15\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_add);
        test_failed = 1;
    }

    // --- 3) TEST AMOAND.B ---
    //
    // Syntax: amoand.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_and' in 'original_val', 
    // then performs a bitwise AND with 'and_val_b' and saves the new result in memory
    mem_b_and = 12;        // b1100
    int8_t and_val_b = 10; // b1010

    __asm__ volatile (
        "amoand.b %0, %1, (%2)"
        : "=&r" (original_val)                  // %0: rd
        : "r" (and_val_b), "r" (&mem_b_and)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == 12 && mem_b_and == 8) {
        printf("\nAMO_AND.B: PASSED\n");
    } else {
        printf("\nAMO_AND.B: FAILED\n");
        printf("Expected: original_val=12, memory_data=8\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_and);
        test_failed = 1;
    }

    // --- 4) TEST AMOOR.B ---
    //
    // Syntax: amoor.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_or' in 'original_val', 
    // then performs a bitwise OR with 'or_val_b' and saves the new result in memory
    mem_b_or = 12;        // b1100
    int8_t or_val_b = 10; // b1010

    __asm__ volatile (
        "amoor.b %0, %1, (%2)"
        : "=&r" (original_val)                // %0: rd
        : "r" (or_val_b), "r" (&mem_b_or)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == 12 && mem_b_or == 14) {
        printf("\nAMO_OR.B: PASSED\n");
    } else {
        printf("\nAMO_OR.B: FAILED\n");
        printf("Expected: original_val=12, memory_data=14\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_or);
        test_failed = 1;
    }

    // --- 5) TEST AMOXOR.B ---
    //
    // Syntax: amoxor.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_xor' in 'original_val', 
    // then performs a bitwise XOR with 'xor_val_b' and saves the new result in memory
    mem_b_xor = 12;        // b1100
    int8_t xor_val_b = 6;  // b0110

    __asm__ volatile (
        "amoxor.b %0, %1, (%2)"
        : "=&r" (original_val)                  // %0: rd
        : "r" (xor_val_b), "r" (&mem_b_xor)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == 12 && mem_b_xor == 10) {
        printf("\nAMO_XOR.B: PASSED\n");
    } else {
        printf("\nAMO_XOR.B: FAILED\n");
        printf("Expected: original_val=12, memory_data=10\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_xor);
        test_failed = 1;
    }

    // --- 6) TEST AMOMAX.B ---
    //
    // Syntax: amomax.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_max' in 'original_val', 
    // then performs a signed MAX comparison with 'max_val_b' and saves the new result in memory
    mem_b_max = -10;     
    int8_t max_val_b = -2;

    __asm__ volatile (
        "amomax.b %0, %1, (%2)"
        : "=&r" (original_val)                  // %0: rd
        : "r" (max_val_b), "r" (&mem_b_max)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == -10 && mem_b_max == -2) {
        printf("\nAMO_MAX.B: PASSED\n");
    } else {
        printf("\nAMO_MAX.B: FAILED\n");
        printf("Expected: original_val=-10, memory_data=-2\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_max);
        test_failed = 1;
    }

    // --- 7) TEST AMOMAXU.B ---
    //
    // Syntax: amomaxu.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_maxu' in 'original_val', 
    // then performs an unsigned MAX comparison with 'maxu_val_b' and saves the new result in memory
    mem_b_maxu = 10;     
    uint8_t maxu_val_b = 20;

    __asm__ volatile (
        "amomaxu.b %0, %1, (%2)"
        : "=&r" (original_val_unsigned)           // %0: rd
        : "r" (maxu_val_b), "r" (&mem_b_maxu)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val_unsigned == 10 && mem_b_maxu == 20) {
        printf("\nAMO_MAXU.B: PASSED\n");
    } else {
        printf("\nAMO_MAXU.B: FAILED\n");
        printf("Expected: original_val=10, memory_data=20\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val_unsigned, (long)mem_b_maxu);
        test_failed = 1;
    }

    // --- 8) TEST AMOMIN.B ---
    //
    // Syntax: amomin.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_min' in 'original_val', 
    // then performs a signed min comparison with 'min_val_b' and saves the new result in memory
    mem_b_min = -10;     
    int8_t min_val_b = -20;

    __asm__ volatile (
        "amomin.b %0, %1, (%2)"
        : "=&r" (original_val)                  // %0: rd
        : "r" (min_val_b), "r" (&mem_b_min)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == -10 && mem_b_min == -20) {
        printf("\nAMO_MIN.B: PASSED\n");
    } else {
        printf("\nAMO_MIN.B: FAILED\n");
        printf("Expected: original_val=-10, memory_data=-20\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_min);
        test_failed = 1;
    }

    // --- 9) TEST AMOMINU.B ---
    //
    // Syntax: amominu.b rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_b_minu' in 'original_val', 
    // then performs an unsigned min comparison with 'minu_val_b' and saves the new result in memory
    mem_b_minu = 10;     
    uint8_t minu_val_b = 7;

    __asm__ volatile (
        "amominu.b %0, %1, (%2)"
        : "=&r" (original_val_unsigned)           // %0: rd
        : "r" (minu_val_b), "r" (&mem_b_minu)     // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val_unsigned == 10 && mem_b_minu == 7) {
        printf("\nAMO_MINU.B: PASSED\n");
    } else {
        printf("\nAMO_MINU.B: FAILED\n");
        printf("Expected: original_val=10, memory_data=7\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val_unsigned, (long)mem_b_minu);
        test_failed = 1;
    }


    // ==========================================
    //          HALFWORD (.H) INSTRUCTIONS
    // ==========================================

    // --- 10) TEST AMOSWAP.H ---
    //
    // Syntax: amoswap.h rd, rs2, (rs1)
    //
    // the instruction loads the actual value of 'mem_h_swap' in 'original_val', 
    // then unconditionally writes 'swap_val_h' into memory
    mem_h_swap = 10;
    int16_t swap_val_h = 25;

    __asm__ volatile (
        "amoswap.h %0, %1, (%2)"
        : "=&r" (original_val)                 // %0: rd
        : "r" (swap_val_h), "r" (&mem_h_swap)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val == 10 && mem_h_swap == 25) {
        printf("\nAMO_SWAP.H: PASSED\n");
    } else {
        printf("\nAMO_SWAP.H: FAILED\n");
        printf("Expected: original_val=10, memory_data=25\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_swap);
        test_failed = 1;
    }

    // --- 11) TEST AMOADD.H ---
    //
    // Syntax: amoadd.h rd, rs2, (rs1)
    //
    // the instruction loads the actual value of 'mem_h_add' in 'original_val', 
    // then sums 'add_val_h' and saves the new result in memory
    mem_h_add = 10;
    int16_t add_val_h = 5;

    __asm__ volatile (
        "amoadd.h %0, %1, (%2)"
        : "=&r" (original_val)               // %0: rd
        : "r" (add_val_h), "r" (&mem_h_add)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val == 10 && mem_h_add == 15) {
        printf("\nAMO_ADD.H: PASSED\n");
    } else {
        printf("\nAMO_ADD.H: FAILED\n");
        printf("Expected: original_val=10, memory_data=15\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_add);
        test_failed = 1;
    }

    // --- 12) TEST AMOAND.H ---
    //
    // Syntax: amoand.h rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_h_and' in 'original_val', 
    // then performs a bitwise AND with 'and_val_h' and saves the new result in memory
    mem_h_and = 12;         // b1100
    int16_t and_val_h = 10; // b1010

    __asm__ volatile (
        "amoand.h %0, %1, (%2)"
        : "=&r" (original_val)               // %0: rd
        : "r" (and_val_h), "r" (&mem_h_and)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val == 12 && mem_h_and == 8) {
        printf("\nAMO_AND.H: PASSED\n");
    } else {
        printf("\nAMO_AND.H: FAILED\n");
        printf("Expected: original_val=12, memory_data=8\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_and);
        test_failed = 1;
    }

    // --- 13) TEST AMOOR.H ---
    //
    // Syntax: amoor.h rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_h_or' in 'original_val', 
    // then performs a bitwise OR with 'or_val_h' and saves the new result in memory
    mem_h_or = 12;         // b1100
    int16_t or_val_h = 10; // b1010

    __asm__ volatile (
        "amoor.h %0, %1, (%2)"
        : "=&r" (original_val)             // %0: rd
        : "r" (or_val_h), "r" (&mem_h_or)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val == 12 && mem_h_or == 14) {
        printf("\nAMO_OR.H: PASSED\n");
    } else {
        printf("\nAMO_OR.H: FAILED\n");
        printf("Expected: original_val=12, memory_data=14\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_or);
        test_failed = 1;
    }

    // --- 14) TEST AMOXOR.H ---
    //
    // Syntax: amoxor.h rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_h_xor' in 'original_val', 
    // then performs a bitwise XOR with 'xor_val_h' and saves the new result in memory
    mem_h_xor = 12;         // b1100
    int16_t xor_val_h = 6;  // b0110

    __asm__ volatile (
        "amoxor.h %0, %1, (%2)"
        : "=&r" (original_val)               // %0: rd
        : "r" (xor_val_h), "r" (&mem_h_xor)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val == 12 && mem_h_xor == 10) {
        printf("\nAMO_XOR.H: PASSED\n");
    } else {
        printf("\nAMO_XOR.H: FAILED\n");
        printf("Expected: original_val=12, memory_data=10\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_xor);
        test_failed = 1;
    }

    // --- 15) TEST AMOMAX.H ---
    //
    // Syntax: amomax.h rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_h_max' in 'original_val', 
    // then performs a signed MAX comparison with 'max_val_h' and saves the new result in memory
    mem_h_max = -10;     
    int16_t max_val_h = -2;

    __asm__ volatile (
        "amomax.h %0, %1, (%2)"
        : "=&r" (original_val)               // %0: rd
        : "r" (max_val_h), "r" (&mem_h_max)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val == -10 && mem_h_max == -2) {
        printf("\nAMO_MAX.H: PASSED\n");
    } else {
        printf("\nAMO_MAX.H: FAILED\n");
        printf("Expected: original_val=-10, memory_data=-2\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_max);
        test_failed = 1;
    }

    // --- 16) TEST AMOMAXU.H ---
    //
    // Syntax: amomaxu.h rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_h_maxu' in 'original_val', 
    // then performs a signed MAX comparison with 'maxu_val_h' and saves the new result in memory
    mem_h_maxu = 10;     
    uint16_t maxu_val_h = 20;

    __asm__ volatile (
        "amomaxu.h %0, %1, (%2)"
        : "=&r" (original_val_unsigned)        // %0: rd
        : "r" (maxu_val_h), "r" (&mem_h_maxu)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val_unsigned == 10 && mem_h_maxu == 20) {
        printf("\nAMO_MAXU.H: PASSED\n");
    } else {
        printf("\nAMO_MAXU.H: FAILED\n");
        printf("Expected: original_val=10, memory_data=20\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val_unsigned, (long)mem_h_maxu);
        test_failed = 1;
    }

    // --- 17) TEST AMOMIN.H ---
    //
    // Syntax: amomin.h rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_h_min' in 'original_val', 
    // then performs a signed min comparison with 'min_val_h' and saves the new result in memory
    mem_h_min = -10;     
    int16_t min_val_h = -20;

    __asm__ volatile (
        "amomin.h %0, %1, (%2)"
        : "=&r" (original_val)               // %0: rd
        : "r" (min_val_h), "r" (&mem_h_min)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val == -10 && mem_h_min == -20) {
        printf("\nAMO_MIN.H: PASSED\n");
    } else {
        printf("\nAMO_MIN.H: FAILED\n");
        printf("Expected: original_val=-10, memory_data=-20\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_min);
        test_failed = 1;
    }

    // --- 18) TEST AMOMINU.H ---
    //
    // Syntax: amominu.h rd, rs2, (rs1)
    //
    // Description:
    // the instruction loads the actual value of 'mem_h_minu' in 'original_val', 
    // then performs a signed min comparison with 'minu_val_h' and saves the new result in memory
    mem_h_minu = 10;     
    uint16_t minu_val_h = 7;

    __asm__ volatile (
        "amominu.h %0, %1, (%2)"
        : "=&r" (original_val_unsigned)        // %0: rd
        : "r" (minu_val_h), "r" (&mem_h_minu)  // %1: rs2, %2: rs1 (address)
        : "memory"
    );

    if (original_val_unsigned == 10 && mem_h_minu == 7) {
        printf("\nAMO_MINU.H: PASSED\n");
    } else {
        printf("\nAMO_MINU.H: FAILED\n");
        printf("Expected: original_val=10, memory_data=7\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val_unsigned, (long)mem_h_minu);
        test_failed = 1;
    }

    ////////////////////////////
    //                        //
    //  ADDRESS MISALIGNMENT  //
    //                        //
    ////////////////////////////

    printf("\n===== ADDRESS MISALIGNMENT =====\n");

    volatile uint32_t misaligned_buffer[2] __attribute__((aligned(4))) = {0, 0};
    // craft an odd address (offset +1 byte):
    // - misaligned for Halfword (.h) operations -> MUST trap (mcause = 6)
    // - naturally aligned for Byte (.b) operations -> MUST NOT trap
    uint16_t *misaligned_addr_h = (uint16_t *)((uint8_t *)misaligned_buffer + 1);
    uint8_t  *odd_addr_b        = (uint8_t *)misaligned_buffer + 1;

    uint32_t old_mtvec;
    uint32_t actual_cause = 0xFFFFFFFFU; // sentinel value
    uint32_t trap_taken   = 0U;
    int16_t  add_val_mis_h = 5;
    uint32_t handler_addr;

    // --- 19) TEST AMOADD.H (MISALIGNED) ---
    __asm__ volatile (
        "la   %[h_addr], 1f\n\t"               // 1. compute the address of local handler
        "andi %[h_addr], %[h_addr], -4\n\t"    // 2. force MODE = 00 (direct mode)
        "csrr %[old_vec], mtvec\n\t"           // 3. save old mtvec
        "csrw mtvec, %[h_addr]\n\t"            // 4. set new mtvec (will not be truncated)

        "amoadd.h zero, %[val], (%[addr])\n\t" // 5. instruction with halfword misalignment (MUST generate trap)
        "j 2f\n\t"                             // 6. skip handler if NOT trap

        ".balign 256\n\t"                      // <-- needed hardware alignment
        "1:\n\t"                               // <-- LOCAL TRAP HANDLER
        "csrr %[cause], mcause\n\t"            // 7. read exception's cause
        "li   %[taken], 1\n\t"                 // 8. signal taken trap

        "2:\n\t"                               // <-- RESET & END
        "csrw mtvec, %[old_vec]\n\t"           // 9. reset old BSP's mtvec

        : [old_vec] "=&r" (old_mtvec),
          [h_addr]  "=&r" (handler_addr),
          [cause]   "+r"  (actual_cause),
          [taken]   "+r"  (trap_taken)
        : [val]     "r"   (add_val_mis_h),
          [addr]    "r"   (misaligned_addr_h)
        : "memory"
    );

    // --- Self-Checking ---
    if (trap_taken == 1U && actual_cause == 6U) {
        printf("\nAMO_ADD.H (MISALIGNED): PASSED\n");
    } else {
        printf("\nAMO_ADD.H (MISALIGNED): FAILED\n");
        printf("Trap taken: %lu (Expected: 1)\n", (unsigned long)trap_taken);
        printf("Actual mcause: %lu (Expected mcause: 6)\n", (unsigned long)actual_cause);
        test_failed = 1;
    }

    // --- 20) TEST AMOADD.B (ODD ADDRESS - NO TRAP) ---
    // Byte operations have 1-byte natural alignment, so odd addresses must complete normally
    *odd_addr_b = 10;
    int8_t add_val_odd_b = 7;

    __asm__ volatile (
        "amoadd.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (add_val_odd_b), "r" (odd_addr_b)
        : "memory"
    );

    // --- Self-Checking ---
    if (original_val == 10 && *odd_addr_b == 17) {
        printf("\nAMO_ADD.B (ODD ADDRESS): PASSED\n");
    } else {
        printf("\nAMO_ADD.B (ODD ADDRESS): FAILED\n");
        printf("Expected: original_val=10, memory_data=17\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)*odd_addr_b);
        test_failed = 1;
    }

    /////////////////////////////////////
    //                                 //
    //  OPERATION-SPECIFIC EDGE CASES  //
    //                                 //
    /////////////////////////////////////

    printf("\n===== OPERATION-SPECIFIC EDGE CASES =====\n");

    // ==========================================
    // ARITHMETIC OVER/UNDERFLOW (AMOADD.[B|H])
    // ==========================================

    // --- AMOADD.B (Arithmetic Overflow) ---
    // INT8_MAX + 1 --> INT8_MIN
    mem_b_add_ovf = 127; // 0x7F (INT8_MAX)
    int8_t add_ovf_val_b = 1;

    __asm__ volatile (
        "amoadd.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (add_ovf_val_b), "r" (&mem_b_add_ovf)
        : "memory"
    );

    if (original_val == 127 && mem_b_add_ovf == -128) {
        printf("\nAMO_ADD.B (OVERFLOW): PASSED\n");
    } else {
        printf("\nAMO_ADD.B (OVERFLOW): FAILED\n");
        printf("Expected: original_val=127, memory_data=-128\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_add_ovf);
        test_failed = 1;
    }

    // --- AMOADD.B (Arithmetic Underflow) ---
    // INT8_MIN + (-1) --> INT8_MAX
    mem_b_add_udf = -128;
    int8_t add_udf_val_b = -1;

    __asm__ volatile (
        "amoadd.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (add_udf_val_b), "r" (&mem_b_add_udf)
        : "memory"
    );

    if (original_val == -128 && mem_b_add_udf == 127) {
        printf("\nAMO_ADD.B (UNDERFLOW): PASSED\n");
    } else {
        printf("\nAMO_ADD.B (UNDERFLOW): FAILED\n");
        printf("Expected: original_val=-128, memory_data=127\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_add_udf);
        test_failed = 1;
    }

    // --- AMOADD.H (Arithmetic Overflow) ---
    // INT16_MAX + 1 --> INT16_MIN
    mem_h_add_ovf = 32767; // 0x7FFF (INT16_MAX)
    int16_t add_ovf_val_h = 1;

    __asm__ volatile (
        "amoadd.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (add_ovf_val_h), "r" (&mem_h_add_ovf)
        : "memory"
    );

    if (original_val == 32767 && mem_h_add_ovf == -32768) {
        printf("\nAMO_ADD.H (OVERFLOW): PASSED\n");
    } else {
        printf("\nAMO_ADD.H (OVERFLOW): FAILED\n");
        printf("Expected: original_val=32767, memory_data=-32768\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_add_ovf);
        test_failed = 1;
    }

    // --- AMOADD.H (Arithmetic Underflow) ---
    // INT16_MIN + (-1) --> INT16_MAX
    mem_h_add_udf = -32768;
    int16_t add_udf_val_h = -1;

    __asm__ volatile (
        "amoadd.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (add_udf_val_h), "r" (&mem_h_add_udf)
        : "memory"
    );

    if (original_val == -32768 && mem_h_add_udf == 32767) {
        printf("\nAMO_ADD.H (UNDERFLOW): PASSED\n");
    } else {
        printf("\nAMO_ADD.H (UNDERFLOW): FAILED\n");
        printf("Expected: original_val=-32768, memory_data=32767\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_add_udf);
        test_failed = 1;
    }

    // ==========================================
    // BOOLEAN MASKS AND PATTERNS (AMOAND.[B|H], AMOXOR.[B|H])
    // ==========================================

    // --- AMOAND.B (Complementary Patterns) ---
    mem_b_and_comp = (int8_t)0xAA; // b10101010
    int8_t and_comp_val_b = 0x55;  // b01010101

    __asm__ volatile (
        "amoand.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (and_comp_val_b), "r" (&mem_b_and_comp)
        : "memory"
    );

    if (original_val == (int8_t)0xAA && mem_b_and_comp == 0x00) {
        printf("\nAMO_AND.B (COMPLEMENTARY PATTERN): PASSED\n");
    } else {
        printf("\nAMO_AND.B (COMPLEMENTARY PATTERN): FAILED\n");
        test_failed = 1;
    }

    // --- AMOXOR.B (Self-Zeroing) ---
    mem_b_xor_zero = (int8_t)0xA5;
    int8_t xor_zero_val_b = (int8_t)0xA5;

    __asm__ volatile (
        "amoxor.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (xor_zero_val_b), "r" (&mem_b_xor_zero)
        : "memory"
    );

    if (original_val == (int8_t)0xA5 && mem_b_xor_zero == 0x00) {
        printf("\nAMO_XOR.B (SELF-ZEROING): PASSED\n");
    } else {
        printf("\nAMO_XOR.B (SELF-ZEROING): FAILED\n");
        test_failed = 1;
    }

    // --- AMOAND.H (Complementary Patterns) ---
    mem_h_and_comp = (int16_t)0xAAAA; // b1010...1010
    int16_t and_comp_val_h = 0x5555;  // b0101...0101

    __asm__ volatile (
        "amoand.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (and_comp_val_h), "r" (&mem_h_and_comp)
        : "memory"
    );

    if (original_val == (int16_t)0xAAAA && mem_h_and_comp == 0x0000) {
        printf("\nAMO_AND.H (COMPLEMENTARY PATTERN): PASSED\n");
    } else {
        printf("\nAMO_AND.H (COMPLEMENTARY PATTERN): FAILED\n");
        test_failed = 1;
    }

    // --- AMOXOR.H (Self-Zeroing) ---
    mem_h_xor_zero = (int16_t)0xBEEF;
    int16_t xor_zero_val_h = (int16_t)0xBEEF;

    __asm__ volatile (
        "amoxor.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (xor_zero_val_h), "r" (&mem_h_xor_zero)
        : "memory"
    );

    if (original_val == (int16_t)0xBEEF && mem_h_xor_zero == 0x0000) {
        printf("\nAMO_XOR.H (SELF-ZEROING): PASSED\n");
    } else {
        printf("\nAMO_XOR.H (SELF-ZEROING): FAILED\n");
        test_failed = 1;
    }

    // ==========================================
    // SIGNED COMPARISON LIMITS (AMOMAX.[B|H], AMOMIN.[B|H])
    // ==========================================

    // --- AMOMAX.B (Zero Crossing) ---
    mem_b_max_cross = -1;
    int8_t max_zero_val_b = 0;

    __asm__ volatile (
        "amomax.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (max_zero_val_b), "r" (&mem_b_max_cross)
        : "memory"
    );

    if (original_val == -1 && mem_b_max_cross == 0) {
        printf("\nAMO_MAX.B (ZERO CROSSING): PASSED\n");
    } else {
        printf("\nAMO_MAX.B (ZERO CROSSING): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMIN.B (Zero Crossing) ---
    mem_b_min_cross = 0;
    int8_t min_zero_val_b = -1;

    __asm__ volatile (
        "amomin.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (min_zero_val_b), "r" (&mem_b_min_cross)
        : "memory"
    );

    if (original_val == 0 && mem_b_min_cross == -1) {
        printf("\nAMO_MIN.B (ZERO CROSSING): PASSED\n");
    } else {
        printf("\nAMO_MIN.B (ZERO CROSSING): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMIN.B (Discordant Extremes) ---
    mem_b_min_ext = 127;  // INT8_MAX
    int8_t min_ext_val_b = -128; // INT8_MIN

    __asm__ volatile (
        "amomin.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (min_ext_val_b), "r" (&mem_b_min_ext)
        : "memory"
    );

    if (original_val == 127 && mem_b_min_ext == -128) {
        printf("\nAMO_MIN.B (DISCORDANT EXTREMES): PASSED\n");
    } else {
        printf("\nAMO_MIN.B (DISCORDANT EXTREMES): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMAX.H (Zero Crossing) ---
    mem_h_max_cross = -1;
    int16_t max_zero_val_h = 0;

    __asm__ volatile (
        "amomax.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (max_zero_val_h), "r" (&mem_h_max_cross)
        : "memory"
    );

    if (original_val == -1 && mem_h_max_cross == 0) {
        printf("\nAMO_MAX.H (ZERO CROSSING): PASSED\n");
    } else {
        printf("\nAMO_MAX.H (ZERO CROSSING): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMIN.H (Zero Crossing) ---
    mem_h_min_cross = 0;
    int16_t min_zero_val_h = -1;

    __asm__ volatile (
        "amomin.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (min_zero_val_h), "r" (&mem_h_min_cross)
        : "memory"
    );

    if (original_val == 0 && mem_h_min_cross == -1) {
        printf("\nAMO_MIN.H (ZERO CROSSING): PASSED\n");
    } else {
        printf("\nAMO_MIN.H (ZERO CROSSING): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMIN.H (Discordant Extremes) ---
    mem_h_min_ext = 32767;  // INT16_MAX
    int16_t min_ext_val_h = -32768; // INT16_MIN

    __asm__ volatile (
        "amomin.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (min_ext_val_h), "r" (&mem_h_min_ext)
        : "memory"
    );

    if (original_val == 32767 && mem_h_min_ext == -32768) {
        printf("\nAMO_MIN.H (DISCORDANT EXTREMES): PASSED\n");
    } else {
        printf("\nAMO_MIN.H (DISCORDANT EXTREMES): FAILED\n");
        test_failed = 1;
    }

    // ==========================================
    // UNSIGNED COMPARISON LIMITS (AMOMAXU.[B|H], AMOMINU.[B|H])
    // ==========================================

    // --- AMOMAXU.B (Polarity Inversion) ---
    // 0x80 is INT8_MIN (negative signed), but in unsigned it is greater than 0x7F
    mem_b_maxu_pol = 0x7FU;
    uint8_t maxu_pol_val_b = 0x80U;

    __asm__ volatile (
        "amomaxu.b %0, %1, (%2)"
        : "=&r" (original_val_unsigned)
        : "r" (maxu_pol_val_b), "r" (&mem_b_maxu_pol)
        : "memory"
    );

    if (original_val_unsigned == 0x7FU && mem_b_maxu_pol == 0x80U) {
        printf("\nAMO_MAXU.B (POLARITY INVERSION): PASSED\n");
    } else {
        printf("\nAMO_MAXU.B (POLARITY INVERSION): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMINU.B (Polarity Inversion) ---
    // Note: per RISC-V Zabha spec, the original 8-bit value loaded from memory is sign-extended to 32 bits in rd (0x80 -> 0xFFFFFF80)
    mem_b_minu_pol = 0x80U;
    uint8_t minu_pol_val_b = 0x7FU;

    __asm__ volatile (
        "amominu.b %0, %1, (%2)"
        : "=&r" (original_val_unsigned)
        : "r" (minu_pol_val_b), "r" (&mem_b_minu_pol)
        : "memory"
    );

    if (original_val_unsigned == 0xFFFFFF80U && mem_b_minu_pol == 0x7FU) {
        printf("\nAMO_MINU.B (POLARITY INVERSION): PASSED\n");
    } else {
        printf("\nAMO_MINU.B (POLARITY INVERSION): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMAXU.H (Polarity Inversion) ---
    // 0x8000 is INT16_MIN (negative signed), but in unsigned it is greater than 0x7FFF
    mem_h_maxu_pol = 0x7FFFU;
    uint16_t maxu_pol_val_h = 0x8000U;

    __asm__ volatile (
        "amomaxu.h %0, %1, (%2)"
        : "=&r" (original_val_unsigned)
        : "r" (maxu_pol_val_h), "r" (&mem_h_maxu_pol)
        : "memory"
    );

    if (original_val_unsigned == 0x7FFFU && mem_h_maxu_pol == 0x8000U) {
        printf("\nAMO_MAXU.H (POLARITY INVERSION): PASSED\n");
    } else {
        printf("\nAMO_MAXU.H (POLARITY INVERSION): FAILED\n");
        test_failed = 1;
    }

    // --- AMOMINU.H (Polarity Inversion) ---
    // Note: per RISC-V Zabha spec, the original 16-bit value loaded from memory is sign-extended to 32 bits in rd (0x8000 -> 0xFFFF8000)
    mem_h_minu_pol = 0x8000U;
    uint16_t minu_pol_val_h = 0x7FFFU;

    __asm__ volatile (
        "amominu.h %0, %1, (%2)"
        : "=&r" (original_val_unsigned)
        : "r" (minu_pol_val_h), "r" (&mem_h_minu_pol)
        : "memory"
    );

    if (original_val_unsigned == 0xFFFF8000U && mem_h_minu_pol == 0x7FFFU) {
        printf("\nAMO_MINU.H (POLARITY INVERSION): PASSED\n");
    } else {
        printf("\nAMO_MINU.H (POLARITY INVERSION): FAILED\n");
        test_failed = 1;
    }

    // ==========================================
    // SWAP INTEGRITY (AMOSWAP.[B|H])
    // ==========================================

    // --- AMOSWAP.B (Limit Pattern) ---
    // swap between all zeros and all ones
    mem_b_swap_ext = 0x00;
    int8_t swap_lim_val_b = (int8_t)0xFF;

    __asm__ volatile (
        "amoswap.b %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (swap_lim_val_b), "r" (&mem_b_swap_ext)
        : "memory"
    );

    if (original_val == 0x00 && mem_b_swap_ext == (int8_t)0xFF) {
        printf("\nAMO_SWAP.B (LIMIT PATTERN): PASSED\n");
    } else {
        printf("\nAMO_SWAP.B (LIMIT PATTERN): FAILED\n");
        test_failed = 1;
    }

    // --- AMOSWAP.H (Limit Pattern) ---
    // swap between all zeros and all ones
    mem_h_swap_ext = 0x0000;
    int16_t swap_lim_val_h = (int16_t)0xFFFF;

    __asm__ volatile (
        "amoswap.h %0, %1, (%2)"
        : "=&r" (original_val)
        : "r" (swap_lim_val_h), "r" (&mem_h_swap_ext)
        : "memory"
    );

    if (original_val == 0x0000 && mem_h_swap_ext == (int16_t)0xFFFF) {
        printf("\nAMO_SWAP.H (LIMIT PATTERN): PASSED\n");
    } else {
        printf("\nAMO_SWAP.H (LIMIT PATTERN): FAILED\n");
        test_failed = 1;
    }

    ////////////////////////////////////
    //                                //
    //  REGISTER-SPECIFIC EDGE CASES  //
    //                                //
    ////////////////////////////////////

    printf("\n===== REGISTER-SPECIFIC EDGE CASES =====\n");

    // ==========================================
    // DESTINATION IN REG 0 (rd = x0)
    // ==========================================

    // --- AMOADD.B (RD = X0) ---
    mem_b_rd_x0 = 10;
    int8_t add_val_x0_b = 5;

    // using hardcoded 'zero' (x0) as destination,
    // the operation must happen in memory, but the original value gets discarded
    __asm__ volatile (
        "amoadd.b zero, %0, (%1)"
        :
        : "r" (add_val_x0_b), "r" (&mem_b_rd_x0)
        : "memory"
    );

    if (mem_b_rd_x0 == 15) {
        printf("\nAMO_ADD.B (RD = X0): PASSED\n");
    } else {
        printf("\nAMO_ADD.B (RD = X0): FAILED\n");
        printf("Expected: memory_data=15\n");
        printf("Actual:   memory_data=%ld\n", (long)mem_b_rd_x0);
        test_failed = 1;
    }

    // --- AMOADD.H (RD = X0) ---
    mem_h_rd_x0 = 10;
    int16_t add_val_x0_h = 5;

    __asm__ volatile (
        "amoadd.h zero, %0, (%1)"
        :
        : "r" (add_val_x0_h), "r" (&mem_h_rd_x0)
        : "memory"
    );

    if (mem_h_rd_x0 == 15) {
        printf("\nAMO_ADD.H (RD = X0): PASSED\n");
    } else {
        printf("\nAMO_ADD.H (RD = X0): FAILED\n");
        printf("Expected: memory_data=15\n");
        printf("Actual:   memory_data=%ld\n", (long)mem_h_rd_x0);
        test_failed = 1;
    }

    // ==========================================
    // OPERAND FROM REG 0 (rs2 = x0)
    // ==========================================

    // --- AMOADD.B (RS2 = X0) ---
    mem_b_rs2_x0 = 42;
    original_val = 0;

    // using hardcoded 'zero' (x0) as rs2:
    // equivalent to an atomic read: memory unchanged (+0), 'rd' captures 42
    __asm__ volatile (
        "amoadd.b %0, zero, (%1)"
        : "=r" (original_val)
        : "r" (&mem_b_rs2_x0)
        : "memory"
    );

    if (original_val == 42 && mem_b_rs2_x0 == 42) {
        printf("\nAMO_ADD.B (RS2 = X0): PASSED\n");
    } else {
        printf("\nAMO_ADD.B (RS2 = X0): FAILED\n");
        printf("Expected: original_val=42, memory_data=42\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_b_rs2_x0);
        test_failed = 1;
    }

    // --- AMOADD.H (RS2 = X0) ---
    mem_h_rs2_x0 = 42;
    original_val = 0;

    __asm__ volatile (
        "amoadd.h %0, zero, (%1)"
        : "=r" (original_val)
        : "r" (&mem_h_rs2_x0)
        : "memory"
    );

    if (original_val == 42 && mem_h_rs2_x0 == 42) {
        printf("\nAMO_ADD.H (RS2 = X0): PASSED\n");
    } else {
        printf("\nAMO_ADD.H (RS2 = X0): FAILED\n");
        printf("Expected: original_val=42, memory_data=42\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)original_val, (long)mem_h_rs2_x0);
        test_failed = 1;
    }

    // ==========================================
    // DESTINATION-OPERAND ALIASING (rd == rs2)
    // ==========================================

    // --- AMOADD.B (RD == RS2) ---
    mem_b_rd_rs2 = 100;
    int32_t shared_rd_rs2_b = 25; // is both 'rs2' on input and 'rd' on output

    // '%0' used two times, forces GCC to assign the same physical register
    __asm__ volatile (
        "amoadd.b %0, %0, (%1)"
        : "+r" (shared_rd_rs2_b)
        : "r" (&mem_b_rd_rs2)
        : "memory"
    );

    if (shared_rd_rs2_b == 100 && mem_b_rd_rs2 == 125) {
        printf("\nAMO_ADD.B (RD == RS2): PASSED\n");
    } else {
        printf("\nAMO_ADD.B (RD == RS2): FAILED\n");
        printf("Expected: original_val=100, memory_data=125\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)shared_rd_rs2_b, (long)mem_b_rd_rs2);
        test_failed = 1;
    }

    // --- AMOADD.H (RD == RS2) ---
    mem_h_rd_rs2 = 100;
    int32_t shared_rd_rs2_h = 25; // is both 'rs2' on input and 'rd' on output

    __asm__ volatile (
        "amoadd.h %0, %0, (%1)"
        : "+r" (shared_rd_rs2_h)
        : "r" (&mem_h_rd_rs2)
        : "memory"
    );

    if (shared_rd_rs2_h == 100 && mem_h_rd_rs2 == 125) {
        printf("\nAMO_ADD.H (RD == RS2): PASSED\n");
    } else {
        printf("\nAMO_ADD.H (RD == RS2): FAILED\n");
        printf("Expected: original_val=100, memory_data=125\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)shared_rd_rs2_h, (long)mem_h_rd_rs2);
        test_failed = 1;
    }

    // ==========================================
    // DESTINATION-ADDRESS ALIASING (rd == rs1)
    // ==========================================

    // --- AMOADD.B (RD == RS1) ---
    mem_b_rd_rs1 = 50;
    int8_t *shared_rd_rs1_b = (int8_t *)&mem_b_rd_rs1; // is both pointer 'rs1' and 'rd'
    int8_t val_rs2_b = 25;

    __asm__ volatile (
        "amoadd.b %0, %1, (%0)"
        : "+r" (shared_rd_rs1_b)
        : "r" (val_rs2_b)
        : "memory"
    );

    // pointer register gets overwritten, making a cast to check it
    if ((int32_t)shared_rd_rs1_b == 50 && mem_b_rd_rs1 == 75) {
        printf("\nAMO_ADD.B (RD == RS1): PASSED\n");
    } else {
        printf("\nAMO_ADD.B (RD == RS1): FAILED\n");
        printf("Expected: original_val=50, memory_data=75\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)shared_rd_rs1_b, (long)mem_b_rd_rs1);
        test_failed = 1;
    }

    // --- AMOADD.H (RD == RS1) ---
    mem_h_rd_rs1 = 200;
    int16_t *shared_rd_rs1_h = (int16_t *)&mem_h_rd_rs1; // is both pointer 'rs1' and 'rd'
    int16_t val_rs2_h = 50;

    __asm__ volatile (
        "amoadd.h %0, %1, (%0)"
        : "+r" (shared_rd_rs1_h)
        : "r" (val_rs2_h)
        : "memory"
    );

    if ((int32_t)shared_rd_rs1_h == 200 && mem_h_rd_rs1 == 250) {
        printf("\nAMO_ADD.H (RD == RS1): PASSED\n");
    } else {
        printf("\nAMO_ADD.H (RD == RS1): FAILED\n");
        printf("Expected: original_val=200, memory_data=250\n");
        printf("Actual:   original_val=%ld, memory_data=%ld\n", (long)shared_rd_rs1_h, (long)mem_h_rd_rs1);
        test_failed = 1;
    }

    // ==========================================
    // TOTAL ALIASING (rd == rs1 == rs2)
    // ==========================================

    // --- AMOSWAP.B (RD == RS1 == RS2) ---
    mem_b_all_alias = 99;
    int8_t *shared_all_b = (int8_t *)&mem_b_all_alias;
    int8_t expected_byte_addr = (int8_t)((uintptr_t)&mem_b_all_alias & 0xFFU);

    // single register for everything:
    // the lowest byte of the memory address itself becomes the data written to memory,
    // and the original byte value in memory is loaded into the shared register
    __asm__ volatile (
        "amoswap.b %0, %0, (%0)"
        : "+r" (shared_all_b)
        :
        : "memory"
    );

    if ((int32_t)shared_all_b == 99 && mem_b_all_alias == expected_byte_addr) {
        printf("\nAMO_SWAP.B (RD == RS1 == RS2): PASSED\n");
    } else {
        printf("\nAMO_SWAP.B (RD == RS1 == RS2): FAILED\n");
        printf("Expected: original_val=99, memory_data=0x%02X\n", (uint8_t)expected_byte_addr);
        printf("Actual:   original_val=%ld, memory_data=0x%02X\n", (long)shared_all_b, (uint8_t)mem_b_all_alias);
        test_failed = 1;
    }

    // --- AMOSWAP.H (RD == RS1 == RS2) ---
    mem_h_all_alias = 999;
    int16_t *shared_all_h = (int16_t *)&mem_h_all_alias;
    int16_t expected_half_addr = (int16_t)((uintptr_t)&mem_h_all_alias & 0xFFFFU);

    // single register for everything:
    // the lowest halfword of the memory address itself becomes the data written to memory,
    // and the original halfword value in memory is loaded into the shared register
    __asm__ volatile (
        "amoswap.h %0, %0, (%0)"
        : "+r" (shared_all_h)
        :
        : "memory"
    );

    if ((int32_t)shared_all_h == 999 && mem_h_all_alias == expected_half_addr) {
        printf("\nAMO_SWAP.H (RD == RS1 == RS2): PASSED\n");
    } else {
        printf("\nAMO_SWAP.H (RD == RS1 == RS2): FAILED\n");
        printf("Expected: original_val=999, memory_data=0x%04X\n", (uint16_t)expected_half_addr);
        printf("Actual:   original_val=%ld, memory_data=0x%04X\n", (long)shared_all_h, (uint16_t)mem_h_all_alias);
        test_failed = 1;
    }

    ///////////////////////////
    //                       //
    //  FINAL RESULT REPORT  //
    //                       //
    ///////////////////////////
    
    printf("\n===== FINAL RESULT REPORT =====\n");

    if(test_failed) {
        printf("\nZABHA_INSTR_TEST: FAILED\n");
        return EXIT_FAILURE;
    } else {
        printf("\nZABHA_INSTR_TEST: PASSED\n");
        return EXIT_SUCCESS;
    }
}
