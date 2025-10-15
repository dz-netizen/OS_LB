TODO：请在此完成你自己项目的“说明书”。
# Project1:



## 代码框架

```bash
.
├── arch
│   └── riscv
│       ├── bios
│       │   └── common.c        # bios功能实现
│       ├── boot
│       │   └── bootblock.S     # 启动块，负责加载内核、跳转执行
│       ├── crt0
│       │   └── crt0.S          # 初始化堆栈、清空bss段，准备调用 main()
│       ├── include
│       │   ├── asm
│       │   │   └── biosdef.h
│       │   ├── asm.h           # BIOS 调用号、硬件寄存器等定义
│       │   ├── common.h
│       │   └── csr.h
│       └── kernel
│           └── head.S          # 内核入口汇编文件（设置内核环境，跳转到 C 入口）
├── build                       # 编译输出目录（目标文件、镜像等）
├── createimage
├── include
│   ├── os
│   │   ├── kernel.h
│   │   ├── loader.h
│   │   ├── sched.h
│   │   ├── string.h
│   │   └── task.h
│   └── type.h
├── init
│   └── main.c        # 系统主入口（main函数），负责启动任务、调度等
├── kernel
│   └── loader
│       └── loader.c  # 加载任务镜像、调用 ENTRY_ID 执行任务
├── Makefile
├── README.md
├── riscv.lds
└── tools
    └── createimage.c # 生成系统镜像文件的工具程序
```

本实验当前阶段各关键内存/镜像布局（物理地址）说明：

| 区域/符号                       | 物理地址   | 大小 / 说明                              | 产生方式                                               |
| ------------------------------- | ---------- | ---------------------------------------- | ------------------------------------------------------ |
| BIOS 功能入口 (bios_func_entry) | 0x50150000 | 固定（课程环境提供）                     | 通过 `jalr` 调用 BIOS API                              |
| Bootblock (第 0 扇区)           | 0x50200000 | 512B                                     | QEMU/U-Boot 读取到内存并执行                           |
| os_size_loc                     | 0x502001FC | 2 字节 (uint16, 单位=扇区)               | createimage 在镜像末 4B 中写入，bootblock 用 `lh` 读取 |
| Kernel 加载基址 (kernel)        | 0x50201000 | 若干扇区（os_size 指定）                 | bootblock 通过 BIOS_SDREAD 搬运                        |
| `_start` (head.S)               | 0x50201000 | 内核入口 (.entry_function 放在 .text 前) | 链接脚本 `TEXT_START`                                  |
| 内核栈顶 (KERNEL_STACK)         | 0x50500000 | 向下增长                                 | head.S: `la sp, KERNEL_STACK`                          |

## 任务1：第一个引导块的制作

```bash
bootblock.S(add  bootloader infomation)
    ->build(if existed,then skip)
        ->elf
            ->createimg
                ->qemu
                    ->loadboot
```

`msg_print_boot`定义：

```
.data
msg: .string "It's zhangchaochao's bootloader...\n\r"
```

调用 BIOS_PUTSTR 功能号，通过 BIOS 打印字符串

```
    li a7,BIOS_PUTSTR
    la a0,msg
    jal bios_func_entry

```



## 任务2：加载和初始化内存

```bash
bootblock.S(read kernel code in SD to memory)
    ->head.S(memory space initialize:clear bss segment / set stack point /jump to main)
        ->main.c (use API to echo)
```

将起始于 SD 卡第二个扇区的 kernel 代码段移动至内存并跳转到 kernel：

```

    // TODO: [p1-task2] call BIOS to read kernel in SD card

    li a7,BIOS_SDREAD
    li a0,kernel
    li t1,os_size_loc
    lh a1,0(t1)
    li a2,1
    jal bios_func_entry

    li t2,kernel
    jr t2

```

清空 BSS 段，设置栈指针，跳转到内核 main 函数：

```

/* clear BSS */

    la t0,__bss_start
    la t1,__BSS_END__
    li t2,0

L_clear_bss:
    bge t0,t1,L_clear_bss_done
    sb t2,0(t0)
    addi t0,t0,1
    j L_clear_bss

L_clear_bss_done:

/* set stack point */

la sp,KERNEL_STACK

/* jump to main */
la a0,0
la a1,0
jal main

```





打印 "bss check: t version: X" 之后，调用跳转表 API 读取键盘输入，并回显到屏幕上：

