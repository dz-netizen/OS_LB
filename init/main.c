#include <common.h>
#include <asm.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/loader.h>
#include <type.h>
#define VERSION_BUF 50

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];

// Task info array
task_info_t tasks[TASK_MAXNUM];

static int bss_check(void)
{
    for (int i = 0; i < VERSION_BUF; ++i)
    {
        if (buf[i] != 0)
        {
            return 0;
        }
    }
    return 1;
}

static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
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
/* Do not touch this comment. Reserved for future projects. */
/************************************************************/

int main(void)
{
    // Check whether .bss section is set to zero
    int check = bss_check();

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Output 'Hello OS!', bss check result and OS version
    char output_str[] = "bss check: _ version: _\n\r";
    char output_val[2] = {0};
    int i, output_val_pos = 0;

    output_val[0] = check ? 't' : 'f';
    output_val[1] = version + '0';
    for (i = 0; i < sizeof(output_str); ++i)
    {
        buf[i] = output_str[i];
        if (buf[i] == '_')
        {
            buf[i] = output_val[output_val_pos++];
        }
    }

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
        asm volatile("wfi");
    }

    return 0;
}
