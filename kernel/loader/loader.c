#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>
uint64_t load_task_img(char * taskname)

{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */
/* [p1-task3]
	unsigned long task_num=*(unsigned short*)0x502001fa;

	unsigned entrypoint	=	TASK_MEM_BASE	+	taskid*TASK_SIZE;
	unsigned block_id	=	(taskid+1)*15	+	1;
	bios_sd_read(entrypoint,15,block_id);
	return entrypoint;
*/

   int taskid = -1;
    unsigned short task_num = *(unsigned short*)0x502001fa;

    for (int i = 0; i < task_num; i++) {
        if (strcmp(taskname, tasks[i].taskname) == 0) {
            taskid = i;
            break;
        }
    }

    if (taskid < 0) {
        return 0;
    }

    uintptr_t entrypoint = TASK_MEM_BASE + taskid * TASK_SIZE;

    uint64_t offset_bytes = tasks[taskid].offset_bytes;
    uint64_t size_bytes   = tasks[taskid].size_bytes;

    uint32_t sector_id   = offset_bytes / SECTOR_SIZE;
    uint32_t num_sectors = NBYTES2SEC(size_bytes);

    bios_sd_read(entrypoint, num_sectors, sector_id);
	
	uint32_t block_offset = offset_bytes % SECTOR_SIZE;
    if (block_offset != 0) {
		for (uint64_t i = 0; i < size_bytes; i++) {
			*((char*)(entrypoint + i)) = *((char*)(entrypoint + i + block_offset));	
		}
	}
    return entrypoint;
/*
uintptr_t 
bios_sd_read(
	unsigned mem_address, 
	unsigned num_of_blocks,
	unsigned block_id
);
*/
	
}