```

 volatile int int_bios_getchar;
    while(1){
        int_bios_getchar=port_read_ch();
        while(int_bios_getchar==-1){
            int_bios_getchar=port_read_ch();
        }
        port_write_ch(int_bios_getchar);
    }

```



如果键盘没有任何键被按下，会返回-1；如果有某个键被按下，则返回对应的 ASCII 码。因此，在做键盘输入相关的动作时需要处理掉-1 的情况，避免将-1当作真正的输入直接使用，否则屏幕上会看到很奇怪的输出（持续输出一个乱码）。

## 任务3：加载并选择启动多个用户程序之一

```
createimage.c(compress the kernel elf and task elf )
    -> loader.c (use task name to load task program)
```

## 任务4：镜像文件的紧密排列



为了节约空间，镜像文件需要紧密排列。具体来说，除了 bootblock 占用第 0 扇区外，kernel 和 task1、task2... 需要在第 1 扇区及之后的扇区中连续排列。

定义数据集用来存储用户程序的信息（名字、起始扇区、大小）：

```
typedef struct {
    char taskname[32];
    uint64_t taskid;
    uint64_t offset_bytes; //offset in image
    uint64_t size_bytes;
} task_info_t;

```



存储info的一种简单的办法：效仿kernel信息的存储，我们将这些信息在镜像文件中的偏移量和大小写入到 bootblock 的最后几个字节中，这样 bootblock 就可以读取到这些信息了。

```
// createimage.c

    fseek(img, SECTOR_SIZE-14, SEEK_SET);
    int info_size = sizeof(task_info_t)*tasknum;
    fwrite(phyaddr, 4, 1, img);
    fwrite(&info_size, 4, 1, img);

```

考虑如何让内核读取这些信息

```
// main.c

    unsigned short task_num = *(unsigned short*)0x502001fa;
    unsigned int  info_phyaddr=*(unsigned int*)0x502001f2;
    unsigned int  info_size=*(unsigned int*)0x502001f6;
    unsigned short kernel_sectors = *(unsigned short*)0x502001fc;
    unsigned int app_info_block_id =info_phyaddr/512;  // app-info 起始块
    unsigned int num_blocks = NBYTES2SEC(info_phyaddr+info_size)-app_info_block_id;
    uint8_t buffer[num_blocks * SECTOR_SIZE];

    bios_sd_read((uint64_t)buffer, num_blocks, app_info_block_id);

    uint8_t *tmp = (uint8_t *)((uint64_t)buffer + info_phyaddr - app_info_block_id * SECTOR_SIZE);
    memcpy((uint8_t *)tasks, tmp, info_size);

    bios_putstr("tasks:\n");
    for (int i = 0; i < task_num; i++) {
        bios_putstr(tasks[i].taskname);
    }
```

加载用户程序：

```

   int taskid = -1;
    unsigned short task_num = *(unsigned short*)0x502001fa;

    for (int i = 0; i < task_num; i++) {
        if (strcmp(taskname, tasks[i].taskname) == 0) {
            taskid = i;
            break;
        }
    }

    if (taskid < 0) {
        return 0;
    }

    uint64_t entryaddr = TASK_MEM_BASE + taskid * TASK_SIZE;

    uint64_t offset_bytes = tasks[taskid].offset_bytes;
    uint64_t size_bytes   = tasks[taskid].size_bytes;

    uint64_t sector_id   = offset_bytes / SECTOR_SIZE;
    uint64_t num_sectors = NBYTES2SEC(size_bytes);

    bios_sd_read(entryaddr, num_sectors, sector_id);

        uint64_t block_offset = offset_bytes%SECTOR_SIZE;
/*
if (block_offset != 0) {
                for (uint64_t i = 0; i < size_bytes; i++) {
                        *((char*)(entrypoint + i)) = *((char*)(entrypoint + i + block_offset));
                }
        }
*/
    return entryaddr+block_offset;

```



遍历tasks数组，找到对应名字的用户程序，然后计算出它的起始扇区和偏移量，最后将它搬到内存中指定的位置。 此处需要注意的是在返回函数入口地址的时候需要加上偏移量，因为用户程序的起始位置未必是对齐的。

回到main函数中，调用load_task_img函数加载用户程序，并跳转到它的入口地址：

```
// main.c

    bios_putstr("task begin\n");
    uint64_t entry_addr = load_task_img(taskname);

    if (entry_addr != 0) {
        void (*entry_func)() = (void (*)())entry_addr;
        entry_func();          // 执行任务
    } else {
        bios_putstr("task not found\n");
    }

```


