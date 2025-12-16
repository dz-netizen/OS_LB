#include <os/mm.h>
#include <os/string.h>
#include <printk.h>
#include <assert.h>
#include <os/task.h>
#include <pgtable.h>

static ptr_t userMemCurr = FREEMEM_USER;

// NOTE: A/C-core
static ptr_t kernMemCurr = FREEMEM_KERNEL;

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


uintptr_t shm_page_get(int key)
{
    // TODO [P4-task4] shm_page_get:
}

void shm_page_dt(uintptr_t addr)
{
    // TODO [P4-task4] shm_page_dt:
}
