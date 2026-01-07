#include <common.h>
#include <asm.h>
#include <asm/unistd.h>
#include <os/loader.h>
#include <os/irq.h>
#include <os/sched.h>
#include <os/lock.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/mm.h>
#include <os/time.h>
#include <os/smp.h> 
#include <os/ioremap.h>
#include <sys/syscall.h>
#include <screen.h>
#include <e1000.h>
#include <printk.h>
#include <assert.h>
#include <csr.h>
#include <type.h>
#include <os/net.h>
#include <plic.h>
#include <os/fs.h>

int version = 2; // version must between 0 and 9

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];

uint64_t image_end_sec; // 镜像结束的扇区

void cancel_tmp_map(){
    PTE *pgdir = (PTE *)pa2kva(PGDIR_PA);
    for (uint64_t va = 0x50000000lu; va < 0x51000000lu; va += 0x200000lu) {
        va &= VA_MASK;
        uint64_t vpn2 = va >> (NORMAL_PAGE_SHIFT + PPN_BITS*2);
        uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*1)) & ((1<<PPN_BITS)-1);

        PTE *pmd = (PTE *)pa2kva(get_pa(pgdir[vpn2]));
        // 表项置零
        pmd[vpn1] = 0;
    }
} 

static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
    jmptab[SD_WRITE]        = (long (*)())sd_write;
    jmptab[QEMU_LOGGING]    = (long (*)())qemu_logging;
    jmptab[SET_TIMER]       = (long (*)())set_timer;
    jmptab[READ_FDT]        = (long (*)())read_fdt;
    jmptab[MOVE_CURSOR]     = (long (*)())screen_move_cursor;
    jmptab[PRINT]           = (long (*)())printk;
    jmptab[YIELD]           = (long (*)())do_scheduler;
    jmptab[MUTEX_INIT]      = (long (*)())do_mutex_lock_init;
    jmptab[MUTEX_ACQ]       = (long (*)())do_mutex_lock_acquire;
    jmptab[MUTEX_RELEASE]   = (long (*)())do_mutex_lock_release;
    
    // TODO: [p2-task1] (S-core) initialize system call table.
    jmptab[WRITE]           = (long (*)())screen_write;
    jmptab[REFLUSH]         = (long (*)())screen_reflush;

    // TODO: [p2-task1] (S-core) initialize system call table.

}

static void init_task_info(void)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first

    unsigned short task_num = *(unsigned short*)0xffffffc0502001fa;
	unsigned int  info_phyaddr=*(unsigned int*)0xffffffc0502001f2;
	unsigned int  info_size=*(unsigned int*)0xffffffc0502001f6;
    unsigned short kernel_sectors = *(unsigned short*)0xffffffc0502001fc;
    unsigned int app_info_block_id =info_phyaddr/512;  // app-info 起始块
    unsigned int num_blocks = NBYTES2SEC(info_phyaddr+info_size)-app_info_block_id;                          
    uint8_t buffer[num_blocks * SECTOR_SIZE] __attribute__((aligned(16)));

    bios_sd_read((unsigned)kva2pa((uintptr_t)buffer), num_blocks, app_info_block_id);
    
	uint8_t *tmp = (uint8_t *)((uint64_t)buffer + info_phyaddr - app_info_block_id * SECTOR_SIZE);
    memcpy((uint8_t *)tasks, tmp, info_size);
    
	bios_putstr("tasks:\n");
    for (int i = 0; i < task_num; i++) {
        bios_putstr(tasks[i].taskname); 
    }	
}

/************************************************************/
void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb,int argc,char** argv)

{
     /* TODO: [p2-task3] initialization of registers on kernel stack
      * HINT: sp, ra, sepc, sstatus
      * NOTE: To run the task in user mode, you should set corresponding bits
      *     of sstatus(SPP, SPIE, etc.).
      */
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));
    pt_regs->regs[1] = (reg_t) entry_point;
    pt_regs->regs[2] = user_stack;
    pt_regs->regs[4] = (reg_t) pcb;
    pt_regs->sstatus = SR_SPIE| SR_SUM; // 0x00000020
    pt_regs->sepc    = (reg_t) entry_point;
    pt_regs->regs[10] = (reg_t) argc;   // a0
    pt_regs->regs[11] = (reg_t) argv;   // a1


    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));
	
	//initialize callee saved register
	for(int i=0;i<14;i++){
		pt_switchto->regs[i]=0;
	}


	pcb->kernel_sp=(reg_t) pt_switchto;
	
    //set up a fake scene
	pt_switchto->regs[0]=(reg_t) ret_from_exception;	// return address
	pt_switchto->regs[1]=(reg_t) pcb->kernel_sp;    // stack pointer

}

