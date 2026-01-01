#include <assert.h>
#include <os/fs.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <os/string.h>
#include <pgtable.h>
#include <printk.h>
#include <screen.h>

static fdesc_t fdesc_array[NUM_FDESCS];
static superblock_t superblock;

// Reserve a fixed number of sectors after the kernel image for swap.
// NOTE: tools/createimage.c pads SWAP_SIZE=1000 sectors.
#define FS_SWAP_RESERVED_SECTORS 1000u

static uint64_t fs_base_sector;

static inline uint64_t fs_sector_base(void)
{
    if (fs_base_sector == 0) {
        fs_base_sector = image_end_sec + FS_SWAP_RESERVED_SECTORS;
    }
    return fs_base_sector;
}

// A simple one-block buffer (no disk cache).
static char disk_block_buf[DISK_BLOCK_SIZE] __attribute__((aligned(16)));

static void read_disk(uint32_t offset, char *data, int len);
static void write_disk(uint32_t offset, const char *data, int len);
static char *read_disk_block(uint32_t offset);
static void init_map(uint32_t offset, uint32_t size);
static void init_inode(void);
static void add_dentry(uint32_t dir_inode_off, uint32_t inum, const char *name);
static uint32_t internal_mkdir(uint32_t parent_inum, const char *name);
static uint32_t alloc_inode(uint32_t *out_inum);
static uint32_t alloc_block(void);
static uint32_t get_inode_offset(uint32_t inum);
static void parse_inode_ptr(axis_t *pos, uint64_t byte_off);
static uint32_t get_block(inode_t *inode, uint32_t inode_off, uint32_t byte_off);

static void print_superblock(superblock_t *superblock)
{
	printk("[FS] magic : 0x%lX\n", superblock->magic_number);
	printk("[FS] size : 0x%lXMB\n", superblock->size / 1024 / 1024);
	printk("[FS] block map offset : 0x%lX\n", superblock->block_map_offset);
	printk("[FS] inode map offset : 0x%lX\n", superblock->inode_map_offset);
	printk("[FS] inode offset : 0x%lX\n", superblock->inode_offset);
	printk("[FS] data offset : 0x%lX\n", superblock->data_offset);
	printk("[FS] inode size : 0x%lXB, dir entry size : 0x%lXB\n",
	       sizeof(inode_t));
}

static void init_map(uint32_t offset, uint32_t size)
{
	for (uint32_t i = 0; i < size; i += DISK_BLOCK_SIZE) {
		write_disk(offset + i, NULL, DISK_BLOCK_SIZE);
	}
}

static void init_inode(void)
{
	init_map(superblock.inode_offset, superblock.inode_size);
	internal_mkdir(0, "");
}

int do_mkfs(int force_flag)
{
	screen_move_cursor(0, 3);
	printk("[FS] Start filesystem!\n");

	(void)fs_sector_base();
	char *super_block = read_disk_block(0);
	memcpy((uint8_t *)&superblock, (uint8_t *)super_block, sizeof(superblock_t));

	if (!force_flag && superblock.magic_number == SUPERBLOCK_MAGIC) {
		printk("[FS] Getting superblock...\n");
		print_superblock(&superblock);
		printk("[FS] finished!\n");
		return 0;
	}

	printk("[FS] Create new filesystem...\n");
	printk("[FS] Setting superblock...\n");
	memset(&superblock, 0, sizeof(superblock_t));
	superblock.magic_number = SUPERBLOCK_MAGIC;
	superblock.size = FS_SIZE;

	superblock.block_map_offset = DISK_BLOCK_SIZE;
	superblock.block_map_size = BLOCK_MAP_SIZE;
	superblock.inode_map_offset = superblock.block_map_offset + superblock.block_map_size;
	superblock.inode_map_size = INODE_MAP_SIZE;

	superblock.inode_offset = superblock.inode_map_offset + superblock.inode_map_size;
	superblock.inode_size = sizeof(inode_t) * 8 * superblock.inode_map_size;
	superblock.data_offset = superblock.inode_offset + superblock.inode_size;
	superblock.data_size = DISK_BLOCK_SIZE * 8 * superblock.block_map_size;

	write_disk(0, (char *)&superblock, sizeof(superblock_t));
	print_superblock(&superblock);
	printk("[FS] Setting block map...\n");
	init_map(superblock.block_map_offset, superblock.block_map_size);

	printk("[FS] Setting inode map...\n");
	init_map(superblock.inode_map_offset, superblock.inode_map_size);

	printk("[FS] Setting inodes...\n");
	init_inode();

	printk("[FS] finished!\n");
	return 0;
}

