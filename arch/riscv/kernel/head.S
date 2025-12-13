/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2012 Regents of the University of California
 */

#include <asm.h>
#include <csr.h>

#define KERNEL_STACK		0xffffffc050500000
#define S_KERNEL_STACK  0xffffffc050600000
.extern main 

.section ".entry_function","ax"
ENTRY(_start)
  /* Mask all interrupts */
  csrw CSR_SIE, zero
  csrw CSR_SIP, zero

  li t0, SR_SUM
  csrs sstatus,t0
  /* TODO: [p1-task2] clear BSS for flat non-ELF images */

    // [p3-task3] smp 
    csrr t0 , CSR_MHARTID
    bnez t0, s_start 

/* clear BSS */

	la t0,__bss_start
	la t1,__BSS_END__
	li t2,0

L_clear_bss:
	bge t0,t1,L_clear_bss_done
	sb t2,0(t0)
	addi t0,t0,1
	j L_clear_bss

L_clear_bss_done:

/* set stack point */
la tp , pid0_pcb  
li sp,KERNEL_STACK

/* jump to main */
la a0,0
la a1,0
jal main

s_start:
    la tp , s_pid0_pcb
    li sp , S_KERNEL_STACK 
    
    la a0,0 
    la a1,0 
    jal main 

  /* TODO: [p1-task2] setup C environment */


loop:
  wfi
  j loop

END(_start)