static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */
   
    pid0_pcb.status = TASK_RUNNING;
    pid0_pcb.list.prev = NULL;
    pid0_pcb.list.next = NULL;
    s_pid0_pcb.status = TASK_READY;
    s_pid0_pcb.list.prev = NULL;
    s_pid0_pcb.list.next = NULL;

    // init_pcb_stack(pid0_pcb.kernel_sp, pid0_pcb.user_sp, (uint64_t)ret_from_exception, &pid0_pcb);
    for(int i=0;i<NUM_MAX_TASK;i++){
        pcb[i].status = TASK_EXITED;  
    }
    /* unsigned short task_num = *(unsigned short*)0x502001fa;
    for(int i=0;i<NUM_MAX_TASK&&i<task_num;i++){

        pcb[i].pid=i+1;
		    pcb[i].kernel_sp = allocKernelPage(1)+PAGE_SIZE;
        pcb[i].user_sp   = allocUserPage(1)+PAGE_SIZE;
        pcb[i].status    = TASK_READY;
        pcb[i].cursor_x  =0;
        pcb[i].cursor_y  =0;
        pcb[i].wakeup_time=0; 

        uint64_t entry_addr = load_task_img(tasks[i].taskname);
        init_pcb_stack(pcb[i].kernel_sp,pcb[i].user_sp,entry_addr,pcb+i);
        
        list_add_task(&ready_queue,&(pcb[i].list));

	} */ 

    /* TODO: [p2-task1] remember to initialize 'current_running' */
    current_running[0] = &pid0_pcb;
    current_running[1] = &s_pid0_pcb;
    


    /* TODO: [p2-task1] remember to initialize 'current_running' */

}

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.
    syscall[SYSCALL_SLEEP]             = (long (*)())do_sleep;
    syscall[SYSCALL_YIELD]             = (long (*)())do_scheduler;
    syscall[SYSCALL_WRITE]             = (long (*)())screen_write;
    syscall[SYSCALL_CURSOR]            = (long (*)())screen_move_cursor;
    syscall[SYSCALL_REFLUSH]           = (long (*)())screen_reflush;
    syscall[SYSCALL_GET_TIMEBASE]      = (long (*)())get_time_base;
    syscall[SYSCALL_GET_TICK]          = (long (*)())get_ticks;
    syscall[SYSCALL_LOCK_INIT]         = (long (*)())do_mutex_lock_init;
    syscall[SYSCALL_LOCK_ACQ]          = (long (*)())do_mutex_lock_acquire;
    syscall[SYSCALL_LOCK_RELEASE]      = (long (*)())do_mutex_lock_release;
    syscall[SYSCALL_GETPID]         = (long (*)())do_getpid;
    syscall[SYSCALL_KILL]           = (long (*)())do_kill;
    syscall[SYSCALL_PS]             = (long (*)())do_ps;
    syscall[SYSCALL_WAITPID]        = (long (*)())do_waitpid;
    syscall[SYSCALL_EXEC]           = (long (*)())do_exec;
    syscall[SYSCALL_EXIT]           = (long (*)())do_exit;
    syscall[SYSCALL_READCH]         = (long (*)())bios_getchar;
    syscall[SYSCALL_CLEAR]          = (long (*)())screen_clear;
    syscall[SYSCALL_WRITECH]          = (long (*)())screen_write_ch;

    syscall[SYSCALL_BARR_INIT]        =  (long (*)())do_barrier_init;
    syscall[SYSCALL_BARR_WAIT]        =  (long (*)())do_barrier_wait;
    syscall[SYSCALL_BARR_DESTROY]     =  (long (*)())do_barrier_destroy;  

    syscall[SYSCALL_COND_INIT]       =  (long (*)())do_condition_init;
    syscall[SYSCALL_COND_WAIT]       =  (long (*)())do_condition_wait;
    syscall[SYSCALL_COND_SIGNAL]     =  (long (*)())do_condition_signal;
    syscall[SYSCALL_COND_BROADCAST]  =  (long (*)())do_condition_broadcast;
    syscall[SYSCALL_COND_DESTROY]    =  (long (*)())do_condition_destroy; 

    syscall[SYSCALL_MBOX_OPEN]       =  (long (*)())do_mbox_open;
    syscall[SYSCALL_MBOX_CLOSE]      =  (long (*)())do_mbox_close;
    syscall[SYSCALL_MBOX_SEND]       =  (long (*)())do_mbox_send;
    syscall[SYSCALL_MBOX_RECV]       =  (long (*)())do_mbox_recv;

    syscall[SYSCALL_NET_SEND]        =  (long (*)())do_net_send;
    syscall[SYSCALL_NET_RECV]        =  (long (*)())do_net_recv;  
    
    syscall[SYSCALL_FS_MKFS]         =  (long (*)())do_mkfs;
    syscall[SYSCALL_FS_STATFS]       =  (long (*)())do_statfs;
    syscall[SYSCALL_FS_CD]          =  (long (*)())do_cd;
    syscall[SYSCALL_FS_MKDIR]       =  (long (*)())do_mkdir;
    syscall[SYSCALL_FS_RMDIR]       =  (long (*)())do_rmdir;
    syscall[SYSCALL_FS_LS]          =  (long (*)())do_ls;
    syscall[SYSCALL_FS_TOUCH]       =  (long (*)())do_touch;
    syscall[SYSCALL_FS_CAT]         =  (long (*)())do_cat;
    syscall[SYSCALL_FS_OPEN]        =  (long (*)())do_open;
    syscall[SYSCALL_FS_READ]        =  (long (*)())do_read;
    syscall[SYSCALL_FS_WRITE]       =  (long (*)())do_write;
    syscall[SYSCALL_FS_CLOSE]       =  (long (*)())do_close;
    syscall[SYSCALL_FS_LN]          =  (long (*)())do_ln;
    syscall[SYSCALL_FS_RM]          =  (long (*)())do_rm;
    syscall[SYSCALL_FS_LSEEK]      =  (long (*)())do_lseek;
}
/************************************************************/

