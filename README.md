## Project 3 进程管理、通信与多核执行

#### 任务一 

**实现一个简易的终端，实现OS和用户的简单交互。实现一些终端命令以实 现进程在终端上的启动、杀死、状态查询。**

------

对于一个终端的定义，在传统的操作系统是比较复杂的。但考虑到任务的难度，我 们在这里简化了终端的定义。大家可以简单的认为，我们这里要实现的终端就是一块屏幕（screen）、一个可以解析命令的进程（shell）

- **screen**
- **shell**
  - 从串口输入读取数据
  - 解析命令
  - 打印输出

------

 **进程的创建和退出**

```c
pid_t do_exec(char* name , int argc,char ** argv){
    
    // unsigned short task_num = *(unsigned short*)0x502001fa;
    int index;
    index = search_free_pcb();
    if(index == -1 ) return 0;

    uint64_t entry_point;
    entry_point = load_task_img(name);
    if(entry_point == 0) return 0;
    
    pcb[index].pid= process_id;
    pcb[index].kernel_sp = allocKernelPage(1)+PAGE_SIZE;
    pcb[index].user_sp   = allocUserPage(1)+PAGE_SIZE;
    pcb[index].status    = TASK_READY;
    pcb[index].cursor_x  =0;
    pcb[index].cursor_y  =0;
    pcb[index].wakeup_time=0; 
    pcb[index].list.prev = pcb[index].list.next = NULL;
    pcb[index].wait_list.prev = pcb[index].wait_list.next = &pcb[index].wait_list;
   
    // argc,argv
    uint64_t user_sp_ptr = pcb[index].user_sp;
    user_sp_ptr = user_sp_ptr - argc * sizeof(char *);
    char** argv_ptr =(char**) user_sp_ptr;

    for(int i = argc -1;i >=0;i--){
        user_sp_ptr = user_sp_ptr - strlen(argv[i]) - 1; // '\0'
        argv_ptr[i] = (char*) user_sp_ptr;
        strcpy((char*)user_sp_ptr,argv[i]);
    }

    //padding
    pcb[index].user_sp = ALIGN_DOWN(user_sp_ptr,128);

    //initialize kernel stack 
    init_pcb_stack(pcb[index].kernel_sp,pcb[index].user_sp,entry_point,&pcb[index],argc,argv_ptr);
    //add to ready queue 
    list_add_task(&ready_queue,&(pcb[index].list)); 
    process_id ++;
    return pcb[index].pid;
}

void do_exit(void){
    current_running->status = TASK_EXITED;
    release_pcb(current_running);
    do_scheduler();
}
```

------



#### 任务二 

**了解屏障（barrier）、条件变量（condition variable）、mailbox 这三种同步 方式并实现其功能。**

------

**屏障（barriers）**

屏障可以告诉一组进程在什么时候完成了各自的任务可以接下来进行其他的工作， 即一旦所有的进程都到达了屏障点，它们才能够继续执行下去，否则先到达屏障点的进 程就会在此处等待其他进程的到来，因此屏障操作是一个相当重量级的同步操作

```c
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
```

------

 **条件变量（condition variables）**

条件变量是一种同步机制，允许进程挂起，直到共享数据上的某些条件得到满足，用 于多线程之间的通信。条件变量上的基本操作有：触发条件(当条件变为true时)；等待 条件，挂起线程直到其他线程触发条件

```c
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
```



------

**mailbox 通信**

具体来说，所谓的mailbox 通信就是为两个任务建立一个公共的临界区，进程1把 想发送给进程2的数据放到里面，进程2再从里面拿出来，这样就完成了一次进程的通 信。

```c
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
        do_block(&current_running->list, &mb->wait_mbox_due_full);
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
        do_block(&current_running->list, &mb->wait_mbox_due_empty);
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
```

### 任务三

**实现多核的启动，并实现简单的程序多核并行执行及调度。**

---

从bootloader开始。首先关闭所有中断，然后将发生例外的入口地址定为kernel，最后开启软件中断（之后将通过软件中断的方式来唤醒第二个内核），最后也需要打开SSTATUS寄存器中对应位。

```assembly
 main:
 fence
 bnez a0, secondary	//从核处理
 // ...
 
43 secondary:
 44     /* TODO [P3-task3]:
 45      * 1. Mask all interrupts
 46      * 2. let stvec pointer to kernel_main
 47      * 3. enable software interrupt for ipi
 48      */
 49     li t0 , SR_SIE # t0 = 0x00000002 (SIE bit mask)
 50     csrc CSR_SSTATUS , t0  # SSTATUS = SSTATUS & ~SIE
 51
 52     la t0,kernel
 53     csrw stvec , t0
 54
 55     li t0,SIE_SSIE
 56     csrs sie , t0
 57     li t0,SR_SIE
 58     csrs sstatus ,t0
 59
 60 wait_for_wakeup:
 61     wfi
 62     j wait_for_wakeup
```

---

而后跳转到kernel。主核初始化C语言环境。从核初始化栈和tp指针。

```assembly
#define KERNEL_STACK	0x50500000
#define S_KERNEL_STACK  0x50600000
14 ENTRY(_start)
		/* ... */
 21     // [p3-task3] smp
 22     csrr t0 , CSR_MHARTID
 23     bnez t0, s_start
 24
 		/* ... */
 40 la tp , pid0_pcb
 41 la sp,KERNEL_STACK
 42
 43 /* jump to main */
 44 la a0,0
 45 la a1,0
 46 jal main
 47
 48 s_start:
 49     la tp , s_pid0_pcb
 50     la sp , S_KERNEL_STACK
 51
 52     la a0,0
 53     la a1,0
 54     jal main
```

---

进入main函数后，对于主核，初始化大内核锁，然后上锁，然后完成各种初始化，并启动shell，唤醒从核，然后与从核一起竞争内核锁。而从核只需要竞争锁，并将初始线程设置为TASK_RUNNING，然后继续运行。

```c
200 int main(void)
201 {
202     int cur_cpu_id = get_current_cpu_id();
203 if(cur_cpu_id == 0){
204     smp_init();
205     lock_kernel();
		/* ... */
253     do_exec("shell", 0, NULL);
254
255     unlock_kernel();
256     wakeup_other_hart(NULL);
257
258     lock_kernel();
259     cpu_id = 0;
260 }
261     else{
262         lock_kernel();
263         cpu_id = 1;
264         current_running[cpu_id]->status = TASK_RUNNING;
265     }
266
267     setup_exception();
268
269     bios_set_timer(get_ticks()+TIMER_INTERVAL);
270      if(cpu_id == 0)
271         printk("> [INIT] CPU 0 initialization succeeded.\n");
272     else
273         printk("> [INIT] CPU 1 initialization succeeded.\n");
274      unlock_kernel();

```

---

发生异常后需要在保存上下文上锁。

```assembly
204 ENTRY(exception_handler_entry)
205
206   /* TODO: [p2-task3] save context via the provided macro */
207   SAVE_CONTEXT
208
209   call lock_kernel
```

同理异常返回时需要释放锁后恢复上下文：

```assembly
194 ENTRY(ret_from_exception)
195   /* TODO: [p2-task3] restore context via provided macro and return to sepc */
196   /* HINT: remember to check your sp, does it point to the right address? */
197
198   call unlock_kernel
199
200   RESTORE_CONTEXT
201   sret
202 ENDPROC(ret_from_exception)
```






















