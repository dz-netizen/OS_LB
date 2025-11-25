#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>

mutex_lock_t mlocks[LOCK_NUM];
barrier_t barriers[BARRIER_NUM];
condition_t conds[CONDITION_NUM];

void init_locks(void)
{
    /* TODO: [p2-task2] initialize mlocks */ 
    for(int i=0;i<LOCK_NUM;i++){
      mlocks[i].lock.status=UNLOCKED;
      mlocks[i].block_queue.prev=mlocks[i].block_queue.next=&(mlocks[i].block_queue);
      mlocks[i].key=-1;
    }
}

void spin_lock_init(spin_lock_t *lock)
{
    /* TODO: [p2-task2] initialize spin lock */
}

int spin_lock_try_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] try to acquire spin lock */
    return 0;
}

void spin_lock_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] acquire spin lock */
}

void spin_lock_release(spin_lock_t *lock)
{
    /* TODO: [p2-task2] release spin lock */
}

int do_mutex_lock_init(int key)
{
    /* TODO: [p2-task2] initialize mutex lock */
    for(int i=0;i<LOCK_NUM;i++){
        if(mlocks[i].key==key){
            return i;
        }
    }
    for(int j=0;j<LOCK_NUM;j++){
        if(mlocks[j].key==-1){
            mlocks[j].key=key;
            return j;
        }
    }
}

void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */
    mutex_lock_t* mlock_now=&(mlocks[mlock_idx]);
    while(mlock_now->lock.status==LOCKED){
        do_block(&(current_running->list),&(mlock_now->block_queue));
    }
     mlock_now->lock.status=LOCKED;
     mlock_now->pid= current_running->pid;
    do_scheduler(); 
}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */
    mutex_lock_t* mlock_now=&(mlocks[mlock_idx]);
    if(mlock_now->block_queue.prev!=&(mlock_now->block_queue)){
        do_unblock(mlock_now->block_queue.prev);
    }
    mlock_now->pid = -1;    
    mlock_now->lock.status=UNLOCKED;
    do_scheduler();
    
}

//=============================== barriers =====================================

void init_barriers(void){
    for(int i = 0;i < BARRIER_NUM ;i ++){
        barriers[i].goal = 0;
        barriers[i].arrived = 0;
        barriers[i].arrived_list.prev = barriers[i].arrived_list.next = &(barriers[i].arrived_list);
        barriers[i].key = 0;
        barriers[i].status = UNUSED;
    }
}

int do_barrier_init(int key,int goal){
    for(int i = 0;i < BARRIER_NUM;i++){
        if(barriers[i].key == key && barriers[i].status == USING){
            barriers[i].goal = goal;     
            return i;
        }
    }
    for(int i = 0; i < BARRIER_NUM ; i++ ){
        if(barriers[i].status == UNUSED ){
            barriers[i].status = USING ;
            barriers[i].goal = goal ;
            barriers[i].key = key ;
            return i;
        }
    }
    return -1;
}

void release_wait_list(list_node_t * head ){
    list_node_t *cur_list,*next_list;
    cur_list = head->next;
    while(cur_list != head ){
        next_list = cur_list->next;
        do_unblock(cur_list);
        cur_list = next_list;
    }
}

void do_barrier_wait(int bar_idx){
    barriers[bar_idx].arrived ++;
    if(barriers[bar_idx].goal == barriers[bar_idx].arrived){
        release_wait_list(&barriers[bar_idx].arrived_list);
        barriers[bar_idx].arrived = 0;
    }
    else {
        do_block(&current_running->list,&barriers[bar_idx].arrived_list);
        do_scheduler();
    }
}

void do_barrier_destroy(int bar_idx){
    release_wait_list(&barriers[bar_idx].arrived_list);
    barriers[bar_idx].status = UNUSED;
    barriers[bar_idx].arrived = 0;
    barriers[bar_idx].goal = 0;
}

//============================= condition ==================================

void init_conditions(void){
    for(int i = 0;i < CONDITION_NUM;i++){
        conds[i].key = 0;
        conds[i].status = UNUSED;
        conds[i].wait_list.prev = conds[i].wait_list.next = &(conds[i].wait_list);
    }      
}

int do_condition_init(int key){
    for(int i = 0;i < CONDITION_NUM;i++){
        if(conds[i].key == key && conds[i].status == USING){     
            return i;
        }
    }
    for(int i = 0; i < CONDITION_NUM ; i++ ){
        if(conds[i].status == UNUSED ){
            // conds[i].status = USING ;
            conds[i].key = key ;
            return i;
        }
    }
    return -1;
} 

void do_condition_wait(int cond_idx, int mutex_idx){
    current_running->status = TASK_BLOCKED;
    list_add_task(&(conds[cond_idx].wait_list),&current_running->list);
    do_mutex_lock_release(mutex_idx);
    do_scheduler();
}

void do_condition_signal(int cond_idx){
    list_node_t  *head,*p_list;
    head=  &conds[cond_idx].wait_list;
    p_list = head -> next;
    if(p_list != head) do_unblock(p_list);
}

void do_condition_broadcast(int cond_idx){
    release_wait_list(&(conds[cond_idx].wait_list));
}

void do_condition_destroy(int cond_idx){
    release_wait_list(&(conds[cond_idx].wait_list)); 
    conds[cond_idx].key = 0;
    conds[cond_idx].status = UNUSED;
}



