static void kernel_brake(void)
{
    disable_interrupt();
    while (1)
        __asm__ volatile("wfi");
}

int main(void)
{
    int cur_cpu_id = get_current_cpu_id();
if(cur_cpu_id == 0){
    smp_init();
    lock_kernel();

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();
    
    image_end_sec =(uint64_t)*(unsigned*) 0xffffffc0502001e0;
    
    init_uva_alloc();

    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk(">> [INIT] PCB initialization succeeded.\n");

    // Read Flatten Device Tree (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);
    //从中读取e1000=MAC内部寄存器起始地址
    e1000 = (volatile uint8_t *)bios_read_fdt(ETHERNET_ADDR); 
    uint64_t plic_addr = bios_read_fdt(PLIC_ADDR);
    uint32_t nr_irqs = (uint32_t)bios_read_fdt(NR_IRQS);
    printk("> [INIT] e1000: %lx, plic_addr: %lx, nr_irqs: %lx.\n", e1000, plic_addr, nr_irqs);

    // IOremap
    plic_addr = (uintptr_t)ioremap((uint64_t)plic_addr, 0x4000 * NORMAL_PAGE_SIZE);
    e1000 = (uint8_t *)ioremap((uint64_t)e1000, 8 * NORMAL_PAGE_SIZE);
    printk("> [INIT] IOremap initialization succeeded.\n");

    // Init lock mechanism o(´^｀)o
    init_locks();
    printk("> [INIT] Lock mechanism initialization succeeded.\n");
    
    // Init barriers
    init_barriers();
    printk("> [INIT] Barrier mechanism initialization succeeded\n");
    
    // Init do_conditions 
    init_conditions();
    printk("> [INIT] Conditions mechanism initialization succeeded \n");
    
    // Init mailbox 
    init_mbox();
    printk("> [INIT] Mailbox mechanism initialization succeeded.\n");   

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // // Init plic so external interrupts (e.g. E1000) are delivered
    plic_init(plic_addr, nr_irqs);
    printk("> [INIT] PLIC initialized successfully. addr = 0x%lx, nr_irqs=0x%x\n", plic_addr, nr_irqs);

    // Init network device
    e1000_init();
    printk("> [INIT] E1000 device initialized successfully.\n");

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");
    
//    enable_preempt();
    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's
    
//    bios_set_timer(get_ticks()+TIMER_INTERVAL);

    unlock_kernel();
    wakeup_other_hart(NULL);
    
    lock_kernel();
    cpu_id = 0;

    // cancel temple map 
    cancel_tmp_map();

    do_mkfs(0);

    do_exec("shell", 0, NULL);

}
    else{
        lock_kernel();
        cpu_id = 1;
        current_running[cpu_id]->status = TASK_RUNNING;
    }
    
    setup_exception();


    bios_set_timer(get_ticks()+TIMER_INTERVAL);
     if(cpu_id == 0)
        printk("> [INIT] CPU 0 initialization succeeded.\n");
    else 
        printk("> [INIT] CPU 1 initialization succeeded.\n");
     unlock_kernel();  

    /*
     * Just start kernel with VM and print this string
     * in the first part of task 1 of project 4.
     * NOTE: if you use SMP, then every CPU core should call
     *  `kernel_brake()` to stop executing!
     */
    printk("> [INIT] CPU #%u has entered kernel with VM!\n",
        (unsigned int)get_current_cpu_id());
    // TODO: [p4-task1 cont.] remove the brake and continue to start user processes.
    // kernel_brake();

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's
    


    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        // If you do non-preemptive scheduling, it's used to surrender control
        // do_scheduler();

        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        enable_preempt();
        asm volatile("wfi");

    }

    return 0;
}
