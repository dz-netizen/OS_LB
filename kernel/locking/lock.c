#include <os/lock.h>
#include <os/irq.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>
#include <os/string.h>

mutex_lock_t mlocks[LOCK_NUM];
barrier_t barriers[BARRIER_NUM];
condition_t conds[CONDITION_NUM];
mutex_lock_t mlocks[LOCK_NUM];
mailbox_t mbox[MBOX_NUM];

#define MBOX_BUF_SIZE   (MAX_MBOX_LENGTH + 1)
#define MODE_W 0   // 写模式：dest = 环形缓冲区，src = 普通缓冲区
#define MODE_R 1   // 读模式：dest = 普通缓冲区，src = 环形缓冲区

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
    lock -> status = UNLOCKED;
}

int spin_lock_try_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] try to acquire spin lock */
    return (atomic_swap(LOCKED, (ptr_t) &(lock->status))==UNLOCKED);
}

void spin_lock_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] acquire spin lock */ 
    while(atomic_swap(LOCKED, (ptr_t) &(lock->status))==LOCKED);
}

void spin_lock_release(spin_lock_t *lock)
{
    /* TODO: [p2-task2] release spin lock */ 
        lock->status = UNLOCKED;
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
        do_block(&(current_running[cpu_id]->list),&(mlock_now->block_queue));
    }
     mlock_now->lock.status=LOCKED;
     mlock_now->pid= current_running[cpu_id]->pid;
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
        do_block(&current_running[cpu_id]->list,&barriers[bar_idx].arrived_list);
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
    current_running[cpu_id]->status = TASK_BLOCKED;
    list_add_task(&(conds[cond_idx].wait_list),&current_running[cpu_id]->list);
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

//======================= mail box ==================================

void init_mbox(){
    for(int i=0; i<MBOX_NUM; i++){
        mbox[i].name[0]='\0'; 
        mbox[i].wptr  = 0;
        mbox[i].rptr  = 0;
        mbox[i].user_num = 0;
        mbox[i].wait_mbox_due_full.prev = mbox[i].wait_mbox_due_full.next = &(mbox[i].wait_mbox_due_full); 
        mbox[i].wait_mbox_due_empty.prev = mbox[i].wait_mbox_due_empty.next = &(mbox[i].wait_mbox_due_empty); 
    }    
}

int do_mbox_open(char *name){
    for(int i=0; i<MBOX_NUM; i++){
        if(strcmp(mbox[i].name, name)==0){
            mbox[i].user_num ++;
            return i;
        }
    }
    for(int i=0; i<MBOX_NUM; i++){
        if(mbox[i].name[0]=='\0'){
            strcpy(mbox[i].name, name);
            mbox[i].user_num ++; 
            return i;
        }
    }
    return -1;
}

void do_mbox_close(int mbox_idx){
    mbox[mbox_idx].user_num--;
    if(mbox[mbox_idx].user_num==0){
        mbox[mbox_idx].name[0] = '\0';
        mbox[mbox_idx].wptr= 0;
        mbox[mbox_idx].rptr = 0;
    }
}

void myMemcpy(char *dest, char *src, int vptr, int len, int arr_size, int mode)
{
    for(int i = 0; i < len; i++)
    {
        int pptr = (vptr + i) % arr_size;

        if(mode == MODE_W)
        {
            // 写：环形缓冲区 ← 普通缓冲区
            dest[pptr] = src[i];
        }
        else
        {
            // 读：普通缓冲区 ← 环形缓冲区
            dest[i] = src[pptr];
        }
    }
}

static inline int mailbox_is_full(mailbox_t *mb, int msg_length)
{
    int free_space = (mb->rptr + MBOX_BUF_SIZE) - mb->wptr;
    return msg_length > free_space;
}

static inline int mailbox_is_empty(mailbox_t *mb, int msg_length)
{
    int used = mb->wptr - mb->rptr;
    return msg_length > used;
}

int do_mbox_send(int mbox_idx, void * msg, int msg_length)
{
    mailbox_t *mb = &mbox[mbox_idx];
    int cnt = 0;

    // 防止写超过最大容量
    if(msg_length > MAX_MBOX_LENGTH)
        return -1;

    // 空间不足 → 阻塞
    while(mailbox_is_full(mb, msg_length))
    {
        do_block(&current_running[cpu_id]->list, &mb->wait_mbox_due_full);
        do_scheduler();
        cnt++;
    }

    // 写入数据（写指针取模，指向环形缓冲区位置）
    myMemcpy(
        mb->msg,
        (char *)msg,
        mb->wptr,
        msg_length,
        MBOX_BUF_SIZE,
        MODE_W
    );

    // 虚拟写指针前进（不取模）
    mb->wptr += msg_length;

    // 唤醒所有因邮箱空而阻塞的读进程
    release_wait_list(&mb->wait_mbox_due_empty);

    return cnt;
}
int do_mbox_recv(int mbox_idx, void * msg, int msg_length)
{
    mailbox_t *mb = &mbox[mbox_idx];
    int cnt = 0;

    // 防止请求超过最大长度
    if(msg_length > MAX_MBOX_LENGTH)
        return -1;

    // 数据不足 → 阻塞
    while(mailbox_is_empty(mb, msg_length))
    {
        do_block(&current_running[cpu_id]->list, &mb->wait_mbox_due_empty);
        do_scheduler();
        cnt++;
    }

    // 从环形缓冲区读数据（读指针取模）
    myMemcpy(
        (char *)msg,
        mb->msg,
        mb->rptr,
        msg_length,
        MBOX_BUF_SIZE,
        MODE_R
    );

    // 虚拟读指针前进
    mb->rptr += msg_length;

    // 唤醒所有因邮箱满而阻塞的写进程
    release_wait_list(&mb->wait_mbox_due_full);

    return cnt;
}