int do_statfs(void)
{
    // TODO [P6-task1]: Implement do_statfs

    return 0;  // do_statfs succeeds
}

int do_cd(char *path)
{
    // TODO [P6-task1]: Implement do_cd

    return 0;  // do_cd succeeds
}

int do_mkdir(char *path)
{
    // TODO [P6-task1]: Implement do_mkdir

    return 0;  // do_mkdir succeeds
}

int do_rmdir(char *path)
{
    // TODO [P6-task1]: Implement do_rmdir

    return 0;  // do_rmdir succeeds
}

int do_ls(char *path, int option)
{
    // TODO [P6-task1]: Implement do_ls
    // Note: argument 'option' serves for 'ls -l' in A-core

    return 0;  // do_ls succeeds
}

int do_open(char *path, int mode)
{
    // TODO [P6-task2]: Implement do_open

    return 0;  // return the id of file descriptor
}

int do_read(int fd, char *buff, int length)
{
    // TODO [P6-task2]: Implement do_read

    return 0;  // return the length of trully read data
}

int do_write(int fd, char *buff, int length)
{
    // TODO [P6-task2]: Implement do_write

    return 0;  // return the length of trully written data
}

int do_close(int fd)
{
    // TODO [P6-task2]: Implement do_close

    return 0;  // do_close succeeds
}

int do_ln(char *src_path, char *dst_path)
{
    // TODO [P6-task2]: Implement do_ln

    return 0;  // do_ln succeeds 
}

int do_rm(char *path)
{
    // TODO [P6-task2]: Implement do_rm

    return 0;  // do_rm succeeds 
}

int do_lseek(int fd, int offset, int whence)
{
    // TODO [P6-task2]: Implement do_lseek

    return 0;  // the resulting offset location from the beginning of the file
}

// ============================================================
// No-cache disk I/O helpers
// ============================================================

static char *read_disk_block(uint32_t offset)
{
	uint64_t sector = fs_sector_base() + offset / SECTOR_SIZE;
	sector -= sector % (DISK_BLOCK_SIZE / SECTOR_SIZE);
	bios_sd_read((unsigned)(uintptr_t)disk_block_buf, DISK_BLOCK_SIZE / SECTOR_SIZE,
	            (unsigned)sector);
	return disk_block_buf;
}

static void read_disk(uint32_t offset, char *data, int len)
{
	while (len > 0) {
		char *buf = read_disk_block(offset);
		uint32_t block_off = offset % DISK_BLOCK_SIZE;
		uint32_t n = DISK_BLOCK_SIZE - block_off;
		if ((int)n > len) n = (uint32_t)len;
		memcpy(data, buf + block_off, n);
		offset += n;
		data += n;
		len -= (int)n;
	}
}

static void write_disk(uint32_t offset, const char *data, int len)
{
	while (len > 0) {
		uint64_t sector = fs_sector_base() + offset / SECTOR_SIZE;
		sector -= sector % (DISK_BLOCK_SIZE / SECTOR_SIZE);
		uint32_t block_base_off = (offset / DISK_BLOCK_SIZE) * DISK_BLOCK_SIZE;

		// read-modify-write whole block
		bios_sd_read((unsigned)(uintptr_t)disk_block_buf,
		            DISK_BLOCK_SIZE / SECTOR_SIZE, (unsigned)sector);

		uint32_t block_off = offset % DISK_BLOCK_SIZE;
		uint32_t n = DISK_BLOCK_SIZE - block_off;
		if ((int)n > len) n = (uint32_t)len;
		if (data) {
			memcpy(disk_block_buf + block_off, data, n);
			data += n;
		} else {
			bzero(disk_block_buf + block_off, n);
		}

		bios_sd_write((unsigned)(uintptr_t)disk_block_buf,
		             DISK_BLOCK_SIZE / SECTOR_SIZE, (unsigned)sector);

		offset = block_base_off + block_off + n;
		len -= (int)n;
	}
}

