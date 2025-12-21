#include <os/mm.h>
#include <os/string.h>
#include <printk.h>
#include <assert.h>
#include <os/task.h>
#include <pgtable.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/kernel.h>
#include <os/irq.h>

static ptr_t userMemCurr = FREEMEM_USER;

// NOTE: A/C-core
static ptr_t kernMemCurr = FREEMEM_KERNEL;

alloc_info_t alloc_info[USER_PAGE_MAX_NUM];

ptr_t allocPage(int numPage)
{
    // align PAGE_SIZE
    ptr_t ret = ROUND(kernMemCurr, PAGE_SIZE);
    kernMemCurr = ret + numPage * PAGE_SIZE;
    return ret;
}

/* ptr_t allocUserPage(int numPage)
{
    // align PAGE_SIZE
    ptr_t ret = ROUND(userMemCurr, PAGE_SIZE);
    userMemCurr = ret + numPage * PAGE_SIZE;
    return ret;
} */ 
// NOTE: Only need for S-core to alloc 2MB large page
#ifdef S_CORE
static ptr_t largePageMemCurr = LARGE_PAGE_FREEMEM;
ptr_t allocLargePage(int numPage)
{
    // align LARGE_PAGE_SIZE
    ptr_t ret = ROUND(largePageMemCurr, LARGE_PAGE_SIZE);
    largePageMemCurr = ret + numPage * LARGE_PAGE_SIZE;
    return ret;    
}
#endif

void freePage(ptr_t baseAddr)
{
    // TODO [P4-task1] (design you 'freePage' here if you need):
}

void *kmalloc(size_t size)
{
    // TODO [P4-task1] (design you 'kmalloc' here if you need):
}


/* this is used for mapping kernel virtual address into user page table */
void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir)
{
    // TODO [P4-task1] share_pgtable:
    memcpy((void*)dest_pgdir,(void*)src_pgdir,PAGE_SIZE);

}

/* allocate physical page for `va`, mapping it into `pgdir`,
   return the kernel virtual address for the page
   */
uintptr_t alloc_page_helper(uintptr_t va, uintptr_t pgdir)
{
    // TODO [P4-task1] alloc_page_helper: 
    va = va & VA_MASK;
    uint64_t vpn2 = va >> (NORMAL_PAGE_SHIFT + PPN_BITS*2);
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*1)) & ((1<<PPN_BITS)-1);
    uint64_t vpn0 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*0)) & ((1<<PPN_BITS)-1);
   
    // first level
    PTE *pgd= (PTE*)pgdir;
    
    if(pgd[vpn2] ==0){
        set_pfn(&pgd[vpn2],kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
        set_attribute(&pgd[vpn2],
                      _PAGE_PRESENT);
        clear_pgdir(pa2kva(get_pa(pgd[vpn2])));
    }

    // middle level
    PTE *pmd = (PTE*)pa2kva(get_pa(pgd[vpn2]));

    if(pmd[vpn1] ==0){
        set_pfn(&pmd[vpn1],kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
        set_attribute(&pmd[vpn1],
                      _PAGE_PRESENT);
        clear_pgdir(pa2kva(get_pa(pmd[vpn1])));
    }
    
    // third level
    PTE *pte = (PTE*)pa2kva(get_pa(pmd[vpn1]));
    if(pte[vpn0] ==0){ 
    set_pfn(&pte[vpn0], kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
    }
    // 设置页表项权限：读、写、执行、用户态、访问位、脏位
    set_attribute(&pte[vpn0],
        _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC |
        _PAGE_ACCESSED | _PAGE_DIRTY | _PAGE_USER| _PAGE_GLOBAL);

    return pa2kva(get_pa(pte[vpn0]));
}

uintptr_t map_page_helper(uintptr_t va,uintptr_t pa, uintptr_t pgdir)
{
    // TODO [P4-task1] alloc_page_helper: 
    va = va & VA_MASK;
    uint64_t vpn2 = va >> (NORMAL_PAGE_SHIFT + PPN_BITS*2);
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*1)) & ((1<<PPN_BITS)-1);
    uint64_t vpn0 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*0)) & ((1<<PPN_BITS)-1);
   
    // first level
    PTE *pgd= (PTE*)pgdir;
    
    if(pgd[vpn2] ==0){
        set_pfn(&pgd[vpn2],kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
        set_attribute(&pgd[vpn2],
                      _PAGE_PRESENT | _PAGE_USER);
        clear_pgdir(pa2kva(get_pa(pgd[vpn2])));
    }

    // middle level
    PTE *pmd = (PTE*)pa2kva(get_pa(pgd[vpn2]));

    if(pmd[vpn1] ==0){
        set_pfn(&pmd[vpn1],kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
        set_attribute(&pmd[vpn1],
                      _PAGE_PRESENT | _PAGE_USER);
        clear_pgdir(pa2kva(get_pa(pmd[vpn1])));
    }
    
    // third level
    PTE *pte = (PTE*)pa2kva(get_pa(pmd[vpn1]));
    if (pa== 0){
        pte[vpn0] = 0;
        return 1;
    }
    else if(pte[vpn0] == 0){ 
    set_pfn(&pte[vpn0], pa>> NORMAL_PAGE_SHIFT);
    }
    // 设置页表项权限：读、写、执行、用户态、访问位、脏位
    set_attribute(&pte[vpn0],
        _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC |
        _PAGE_ACCESSED | _PAGE_DIRTY | _PAGE_USER);

    return 1;
}

uintptr_t kernel_map_page_helper(uintptr_t va,uintptr_t pa, uintptr_t pgdir)
{
    // TODO [P4-task1] alloc_page_helper: 
    va = va & VA_MASK;
    uint64_t vpn2 = va >> (NORMAL_PAGE_SHIFT + PPN_BITS*2);
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*1)) & ((1<<PPN_BITS)-1);
   
    // first level
    PTE *pgd= (PTE*)pgdir;
    
    if(pgd[vpn2] ==0){
        set_pfn(&pgd[vpn2],kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
        set_attribute(&pgd[vpn2],
                      _PAGE_PRESENT);
        clear_pgdir(pa2kva(get_pa(pgd[vpn2])));
    }

    // middle level
    PTE *pmd = (PTE*)pa2kva(get_pa(pgd[vpn2]));

    if (pa== 0){
        pmd[vpn1] = 0;
        return 1;
    }
    else if (pmd[vpn1] ==0){
        set_pfn(&pmd[vpn1],pa>> NORMAL_PAGE_SHIFT);
            set_attribute(&pmd[vpn1],
            _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC |
            _PAGE_ACCESSED | _PAGE_DIRTY );
        return 1;
    }

    return 0;
}

