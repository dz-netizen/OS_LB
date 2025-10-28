## 简易内核实现

### 任务一 

了解操作系统中进程的管理和系统调用，实现进程控制块、进程切换、非抢 占式调度。 

### Design Review

 – switch_to函数的工作机制是怎样的？是如何支持 两个进程的上下文切换的?

– 你在初始化PCB和内核栈时需要做哪些事情？

– 你在switchto_context_t中会保存哪些内容?

– 请介绍你设计的内核调度器(do_scheduler)的工作 流程

**寄存器保存**


- 注：ra通常函数调用也需要保存

------

**pbc、trap context 、scheduler context**

```c
typedef struct pcb
{
    /* register context */
    // NOTE: this order must be preserved, which is defined in regs.h!!
    reg_t kernel_sp;
    reg_t user_sp;

    /* previous, next pointer */
    list_node_t list;

    /* process id */
    pid_t pid;

    /* BLOCK | READY | RUNNING */
    task_status_t status;

    /* cursor position */
    int cursor_x;
    int cursor_y;

    /* time(seconds) to wake up sleeping PCB */
    uint64_t wakeup_time;

} pcb_t;

// trap context 
/* used to save register infomation */
typedef struct regs_context
{
    /* Saved main processor registers.*/
    reg_t regs[32];

    /* Saved special registers. */
    reg_t sstatus;
    reg_t sepc;
    reg_t sbadaddr;
    reg_t scause;
} regs_context_t;

//scheduler context 
/* used to save register infomation in switch_to */
typedef struct switchto_context
{
    /* Callee saved registers.*/
    reg_t regs[14];
} switchto_context_t;
```

------

初始化：

```c
// init/main.c
    //initialize callee saved register
    for(int i=0;i<14;i++){
        pt_switchto->regs[i]=0;
    }

    //set up a fake scene
    pt_switchto->regs[0]=(reg_t) &ret_from_exception;   // return address
    pt_switchto->regs[1]=(reg_t) user_stack;            // stack pointer
    pcb->kernel_sp=(reg_t) pt_switchto;


```



### 任务二 

了解操作系统中进程的各种状态以及转化方式，实现进程的阻塞、进程的唤 醒、互斥锁。 

### Design Review

– 当一个进程被阻塞时，内核会进行如何的处理？

 • 当一个进程被阻塞或获得资源时，内核会将进程的PCB 放置在哪里？

 • 你设计的互斥锁机制能否支持一个进程请求多把锁？

**常见锁的种类**

- 自旋锁
- 互斥锁

```c
typedef struct mutex_lock
{
    spin_lock_t lock;
    list_head block_queue;
    int key;
} mutex_lock_t;
//可以发现，互斥锁由一个自旋锁、一个等待队列block_queue以及一个key值组成。当多个进程同时申请锁时，当第一个进程获得锁后，其余进程会被放入block_queue,待到锁释放后，block_queue中的进程将会被唤醒
```

```c
stu@stu:~/zhangchaochao23$ grep -r p2-task2 ./*
./kernel/sched/sched.c:    // TODO: [p2-task2] block the pcb task into the block queue
./kernel/sched/sched.c:    // TODO: [p2-task2] unblock the `pcb` from the block queue
./kernel/locking/lock.c:    /* TODO: [p2-task2] initialize mlocks */
./kernel/locking/lock.c:    /* TODO: [p2-task2] initialize spin lock */
./kernel/locking/lock.c:    /* TODO: [p2-task2] try to acquire spin lock */
./kernel/locking/lock.c:    /* TODO: [p2-task2] acquire spin lock */
./kernel/locking/lock.c:    /* TODO: [p2-task2] release spin lock */
./kernel/locking/lock.c:    /* TODO: [p2-task2] initialize mutex lock */
./kernel/locking/lock.c:    /* TODO: [p2-task2] acquire mutex lock */
./kernel/locking/lock.c:    /* TODO: [p2-task2] release mutex lock */
./tiny_libc/syscall.c:    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_init */
./tiny_libc/syscall.c:    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_acquire */
./tiny_libc/syscall.c:    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_release */
stu@stu:~/zhangchaochao23$

```

实现一个互斥锁，要求多个进程同时访问同一个锁的时候，后访问的进 程被挂起到阻塞队列。第一个进程释放该锁后，后面的进程才被唤醒，再去获取锁继续 执行。

------

首先完成shec.c中的do_unblock和do_block，完成对进程的挂起和解除操作。（注：此处对以往代码做出修改，将从listnode得到pcb的地址写作一个函数）

```c
pcb_t * get_pcb_from_listnode(list_node_t* listnode){
    return (pcb_t*)((char*) listnode-16);
}

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue
    pcb_t* pcb_tmp=get_pcb_from_listnode(pcb_node);
    pcb_tmp->status=TASK_BLOCKED;
    list_add_task(queue,pcb_node);

}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue
    list_delete_task(pcb_node);
    pcb_t* pcb_tmp=get_pcb_from_listnode(pcb_node);
    pcb_tmp->status=TASK_READY;
    list_add_task(&ready_queue,pcb_node);
}

```

------

接着 实现互斥锁的操作（位于 lock.c中）：

锁机制的全局初始化（init_locks）

```c
void init_locks(void)
{
    /* TODO: [p2-task2] initialize mlocks */
    for(int i=0;i<LOCK_NUM;i++){
      mlocks[i].lock.status=UNLOCKED;
      mlocks[i].block_queue.prev=mlocks[i].block_queue.next=&(mlocks[i].block_queue);
      mlocks[i].key=-1;
    }
}
```

以及 互斥锁的初始化（do_mutex_lock_init）

```c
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
```

申请（do_mutex_lock_acquire）

```c
void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */
    mutex_lock_t* mlock_now=&(mlocks[mlock_idx]);
    if(mlock_now->lock.status==LOCKED){
        do_block(&(current_running->list),&(mlock_now->block_queue));
    }
    else{
        mlock_now->lock.status=LOCKED;
    }

}

```

释 放（do_mutex_lock_release）方法

```c
void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */
    mutex_lock_t* mlock_now=&(mlocks[mlock_idx]);
    if(mlock_now->block_queue.prev!=&(mlock_now->block_queue)){
        do_unblock(mlock_now->block_queue.prev);
        mlock_now->lock.status=UNLOCKED;
    }
    do_scheduler();

}
```

------

实现 tiny_libc/syscall.c 中的锁的相关调用的跳转表简易版本。

```c
int sys_mutex_init(int key)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_init */
    call_jmptab(MUTEX_INIT,(long)key,IGNORE,IGNORE,IGNORE,IGNORE);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_init */
    return 0;
}
void sys_mutex_acquire(int mutex_idx)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_acquire */
    call_jmptab(MUTEX_ACQ,(long)mutex_idx,IGNORE,IGNORE,IGNORE,IGNORE);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_acquire */
}
void sys_mutex_release(int mutex_idx)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_release */
    call_jmptab(MUTEX_RELEASE,(long)mutex_idx,IGNORE,IGNORE,IGNORE,IGNORE);
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_release */
}
```



------



### 任务三 

了解操作系统中用户态和内核态的基础交互方式系统调用，并实现一些带 内核态隔离的系统调用处理。

###  任务四 

了解操作系统中定时器中断的触发和处理流程，实现一个定时器中断，并在 其基础上实现进程的抢占式调度。 

### 任务五 

实现复杂调度算法的功能，使不同速度的用户进程可以通过内核的调度算 法达到相同的进度。
