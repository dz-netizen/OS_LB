#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>
#include <os/string.h> 
#include <os/loader.h>
#include <os/task.h>
#include <os/irq.h>
#include <os/net.h>

#define ALIGN_DOWN(x,n) ((x) & ~((n) - 1))

pcb_t *current_running[2];

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack,
    .pgdir = 0xffffffc051000000
};

const ptr_t s_pid0_stack = INIT_KERNEL_STACK + 2*PAGE_SIZE;
pcb_t s_pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)s_pid0_stack,
    .user_sp = (ptr_t)s_pid0_stack,
    .pgdir   = 0xffffffc051000000
};



LIST_HEAD(ready_queue);
LIST_HEAD(sleep_queue);

/* global process id */
pid_t process_id = 1;

pcb_t * get_pcb_from_listnode(list_node_t* listnode);

void do_scheduler(void)
{
    // TODO: [p2-task3] Check sleep queue to wake up PCBs
     check_sleeping();
    /************************************************************/
    // [p5-task3] Check send/recv queue to unblock PCBs
    // net_check_queues();
    /************************************************************/

    // TODO: [p2-task1] Modify the current_running[cpu_id] pointer.
    pcb_t* cur_pcb=current_running[cpu_id];
    
    if(&ready_queue==ready_queue.prev){
       return ; 
    }
    
    list_node_t * ready_list=ready_queue.prev;


    pcb_t* ready_pcb=get_pcb_from_listnode(ready_list);

    list_delete_task(ready_list);
    
    ready_pcb->status=TASK_RUNNING;

    if(cur_pcb->pid!=0&&cur_pcb->status==TASK_RUNNING){
        cur_pcb->status=TASK_READY;
        list_add_task(&ready_queue,&(cur_pcb->list));
    }
    
    
    // TODO: [p2-task1] switch_to current_running[cpu_id]
    current_running[cpu_id]=ready_pcb;

    set_satp(SATP_MODE_SV39, 
             current_running[cpu_id]->pid,
             kva2pa(current_running[cpu_id]->pgdir) >> NORMAL_PAGE_SHIFT);
    local_flush_tlb_all();

    switch_to(cur_pcb,ready_pcb);
    screen_move_cursor(current_running[cpu_id]->cursor_x,current_running[cpu_id]->cursor_y);
}
pcb_t * get_pcb_from_listnode(list_node_t* listnode){
    return (pcb_t*)((char*) listnode-32); 
}

void do_sleep(uint32_t sleep_time)
{
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running[cpu_id]
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running[cpu_id] is blocked.
    current_running[cpu_id]->status = TASK_BLOCKED;
    current_running[cpu_id]->wakeup_time = get_ticks() + sleep_time*TIMER_INTERVAL;
    list_delete_task(&(current_running[cpu_id]->list));
    list_add_task(&sleep_queue,&(current_running[cpu_id]->list));
    do_scheduler();
    
}

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue
    list_delete_task(pcb_node);
    pcb_t* pcb_tmp=get_pcb_from_listnode(pcb_node);
    pcb_tmp->status=TASK_BLOCKED;
    list_add_task(queue,pcb_node);
    do_scheduler();
}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    list_delete_task(pcb_node);
    pcb_t* pcb_tmp=get_pcb_from_listnode(pcb_node);
    pcb_tmp->status=TASK_READY;
    list_add_task(&ready_queue,pcb_node);
}
void do_set_sche_workload(int remain_length){
    ;
}

int search_free_pcb(){
    for(int i = 0;i < NUM_MAX_TASK;i++){
        if(pcb[i].status == TASK_EXITED){
            return i;
        }
    }
    return -1;
}

void release_wait_process(pcb_t* pcb){
    list_node_t *cur_list,*next_list;
    cur_list = pcb->wait_list.next;
    while(cur_list!=&(pcb->wait_list)){
        next_list = cur_list->next;
        do_unblock(cur_list);
        cur_list = next_list;
    }
}

void release_lock(pcb_t* pcb){
    for(int i=0;i<LOCK_NUM;i++){
        if(mlocks[i].pid == pcb->pid){
            do_mutex_lock_release(i);
        }
    }
}