LIST_HEAD(in_mem_list);
LIST_HEAD(swap_out_list);
LIST_HEAD(free_list);

uintptr_t uva2pa(uintptr_t uva){
    return kva2pa(get_kva_of(uva,current_running[cpu_id]->pgdir));
}

int pgdir_id;
int page_cnt;
void init_uva_alloc() {
  page_cnt = 0;
  for (int i = 0; i < USER_PAGE_MAX_NUM; i++) {
    alloc_info[i].lnode.next = alloc_info[i].lnode.prev = &alloc_info[i].lnode;
    list_add_task(&free_list,&alloc_info[i].lnode);
    alloc_info[i].uva = 0;
    alloc_info[i].pa = 0;
    alloc_info[i].on_disk_sec =0;
    alloc_info[i].pgdir_id = 0;
  }
}

alloc_info_t* swapPage(){
    // printk("> [SWAP] swapPage called: page_cnt=%d\n", page_cnt);
    /* choose victim as the oldest page (tail of in_mem_list) to approximate LRU
     * and skip entries with pa == 0 (already freed/reassigned) */
    list_node_t* swap_lnode = in_mem_list.prev;
    while (swap_lnode != &in_mem_list) {
        alloc_info_t* cand = lnode2info(swap_lnode);
        if (cand->pa != 0) break;
        swap_lnode = swap_lnode->prev;
    }
    if (swap_lnode == &in_mem_list || page_cnt < KERN_PAGE_MAX_NUM) {
        // printk("> [SWAP] no victim: in_mem_list empty or page_cnt %d < %d\n", page_cnt, KERN_PAGE_MAX_NUM);
        return NULL;
    }
    // 从 in_mem_list 移出到 swap_out_list
    list_delete_task(swap_lnode);
    list_add_task(&swap_out_list,swap_lnode);
    // 转移到磁盘
    alloc_info_t* info = lnode2info(swap_lnode);
    // printk("> [SWAP] write PA=%lx -> KVA=%lx to sec=%lu\n", info->pa, pa2kva(info->pa), image_end_sec);
    int sd_ret = bios_sd_write((unsigned)pa2kva(info->pa), PAGE_SIZE/SECTOR_SIZE, image_end_sec);
    // printk("> [SWAP] bios_sd_write returned %d\n", sd_ret);
    info->on_disk_sec = image_end_sec;
    image_end_sec += PAGE_SIZE/SECTOR_SIZE;
    // set clear 
    map_page_helper(info->uva, 0, pcb[info->pgdir_id].pgdir);
    clear_pgdir(pa2kva(info->pa));
    local_flush_tlb_all();
    return info;
}

