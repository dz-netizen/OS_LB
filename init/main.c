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
#include <sys/syscall.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>
#include <csr.h>
#include <type.h>
#define VERSION_BUF 50

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];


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

}

static void init_task_info(void)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first

    unsigned short task_num = *(unsigned short*)0x502001fa;
	unsigned int  info_phyaddr=*(unsigned int*)0x502001f2;
	unsigned int  info_size=*(unsigned int*)0x502001f6;
    unsigned short kernel_sectors = *(unsigned short*)0x502001fc;
    unsigned int app_info_block_id =info_phyaddr/512;  // app-info 起始块
    unsigned int num_blocks = NBYTES2SEC(info_phyaddr+info_size)-app_info_block_id;                          
	uint8_t buffer[num_blocks * SECTOR_SIZE];

    bios_sd_read((uint64_t)buffer, num_blocks, app_info_block_id);
    
	uint8_t *tmp = (uint8_t *)((uint64_t)buffer + info_phyaddr - app_info_block_id * SECTOR_SIZE);
    memcpy((uint8_t *)tasks, tmp, info_size);
    
	bios_putstr("tasks:\n");
    for (int i = 0; i < task_num; i++) {
        bios_putstr(tasks[i].taskname); 
    }	
}

/************************************************************/
static void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb)
{
     /* TODO: [p2-task3] initialization of registers on kernel stack
      * HINT: sp, ra, sepc, sstatus
      * NOTE: To run the task in user mode, you should set corresponding bits
      *     of sstatus(SPP, SPIE, etc.).
      */
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));


    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));

}

static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */


    /* TODO: [p2-task1] remember to initialize 'current_running' */

}

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.
}
/************************************************************/

int main(void)
{
    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");

    // Read CPU frequency (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);

    // Init lock mechanism o(´^｀)o
    init_locks();
    printk("> [INIT] Lock mechanism initialization succeeded.\n");

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's
    

    bios_putstr("Hello OS!\n\r");
    bios_putstr(buf);
	// [p1-task2]
/*	volatile int int_bios_getchar;
	while(1){
		int_bios_getchar=port_read_ch();
		while(int_bios_getchar==-1){
			int_bios_getchar=port_read_ch();
		}
		port_write_ch(int_bios_getchar);
	}
*/

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.
/*	
	//[p1-task3]
	while(1){
		volatile unsigned task_id=0;
		volatile unsigned legal_flag=1;
		volatile unsigned entry_addr;
		volatile int	  ch;
		
		while(1){
			ch=port_read_ch();
			while(ch==-1){
				ch=port_read_ch();
			}
			if(ch=='\n'||ch=='\r'){
				break;
			}
			if(ch>'9'||ch<'0'){
				legal_flag=0;
				bios_putstr("wrong input\n");
				break;
			}
			task_id=task_id*10+ch-'0';
		}
		 unsigned long task_num=*(unsigned short*)0x502001fa;
		if(legal_flag==1&&task_id>=task_num){
			legal_flag=0;
			bios_putstr("task id out of range\n");
		}
		if(legal_flag==1){
			bios_putstr("task begin\n");
			entry_addr=load_task_img(task_id);
			void (*entry_func)()=(void(*))entry_addr;
			(*entry_func)();
			bios_putstr("task end\n");
		}
	}
*/
while (1) {
    char taskname[32] = {0};      
    int idx = 0;
    int ch;

    bios_putstr("Enter task name: ");
    // read
    while (1) {
        ch = port_read_ch();
        while (ch == -1) {
            ch = port_read_ch();
        }

        if (ch == '\n' || ch == '\r') {
            taskname[idx] = '\n';
			taskname[idx+1]='\0';
            break;
        }

        if (idx < 31) {             // 防止溢出
            taskname[idx++] = (char)ch;
        }
    }
	bios_putstr(taskname);
    // load
    bios_putstr("task begin\n");
    uint64_t entry_addr = load_task_img(taskname);
	
    if (entry_addr != 0) {
        void (*entry_func)() = (void (*)())entry_addr;
        entry_func();          // 执行任务
    } else {
        bios_putstr("task not found\n");
    }

    bios_putstr("task end\n");
}

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        // If you do non-preemptive scheduling, it's used to surrender control
        do_scheduler();

        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi
        // enable_preempt();
        // asm volatile("wfi");
    }

    return 0;
}