void release_pcb(pcb_t* pcb){
    if(pcb->pid!=current_running[cpu_id]->pid){
        list_delete_task(&(pcb->list));
    }

    release_wait_process(pcb);

    release_lock(pcb);
    
}

pid_t do_exec(char* name , int argc,char ** argv){
    
    // unsigned short task_num = *(unsigned short*)0x502001fa;
    int index;
    index = search_free_pcb();
    if(index == -1 ) return 0;

    uintptr_t pgdir = allocPage(1);
    *(uint64_t*) pgdir = 0;
    clear_pgdir(pgdir);
    share_pgtable(pgdir,pa2kva(PGDIR_PA));


    uint64_t entry_point;
    entry_point = load_task_img(name,pgdir);
    if(entry_point == 0) return 0;
    
    pcb[index].pid= process_id;
    pcb[index].kernel_sp = (reg_t)(allocPage(1)+PAGE_SIZE);
    pcb[index].user_sp   = (reg_t)(USER_STACK_ADDR + PAGE_SIZE);
    pcb[index].status    = TASK_READY;
    pcb[index].cursor_x  =0;
    pcb[index].cursor_y  =0;
    pcb[index].wakeup_time=0; 
    pcb[index].list.prev = pcb[index].list.next = NULL;
    pcb[index].wait_list.prev = pcb[index].wait_list.next = &pcb[index].wait_list;
    pcb[index].pgdir = pgdir;

    // argc,argv
    uint64_t user_sp = alloc_page_helper(USER_STACK_ADDR,pgdir)+PAGE_SIZE;
    uint64_t user_sp_ptr = user_sp;

    user_sp = user_sp - argc * sizeof(char *);
    char** argv_ptr =(char**) user_sp;

    for(int i = argc -1;i >=0;i--){
        user_sp = user_sp - strlen(argv[i]) - 1; // '\0'
        argv_ptr[i] = (char*)(pcb[index].user_sp - (user_sp_ptr - user_sp));
        strcpy((char*)user_sp,argv[i]);
    }

    //padding
    user_sp = ALIGN_DOWN(user_sp,128);
    
    argv_ptr = (char**)(pcb[index].user_sp - sizeof(char*) * argc);
   
    pcb[index].user_sp -= (user_sp_ptr - user_sp);
    //initialize kernel stack 
    init_pcb_stack(pcb[index].kernel_sp,pcb[index].user_sp,entry_point,&pcb[index],argc,argv_ptr);
    //add to ready queue 
    list_add_task(&ready_queue,&(pcb[index].list)); 
    process_id ++;
    return pcb[index].pid;
}

int do_kill(pid_t pid){
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pid == pcb[i].pid && pcb[i].status!= TASK_EXITED){
            pcb[i].status = TASK_EXITED;
            release_pcb(&pcb[i]);
            return 1;
        }
    } 
    return 0;
}

void do_exit(void){
    current_running[cpu_id]->status = TASK_EXITED;
    
    set_satp(SATP_MODE_SV39, 0, PGDIR_PA >> NORMAL_PAGE_SHIFT);
    local_flush_tlb_all();

    release_pcb(current_running[cpu_id]);
    do_scheduler();
}

int do_waitpid(pid_t pid){
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].pid!=pid) continue;

        if(pcb[i].status==TASK_EXITED) return 0;

        do_block(&(current_running[cpu_id]->list),&(pcb[i].wait_list));
        do_scheduler();
        return 1;
        }
    return 0;
}
pid_t do_getpid(){
    return current_running[cpu_id]->pid;
}
void do_ps(){
    static char *stats_table[3] = {"BLOCKED","RUNNING","READY"};
    screen_write ("\n[Process Table]:\n");
    for(int i=0;i<NUM_MAX_TASK;i++){
        if(pcb[i].status!=TASK_EXITED){
            printk("[%d] PID : %d STATUS : %s \n",i,pcb[i].pid,stats_table[pcb[i].status]);
        }
    }
}
