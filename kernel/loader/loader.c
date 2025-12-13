#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>
#include <os/mm.h>

uint64_t load_task_img(char * taskname,uintptr_t pgdir)
{
    int taskid = -1;
    unsigned short task_num = *(unsigned short*)0xffffffc0502001fa;

    for (int i = 0; i < task_num; i++) {
        if (strcmp(taskname, tasks[i].taskname) == 0) {
            taskid = i;
            break;
        }
    }

    if (taskid < 0) {
        return 0;
    }


    uint64_t offset_bytes = tasks[taskid].offset_bytes;
    uint64_t size_bytes   = tasks[taskid].size_bytes;

    uint64_t sector_id   = offset_bytes / SECTOR_SIZE;
    uint64_t num_sectors = NBYTES2SEC(size_bytes);

    bios_sd_read(TASK_MEM_BASE, num_sectors, sector_id);
    
    uint64_t user_va;
    uint64_t user_va_end = USER_ENTRYPOINT + size_bytes;

    uint64_t entryaddr = alloc_page_helper(USER_ENTRYPOINT,pgdir); 
    for(user_va = USER_ENTRYPOINT + PAGE_SIZE;user_va < user_va_end;user_va +=PAGE_SIZE){
        alloc_page_helper(user_va,pgdir);
    }
	
    uint64_t block_offset = offset_bytes % SECTOR_SIZE;
    memcpy((uint8_t *)(uint64_t)(entryaddr), 
           (uint8_t *)pa2kva((uint64_t)(TASK_MEM_BASE + block_offset)),
           size_bytes); 

    return USER_ENTRYPOINT;
}












