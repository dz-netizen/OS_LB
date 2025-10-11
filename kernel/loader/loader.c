#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

uint64_t load_task_img(int taskid)

{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */
	unsigned entrypoint	=	TASK_MEM_BASE	+	taskid*TASK_SIZE;
	unsigned block_id	=	(taskid+1)*15	+	1;
	bios_sd_read(entrypoint,15,block_id);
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

