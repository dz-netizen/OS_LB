# Project 4 内存管理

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


## 虚拟内存实现说明（kernel/mm）


**总体设计**
- 使用 3 级页表（根据 `pgtable.h` 的常量，按 RISC-V SV39 风格划分）。
- 内核采用简易页分配器：`allocPage()` 从内核自由区分配物理页（返回 KVA）。
- 用户地址空间内存由 `uva_allocPage()` 管理，配合 `alloc_info_t` 描述每个用户页的元信息。

**关键数据结构（位于 `include/os/mm.h` 与 `kernel/mm/mm.c`）**
- `alloc_info_t alloc_info[USER_PAGE_MAX_NUM]`：每个条目包含 `uva`、`pa`、`on_disk_sec`、`pgdir_id`、链表节点等。
- 三个链表头：`in_mem_list`（驻留内存页）、`swap_out_list`（已换出但记录仍在）、`free_list`（空闲描述符）。
- 全局计数：`page_cnt`（已分配的页面计数），`image_end_sec`（镜像/交换区的下一可用扇区）。

**主要函数与职责**
- `allocPage(int numPage)`：为内核分配物理页（返回 KVA）。
- `alloc_page_helper(...)` / `map_page_helper(...)`：负责创建页表项，或把指定物理页（PA）映射到给定虚拟地址（VA）。
- `page_fault_alloc_page_helper(...)`：在页缺失（page fault）时被触发，调用 `uva_allocPage` 分配或换入页并建立页表映射。
- `uva_allocPage(int numPage, uintptr_t uva)`：核心的用户页分配/换入逻辑。
    - Case 1（Swap-in）：若在 `swap_out_list` 找到同一 `uva`，则触发换入流程：先调用 `swapPage()` 回收一个物理页（PA），再把磁盘数据读回到该 PA，修复页表。
    - Case 2（首次分配）：从 `free_list` 取描述符并分配新的物理页（若未满）。
    - Case 3（内存已满）：调用 `swapPage()` 置换出一个页面，复用其 PA 给新页。
- `swapPage()`：页面置换逻辑 —— 选择 victim、把其内容写回磁盘、将描述符从 `in_mem_list` 转到 `swap_out_list`，并清理页表/刷新 TLB。

**与 BIOS I/O 的约定**
- `bios_sd_read` / `bios_sd_write` 接口期望传入内核虚拟地址（KVA）；因此 I/O 调用处必须使用 `pa2kva(pa)`。
- 代码中已经修改为使用 `pa2kva(...)` 以保证正确的内存地址传给 BIOS。

**已知并修复的问题（历史）**
1. 某些日志显示 `write PA=0`：原因是 `alloc_info` 条目在 `pa` 尚未初始化时就加入 `in_mem_list`，被 `swapPage()` 选为 victim。修复：延后把新条目加入 `in_mem_list`，直到 `pa` 被设置完成。
2. 同一物理页被多个描述符引用并重复写磁盘：原因是把 victim 的 `pa` 直接分配给新条目但没有把原 victim 的 `pa` 清零，导致重复引用。修复：在把 `victim->pa` 赋给新条目后，将 `victim->pa = 0` 并在 `swapPage()` 的 victim 选择处跳过 `pa==0` 条目。
3. BIOS I/O 使用物理地址（PA）而非 KVA：已改为 `pa2kva(pa)`。

这些修复位于 `kernel/mm/mm.c`，主要改动点：
- 延后 `list_add_task(&in_mem_list, ...)` 的位置，保证 `pa` 已有效。
- 在分配到 victim->pa 后，立即把 `victim->pa` 清零。
- `swapPage()` 现在从 `in_mem_list` 的尾部（最旧条目）选择 victim，并跳过 `pa==0` 条目，从而近似实现 LRU/oldest-first 策略并避免重复换出。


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