ptr_t uva_allocPage(int numPage, uintptr_t uva)
{
    /* =====================================================
     * Case 1: 页面曾被换出（Swap In）
     * ===================================================== */
    for (list_node_t *lnode = swap_out_list.next;
         lnode != &swap_out_list;
         lnode = lnode->next) {

        alloc_info_t *page_info = lnode2info(lnode);

        /* 命中：同一虚拟页 + 同一地址空间 */
        if (page_info->uva != uva || page_info->pgdir_id != pgdir_id)
            continue;

        /* 通过页替换算法换出一个页面，获得可用物理页 */
        // printk("> [SWAP] swap-in: looking for victim to free physical page\n");
        alloc_info_t *victim_info = swapPage();
        if (victim_info == NULL) {
            // printk("> [SWAP] ERROR: swapPage returned NULL during swap-in! page_cnt=%d\n", page_cnt);
            assert(0);
        }
        page_info->pa = victim_info->pa;
        /* 已将物理页分配给正在换入的页面，清空 victim_info->pa 避免重复引用 */
        victim_info->pa = 0;

        /* 将页面状态从“已换出”恢复为“在内存中” */
        list_delete_task(&page_info->lnode);
        list_add_task(&in_mem_list,&page_info->lnode);

        /* 重建 VA -> PA 映射 */
        map_page_helper(
            page_info->uva,
            page_info->pa,
            current_running[cpu_id]->pgdir
        );

        local_flush_tlb_all();

        /* 从磁盘读回页面内容 */
        // printk("> [SWAP] read PA=%lx from sec=%d\n", page_info->pa, page_info->on_disk_sec);
        int sd_ret = bios_sd_read(
            (unsigned)pa2kva(page_info->pa),
            PAGE_SIZE / SECTOR_SIZE,
            page_info->on_disk_sec
        );
        // printk("> [SWAP] bios_sd_read returned %d\n", sd_ret);

        page_info->on_disk_sec = 0;

        return pa2kva(page_info->pa);
    }

    /* =====================================================
     * Case 2 / 3: 页面从未分配过
     * ===================================================== */

    /* 取一个空闲的页面描述结构 */
    list_node_t *free_node = free_list.next;
    assert(free_node != &free_list);

    alloc_info_t *free_page_info = lnode2info(free_node);

    /* 标记该页面信息并准备加入内存驻留集合（延后加入，确保 pa 已设置） */
    list_delete_task(free_node);
    free_page_info->uva      = uva;
    free_page_info->pgdir_id = pgdir_id;

    /* =====================================================
     * Case 2: 物理内存未满 —— 直接分配新页
     * ===================================================== */
    if (page_cnt < USER_PAGE_MAX_NUM) {
        page_cnt++;
        free_page_info->pa = kva2pa(allocPage(1));
        list_add_task(&in_mem_list,free_node);
        return pa2kva(free_page_info->pa);
    }

    /* =====================================================
     * Case 3: 物理内存已满 —— 触发页面置换
     * ===================================================== */
    page_cnt++;

    alloc_info_t *victim = swapPage();
    free_page_info->pa = victim->pa;
    /* victim 的物理页已被分配给新页，清除 victim->pa 避免其它条目重复引用 */
    victim->pa = 0;
    list_add_task(&in_mem_list,free_node);

    return pa2kva(free_page_info->pa);

}
uintptr_t page_fault_alloc_page_helper(uintptr_t va, uintptr_t pgdir)
{
    pgdir_id = get_pgdir_id(current_running[cpu_id]->pgdir);
    // TODO [P4-task1] alloc_page_helper: 
    va = va & VA_MASK;
    uint64_t vpn2 = va >> (NORMAL_PAGE_SHIFT + PPN_BITS*2);
    uint64_t vpn1 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*1)) & ((1<<PPN_BITS)-1);
    uint64_t vpn0 = (va >> (NORMAL_PAGE_SHIFT + PPN_BITS*0)) & ((1<<PPN_BITS)-1);
   
    // first level
    PTE *pgd= (PTE*)pgdir;
    
    if(pgd[vpn2] ==0){
        set_pfn(&pgd[vpn2],kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
        set_attribute(&pgd[vpn2],
                      _PAGE_PRESENT);
        clear_pgdir(pa2kva(get_pa(pgd[vpn2])));
    }

    // middle level
    PTE *pmd = (PTE*)pa2kva(get_pa(pgd[vpn2]));

    if(pmd[vpn1] ==0){
        set_pfn(&pmd[vpn1],kva2pa(allocPage(1))>> NORMAL_PAGE_SHIFT);
        set_attribute(&pmd[vpn1],
                      _PAGE_PRESENT);
        clear_pgdir(pa2kva(get_pa(pmd[vpn1])));
    }
    
    // third level
    PTE *pte = (PTE*)pa2kva(get_pa(pmd[vpn1]));
    if(pte[vpn0] ==0){ 
    set_pfn(&pte[vpn0], 
            kva2pa(uva_allocPage(1,(va>>NORMAL_PAGE_SHIFT)<<NORMAL_PAGE_SHIFT))>>NORMAL_PAGE_SHIFT);
    }
    // 设置页表项权限：读、写、执行、用户态、访问位、脏位
    set_attribute(&pte[vpn0],
        _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE | _PAGE_EXEC |
        _PAGE_ACCESSED | _PAGE_DIRTY | _PAGE_USER);

    return pa2kva(get_pa(pte[vpn0]));
}


uintptr_t shm_page_get(int key)
{
    // TODO [P4-task4] shm_page_get:
}

void shm_page_dt(uintptr_t addr)
{
    // TODO [P4-task4] shm_page_dt:
}