// ============================================================
// Minimal inode/block management for mkfs
// ============================================================

static uint32_t alloc_inode(uint32_t *out_inum)
{
	for (uint32_t map_off = 0; map_off < superblock.inode_map_size; map_off += DISK_BLOCK_SIZE) {
		char *imap = read_disk_block(superblock.inode_map_offset + map_off);
		for (uint32_t j = 0; j < DISK_BLOCK_SIZE; ++j) {
			for (uint32_t k = 0; k < 8; ++k) {
				if ((imap[j] & (1u << k)) != 0) continue;
				char v = (char)(imap[j] | (1u << k));
				write_disk(superblock.inode_map_offset + map_off + j, &v, 1);

				uint32_t inode_idx = (map_off + j) * 8 + k;
				uint32_t inode_off = superblock.inode_offset + inode_idx * sizeof(inode_t);

				inode_t inode;
				memset(&inode, 0, sizeof(inode_t));
				inode.inum = inode_idx + 1;
				inode.link_num = 1;
				write_disk(inode_off, (char *)&inode, sizeof(inode_t));

				if (out_inum) *out_inum = inode.inum;
				return inode_off;
			}
		}
	}
	return 0;
}

static uint32_t alloc_block(void)
{
	for (uint32_t map_off = 0; map_off < superblock.block_map_size; map_off += DISK_BLOCK_SIZE) {
		char *bmap = read_disk_block(superblock.block_map_offset + map_off);
		for (uint32_t j = 0; j < DISK_BLOCK_SIZE; ++j) {
			for (uint32_t k = 0; k < 8; ++k) {
				if ((bmap[j] & (1u << k)) != 0) continue;
				char v = (char)(bmap[j] | (1u << k));
				write_disk(superblock.block_map_offset + map_off + j, &v, 1);

				uint32_t block_idx = (map_off + j) * 8 + k;
				uint32_t block_off = superblock.data_offset + block_idx * DISK_BLOCK_SIZE;
				write_disk(block_off, NULL, DISK_BLOCK_SIZE);
				return block_off;
			}
		}
	}
	return 0;
}

