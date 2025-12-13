# Project 5 内存管理

### 基础知识

`satp（Supervisor Address Translation and Protection）` 是 RISC-V 中 **S 模式（Supervisor mode）** 管理虚拟内存的控制寄存器

```c
63         60 59                        44 43                0
+------------+---------------------------+---------------------+
| MODE (4bit)|    ASID (16bit)           |      PPN (44bit)    |
+------------+---------------------------+---------------------+

	//  PPN 代表页目录位置的物理页框号。页目录的起始地址必须按4KB对齐。
    //ASID 表示当前地址空间的ID。每个进程都有自己独立的地址空间，这个标志位能
够用来区分不同进程。
    // MODE 表示当前的地址翻译模式
```

---

在Project 4 及其之后的实验中，内核将管理所有的物理地址。前一节中我们已经 提到内核虚拟地址和物理地址是线性映射的关系，因此在本实验中我们以内核的视角来 管理和分配地址空间。建议的地址空间划分如 下：


---

### Design Review

---

**请描述你对内核页表的理解，例如内核页表结构、 PTE内容、页表大小、页表在内存中的存放位置 等**

- 内核页表（Kernel Page Table）是操作系统内核在运行时使用的页表。

- 为了能使得我们的内核能够启用虚拟内存，框架代码在编译、链接时就需要将内核 安排在虚拟地址空间上，即将内核的入口设置为内核虚拟地址。

- 每一级页表占用一页 **4KB**，包含 **512 个 PTE（每个 8B）**

​	完整三级页表理论上最大需要：

```
1 个 L2
512 个 L1
512 × 512 = 262144 个 L0
```



---

**请描述用户态进程页表创建设置的过程。并简述 内核加载一个用户进程时，如何将其运行在虚拟 内存上？**

- 为用户页表分配一个新的 L2 根页表，并复制内核页表映射

```c
uintptr_t pgdir = allocPage(1);
clear_pgdir(pgdir);

share_pgtable(pgdir, pa2kva(PGDIR_PA));
```

- 映射用户代码段 / 数据段

```c
for each loadable segment:
    alloc physical page(s)
    copy data from ELF
    map to user virtual address
        PTE: V=1, R/W/X 按段属性, U=1
```

- 分配用户栈（通常 1 个或多个页）

  ```c
  uint64_t user_sp = alloc_page_helper(USER_STACK_ADDR, pgdir) + PAGE_SIZE;
  ```

- 写参数 → 调整用户栈指针 → 初始化 trapframe

最终用户页表准备完毕。

---

---

- 设置 satp 为用户页表

```c
//在 switch 前执行：
set_satp(SV39, pid, kva2pa(pgdir) >> 12);
local_flush_tlb_all();
//因此 CPU 的地址翻译基于 当前进程的页表。
```

-  切换上下文

```c
switch_to(old, new);
```

- sret 切换到用户态

---

**请描述page fault处理的流程，最好可以提供一 些流程伪代码**

缺页 → 分配物理页 → 建立 PTE → 恢复执行

当读/写指令访问的地址无法被成功翻译成物理地址时（即出现页表项的缺失、损 坏），CPU 会自动触发读/写缺页异常，重定向到异常处理入口。在识别与特权等级对应 的 Xcause 寄存器后，操作系统能够执行对应的缺页处理程序。触发缺页异常的地址会 存储在 stval 寄存器中。

```c
void handle_page_fault(regs_context_t *regs, uint64_t stval, uint64_t scause){
    // 1. 找到触发 page fault 的虚拟地址在当前进程页表中的 PTE 指针
    //    - stval: faulting address
    //    - current_running[cpu_id]->pgdir: 当前进程的页目录
    PTE pte = get_pteptr_of(stval, current_running[cpu_id]->pgdir);

    // 2. 页面存在的情况（pte非空）：


    // 3. 页面不存在或需要分配时：
    //    - 为该虚拟页分配物理页（按需分配）
    //    - 建立三级页表映射（alloc_limit_page_helper 会完成 alloc_page_helper + 限制检查）
    //    - 设置 PTE 的 PPN 和标志位（V, R, W, X, U 等）
    alloc_limit_page_helper(stval, current_running[cpu_id]->pgdir);

    // 4. TLB 刷新：
    //    - 刚建立的页表映射 CPU 的 TLB 还没有更新
    //    - 需要 flush，保证下一条访问指令使用最新映射
    local_flush_tlb_all();
}
```



---

**Page swap时使用的替换策略是什么？**

 **Clock（时钟）置换算法 / 改进的二次机会算法**

理由：

- 简单容易实现
- 需要访问位 A 位
- 性能接近 LRU（最近最少使用）

**过程简述**

- 每个页框有访问位 A
- “时钟指针”指向某个页框
- 从当前指针开始扫描：

```
if A == 1:
    A = 0   // 给第二次机会
    move pointer
else:
    replace this page
```

一些实验版本使用 **FIFO** 或 **NRU**，但 **Clock 是最标准的实现**，也是 RISC-V 页表 A/D 位配合的典型用法。

---

问题：

- 为啥修改 arch/riscv/boot/bootblock.S，将内核搬运到 0x50202000 处。

- swap

---

##### task1

```c
//==========debug1=============
SR_SUM没有置1
    
 Sv39 页表项
U(User) 代表用户权限。该位为0时，于User特权级对此页面的访问会触发缺页
异常。如果 sstatus 寄存器的 SUM 位为 1，则Supervisor 态下也可访问 U 位为
1 的页面。对于非叶子结点的页目录，请将这一项置0。
     
内核初始化的时候 sstatus寄存器的置位需要被关注，目前请确保 SUM位已经被
置为1。这一位控制着Supervisor 态下的程序是否可以访问U位为1的页面。一
直对 SUM 位置位并非是一件合适的事情，出于安全性的考虑，同学们可以了解
     
//==========debug2===========
-O0条件下编译 plane~elf出现问题
    
//==========debug3============
-O2条件下编译 fly.c中blank被优化。
```


