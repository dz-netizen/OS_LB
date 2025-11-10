#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack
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
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/

    // TODO: [p2-task1] Modify the current_running pointer.
    pcb_t* cur_pcb=current_running;
    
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
    
    
    // TODO: [p2-task1] switch_to current_running
    current_running=ready_pcb;
    switch_to(cur_pcb,ready_pcb);
    screen_move_cursor(current_running->cursor_x,current_running->cursor_y);
}
pcb_t * get_pcb_from_listnode(list_node_t* listnode){
    return (pcb_t*)((char*) listnode-16); 
}
void do_sleep(uint32_t sleep_time)
{
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running is blocked.
    current_running->status = TASK_BLOCKED;
    current_running->wakeup_time = get_ticks() + sleep_time * time_base;
    list_delete_task(&(current_running->list));
    list_add_task(&sleep_queue,&(current_running->list));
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