static void parse_inode_ptr(axis_t *pos, uint64_t byte_off)
{
	uint64_t ptr = byte_off;
	pos->axis[0] = pos->axis[1] = pos->axis[2] = pos->axis[3] = 0;

	if (ptr < 7ull * DISK_BLOCK_SIZE) {
		pos->axis[0] = (uint32_t)(ptr / DISK_BLOCK_SIZE);
		return;
	}
	ptr -= 7ull * DISK_BLOCK_SIZE;

	if (ptr < 3ull * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE) {
		pos->axis[0] = (uint32_t)(ptr / (DISK_BLOCK_SIZE * DISK_BLOCK_SIZE)) + 7;
		ptr %= (uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE;
		pos->axis[1] = (uint32_t)(ptr / DISK_BLOCK_SIZE);
		return;
	}
	ptr -= 3ull * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE;

	if (ptr < 2ull * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE) {
		pos->axis[0] = (uint32_t)(ptr /
		                         ((uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE)) +
		              10;
		ptr %= (uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE;
		pos->axis[1] = (uint32_t)(ptr / ((uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE));
		ptr %= (uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE;
		pos->axis[2] = (uint32_t)(ptr / DISK_BLOCK_SIZE);
		return;
	}
	ptr -= 2ull * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE;

	// triple-indirect
	pos->axis[0] = 12;
	pos->axis[1] = (uint32_t)(ptr /
		                 ((uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE));
	ptr %= (uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE * DISK_BLOCK_SIZE;
	pos->axis[2] = (uint32_t)(ptr / ((uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE));
	ptr %= (uint64_t)DISK_BLOCK_SIZE * DISK_BLOCK_SIZE;
	pos->axis[3] = (uint32_t)(ptr / DISK_BLOCK_SIZE);
}

static uint32_t get_block(inode_t *inode, uint32_t inode_off, uint32_t byte_off)
{
	axis_t pos;
	parse_inode_ptr(&pos, byte_off);
	assert(pos.axis[0] < DATA_PTR_NUM);

	if (inode->data_ptr[pos.axis[0]] == 0) {
		inode->data_ptr[pos.axis[0]] = alloc_block();
		assert(inode->data_ptr[pos.axis[0]] != 0);
		write_disk(inode_off, (char *)inode, sizeof(inode_t));
	}

	if (pos.axis[0] < 7) {
		return inode->data_ptr[pos.axis[0]];
	}

	uint32_t l1 = 0;
	read_disk(inode->data_ptr[pos.axis[0]] + pos.axis[1] * sizeof(uint32_t), (char *)&l1,
	          sizeof(uint32_t));
	if (l1 == 0) {
		l1 = alloc_block();
		assert(l1 != 0);
		write_disk(inode->data_ptr[pos.axis[0]] + pos.axis[1] * sizeof(uint32_t), (char *)&l1,
		           sizeof(uint32_t));
	}
	if (pos.axis[0] < 10) {
		return l1;
	}

	uint32_t l2 = 0;
	read_disk(l1 + pos.axis[2] * sizeof(uint32_t), (char *)&l2, sizeof(uint32_t));
	if (l2 == 0) {
		l2 = alloc_block();
		assert(l2 != 0);
		write_disk(l1 + pos.axis[2] * sizeof(uint32_t), (char *)&l2, sizeof(uint32_t));
	}
	if (pos.axis[0] < 12) {
		return l2;
	}

	uint32_t l3 = 0;
	read_disk(l2 + pos.axis[3] * sizeof(uint32_t), (char *)&l3, sizeof(uint32_t));
	if (l3 == 0) {
		l3 = alloc_block();
		assert(l3 != 0);
		write_disk(l2 + pos.axis[3] * sizeof(uint32_t), (char *)&l3, sizeof(uint32_t));
	}
	return l3;
}

static void add_dentry(uint32_t dir_inode_off, uint32_t inum, const char *name)
{
	inode_t inode;
	read_disk(dir_inode_off, (char *)&inode, sizeof(inode_t));

	uint32_t block_off = get_block(&inode, dir_inode_off, inode.size);
	dentry_t d;
	memset(&d, 0, sizeof(dentry_t));
	d.inum = inum;
	strcpy(d.name, name);
	write_disk(block_off + (inode.size % DISK_BLOCK_SIZE), (char *)&d, sizeof(dentry_t));

	inode.size += sizeof(dentry_t);
	write_disk(dir_inode_off, (char *)&inode, sizeof(inode_t));
}

static uint32_t get_inode_offset(uint32_t inum)
{
	for (uint32_t off = 0; off < superblock.inode_size; off += DISK_BLOCK_SIZE) {
		char *inode_buf = read_disk_block(superblock.inode_offset + off);
		for (uint32_t j = 0; j + sizeof(inode_t) <= DISK_BLOCK_SIZE; j += sizeof(inode_t)) {
			inode_t *p = (inode_t *)(inode_buf + j);
			if (p->inum == inum) {
				return superblock.inode_offset + off + j;
			}
		}
	}
	return 0;
}

static uint32_t internal_mkdir(uint32_t parent_inum, const char *name)
{
	uint32_t new_inum = 0;
	uint32_t inode_off = alloc_inode(&new_inum);
	assert(inode_off != 0);

	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));
	inode.mode = 1;
	inode.link_num = 2;
	inode.size = 0;
	write_disk(inode_off, (char *)&inode, sizeof(inode_t));

	add_dentry(inode_off, new_inum, ".");
	if (parent_inum != 0) {
		add_dentry(inode_off, parent_inum, "..");
		uint32_t parent_off = get_inode_offset(parent_inum);
		assert(parent_off != 0);
		add_dentry(parent_off, new_inum, name);
	} else {
		add_dentry(inode_off, new_inum, "..");
	}
	return new_inum;
}
