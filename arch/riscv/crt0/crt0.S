#include <asm.h>
.extern main

.section ".entry_function","ax"
ENTRY(_start)

    /* TODO: [p1-task3] setup C runtime environment for the user program */
	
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




    /* TODO: [p1-task3] enter main function */
	
# addi	sp,sp,-8
#	sw		ra,0(sp)
	
	jal		main
	
#	lw		ra,0(sp)
	
#	addi	sp,sp,8

#	ret	
    /* TODO: [p1-task3] finish task and return to the kernel, replace this in p3-task2! */

    /************************************************************/
    /* TODO: [P3] call sys_exit */ 
    call sys_exit


    /* TODO: [p1-task3] enter main function */


    /* TODO: [p1-task3] finish task and return to the kernel, replace this in p3-task2! */

    /************************************************************/
    /* TODO: [P3] call sys_exit */
    /************************************************************/
// while(1) loop, unreachable here
loop:
    wfi
    j loop

END(_start)
