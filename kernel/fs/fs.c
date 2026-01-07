#include <assert.h>
#include <os/fs.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <os/sched.h>
#include <os/string.h>
#include <pgtable.h>
#include <printk.h>
#include <screen.h>
#include <os/smp.h>

static fdesc_t fdesc_array[NUM_FDESCS];
static superblock_t superblock;

// Minimal inode mode values used by this FS.
#define INODE_MODE_FILE 0u
#define INODE_MODE_DIR  1u

// Minimal current working directory (inum). Root directory is inum=1.
static uint32_t cwd_inum = 1;

#define PATH_BUF_SIZE 256

// Reserve a fixed number of sectors after the kernel image for swap.
// NOTE: tools/createimage.c pads SWAP_SIZE=1000 sectors.
#define FS_SWAP_RESERVED_SECTORS 1000u

// Must match tools/createimage.c: FS_SIZE (sectors)
// FS_SIZE in os/fs.h is bytes.
#define FS_PARTITION_BYTES   ((uint32_t)FS_SIZE)
#define FS_PARTITION_SECTORS (FS_PARTITION_BYTES / SECTOR_SIZE)

static uint64_t fs_base_sector;

static inline uint64_t fs_sector_base(void)
{
    if (fs_base_sector == 0) {
        fs_base_sector = image_end_sec + FS_SWAP_RESERVED_SECTORS;
    }
    return fs_base_sector;
}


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

static uint32_t find_in_dir(uint32_t dir_inum, const char *name, uint16_t mode);
static uint32_t resolve_path(uint32_t start_inum, const char *path, uint16_t want_mode);
static int split_parent_child(uint32_t start_inum, const char *path, uint32_t *out_parent, char *out_name,
	                     uint32_t out_name_size);
static int internal_ls(uint32_t dir_inum, int detailed);
static uint32_t get_block_ro(const inode_t *inode, uint32_t byte_off);

static int del_dentry(uint32_t dir_inum, uint32_t target_inum, const char *name);
static void free_block(uint32_t block_off);
static void free_indirect_block(uint32_t block_off, int level);
static void free_inode(uint32_t inum);

static inline uint32_t align_up_u32(uint32_t x, uint32_t a)
{
	return (x + a - 1u) / a * a;
}

static void print_superblock(superblock_t *superblock)
{
	printk("[FS] magic : 0x%lX\n", superblock->magic_number);
	printk("[FS] size : 0x%lXMB\n", superblock->size / 1024 / 1024);
	printk("[FS] block map offset : 0x%lX\n", superblock->block_map_offset);
	printk("[FS] block map size : 0x%lX\n", superblock->block_map_size);
	printk("[FS] inode map offset : 0x%lX\n", superblock->inode_map_offset);
	printk("[FS] inode map size : 0x%lX\n", superblock->inode_map_size);
	printk("[FS] inode offset : 0x%lX\n", superblock->inode_offset);
	printk("[FS] inode size : 0x%lX\n", superblock->inode_size);
	printk("[FS] data offset : 0x%lX\n", superblock->data_offset);
	printk("[FS] data size : 0x%lX\n", superblock->data_size);
	printk("[FS] inode_t size : 0x%lXByte, dentry_t size : 0x%lX Byte\n",
	       sizeof(inode_t), sizeof(dentry_t));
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
	screen_move_cursor(0, 1);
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
	// The disk image reserves a fixed FS partition (see tools/createimage.c).
	superblock.size = FS_PARTITION_BYTES;

	// Layout (all sizes are bytes, aligned to DISK_BLOCK_SIZE):
	// [superblock: 1 block]
	// [block bitmap]
	// [inode bitmap]
	// [inode table]
	// [data blocks]
	// Keep bitmap sizes consistent with os/fs.h (BLOCK_MAP_SIZE/INODE_MAP_SIZE).
	superblock.block_map_offset = DISK_BLOCK_SIZE;
	superblock.block_map_size = align_up_u32(BLOCK_MAP_SIZE, DISK_BLOCK_SIZE);

	superblock.inode_map_offset = superblock.block_map_offset + superblock.block_map_size;
	superblock.inode_map_size = align_up_u32(INODE_MAP_SIZE, DISK_BLOCK_SIZE);

	superblock.inode_offset = superblock.inode_map_offset + superblock.inode_map_size;
	// inode table holds one inode per inode bitmap bit.
	superblock.inode_size = align_up_u32((uint32_t)(sizeof(inode_t) * 8u * superblock.inode_map_size),
	                                   DISK_BLOCK_SIZE);

	superblock.data_offset = superblock.inode_offset + superblock.inode_size;
	if (superblock.data_offset >= superblock.size) {
		printk("[FS] ERROR: FS partition too small (data_offset=0x%lx size=0x%lx)\n",
		       superblock.data_offset, superblock.size);
		return -1;
	}
	// Data region is limited both by the remaining partition space and the block bitmap capacity.
	uint32_t max_data_by_partition = (uint32_t)(superblock.size - superblock.data_offset);
	max_data_by_partition = (max_data_by_partition / DISK_BLOCK_SIZE) * DISK_BLOCK_SIZE;
	uint32_t max_data_by_bmap = (uint32_t)(DISK_BLOCK_SIZE * 8u * superblock.block_map_size);
	max_data_by_bmap = (max_data_by_bmap / DISK_BLOCK_SIZE) * DISK_BLOCK_SIZE;
	superblock.data_size = (max_data_by_partition < max_data_by_bmap) ? max_data_by_partition : max_data_by_bmap;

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
	print_superblock(&superblock);
	uint32_t inode_capacity = (uint32_t)(superblock.inode_size / sizeof(inode_t));
	uint32_t block_capacity = (uint32_t)(superblock.data_size / DISK_BLOCK_SIZE);
	uint32_t used_inode = 0;
	uint32_t used_block = 0;

	for (uint32_t i = 0; i < superblock.inode_map_size; i += DISK_BLOCK_SIZE) {
		char *inode_map_buf = read_disk_block(superblock.inode_map_offset + i);
		for (uint32_t j = 0; j < DISK_BLOCK_SIZE; ++j) {
			for (uint32_t k = 0; k < 8; ++k) {
				uint32_t idx = (i + j) * 8u + k;
				if (idx >= inode_capacity) {
					goto inode_done;
				}
				if ((inode_map_buf[j] & (1u << k)) != 0) {
					++used_inode;
				}
			}
		}
	}
	inode_done:

	for (uint32_t i = 0; i < superblock.block_map_size; i += DISK_BLOCK_SIZE) {
		char *block_map_buf = read_disk_block(superblock.block_map_offset + i);
		for (uint32_t j = 0; j < DISK_BLOCK_SIZE; ++j) {
			for (uint32_t k = 0; k < 8; ++k) {
				uint32_t idx = (i + j) * 8u + k;
				if (idx >= block_capacity) {
					goto block_done;
				}
				if ((block_map_buf[j] & (1u << k)) != 0) {
					++used_block;
				}
			}
		}
	}
	block_done:

	printk("inode used : %d/%d\n", used_inode, inode_capacity);
	printk("block used : %d/%d\n", used_block, block_capacity);
	return 0;
}

int do_cd(char *path)
{
	if (path == NULL || path[0] == '\0') {
		cwd_inum = 1;
		return 0;
	}

	uint32_t start = (path[0] == '/') ? 1u : cwd_inum;
	uint32_t target = resolve_path(start, path, INODE_MODE_DIR);
	if (target == 0) {
		printk("cd: Can not find %s\n", path);
		return -1;
	}
	cwd_inum = target;
	return 0;
}

int do_mkdir(char *path)
{
	if (path == NULL) {
		return -1;
	}

	char path_bak[PATH_BUF_SIZE];
	strncpy(path_bak, path, PATH_BUF_SIZE - 1);
	path_bak[PATH_BUF_SIZE - 1] = '\0';

	uint32_t start = (path[0] == '/') ? 1u : cwd_inum;
	uint32_t parent_inum = 0;
	char name[DENTRY_NAME_SIZE];
	if (split_parent_child(start, path, &parent_inum, name, sizeof(name)) != 0) {
		printk("mkdir: invalid path %s\n", path_bak);
		return -1;
	}
	if (parent_inum == 0 || name[0] == '\0') {
		printk("mkdir: invalid path %s\n", path_bak);
		return -1;
	}

	// already exists?
	uint32_t existing = find_in_dir(parent_inum, name, INODE_MODE_DIR);
	if (existing != 0) {
		printk("mkdir: %s File exists\n", path_bak);
		return -1;
	}

	internal_mkdir(parent_inum, name);
	return 0;
}

int do_rmdir(char *path)
{
	if (path == NULL || path[0] == '\0') {
		printk("rmdir: Can not find %s\n", path ? path : "");
		return -1;
	}

	char path_bak[PATH_BUF_SIZE];
	strncpy(path_bak, path, PATH_BUF_SIZE - 1);
	path_bak[PATH_BUF_SIZE - 1] = '\0';

	uint32_t start = (path[0] == '/') ? 1u : cwd_inum;
	uint32_t parent_inum = 0;
	char name[DENTRY_NAME_SIZE];
	if (split_parent_child(start, path, &parent_inum, name, sizeof(name)) != 0) {
		printk("rmdir: Can not find %s\n", path_bak);
		return -1;
	}
	if (parent_inum == 0 || name[0] == '\0') {
		printk("rmdir: Can not find %s\n", path_bak);
		return -1;
	}
	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		printk("rmdir: failed to remove %s: invalid name\n", path_bak);
		return -1;
	}

	uint32_t target_inum = find_in_dir(parent_inum, name, INODE_MODE_DIR);
	if (target_inum == 0) {
		printk("rmdir: Can not find %s\n", path_bak);
		return -1;
	}
	if (target_inum == 1) {
		printk("rmdir: failed to remove %s: Permission denied\n", path_bak);
		return -1;
	}
	if (target_inum == cwd_inum) {
		printk("rmdir: failed to remove %s: Danger action\n", path_bak);
		return -1;
	}

	uint32_t target_off = get_inode_offset(target_inum);
	if (target_off == 0) {
		printk("rmdir: Can not find %s\n", path_bak);
		return -1;
	}
	inode_t inode;
	read_disk(target_off, (char *)&inode, sizeof(inode_t));
	if (inode.mode != INODE_MODE_DIR) {
		printk("rmdir: failed to remove %s: Not a directory\n", path_bak);
		return -1;
	}
	if (inode.size > 2u * sizeof(dentry_t)) {
		printk("rmdir: failed to remove %s: Directory not empty\n", path_bak);
		return -1;
	}

	if (del_dentry(parent_inum, target_inum, name) != 0) {
		printk("rmdir: Can not find %s\n", path_bak);
		return -1;
	}

	free_inode(target_inum);
	return 0;
}

// ============================================================
// Remove/free helpers (minimal; used by rmdir)
// ============================================================

static int del_dentry(uint32_t dir_inum, uint32_t target_inum, const char *name)
{
	uint32_t dir_off = get_inode_offset(dir_inum);
	if (dir_off == 0 || name == NULL) {
		return -1;
	}

	inode_t dir_inode;
	read_disk(dir_off, (char *)&dir_inode, sizeof(inode_t));
	if (dir_inode.mode != INODE_MODE_DIR || dir_inode.size < sizeof(dentry_t)) {
		return -1;
	}

	uint32_t last_ptr = dir_inode.size - sizeof(dentry_t);
	dentry_t last;
	uint32_t last_block = get_block(&dir_inode, dir_off, last_ptr);
	read_disk(last_block + (last_ptr % DISK_BLOCK_SIZE), (char *)&last, sizeof(dentry_t));

	uint32_t block_off = 0;
	for (uint32_t ptr = 0; ptr < dir_inode.size; ptr += sizeof(dentry_t)) {
		dentry_t d;
		if ((ptr % DISK_BLOCK_SIZE) == 0) {
			block_off = get_block(&dir_inode, dir_off, ptr);
		}
		read_disk(block_off + (ptr % DISK_BLOCK_SIZE), (char *)&d, sizeof(dentry_t));
		if (d.inum != target_inum) {
			continue;
		}
		if (strcmp(d.name, name) != 0) {
			continue;
		}
		// overwrite with last entry
		write_disk(block_off + (ptr % DISK_BLOCK_SIZE), (char *)&last, sizeof(dentry_t));
		dir_inode.size -= sizeof(dentry_t);
		write_disk(dir_off, (char *)&dir_inode, sizeof(inode_t));
		return 0;
	}
	return -1;
}

static void free_block(uint32_t block_off)
{
	if (block_off < superblock.data_offset) {
		return;
	}
	uint32_t block_idx = (block_off - superblock.data_offset) / DISK_BLOCK_SIZE;
	uint32_t byte_off = superblock.block_map_offset + block_idx / 8u;
	uint32_t bit = block_idx % 8u;
	char v;
	read_disk(byte_off, &v, 1);
	v = (char)(v & (char)(~(1u << bit)));
	write_disk(byte_off, &v, 1);
}

static void free_indirect_block(uint32_t block_off, int level)
{
	if (block_off == 0) {
		return;
	}
	if (level <= 0) {
		free_block(block_off);
		return;
	}
	char *buf = read_disk_block(block_off);
	uint32_t *ptrs = (uint32_t *)buf;
	uint32_t n = DISK_BLOCK_SIZE / sizeof(uint32_t);
	for (uint32_t i = 0; i < n; i++) {
		uint32_t p = ptrs[i];
		if (p == 0) {
			continue;
		}
		if (level == 1) {
			free_block(p);
		} else {
			free_indirect_block(p, level - 1);
		}
	}
	free_block(block_off);
}

static void free_inode(uint32_t inum)
{
	uint32_t inode_off = get_inode_offset(inum);
	if (inode_off == 0) {
		return;
	}
	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));

	// Free data blocks.
	for (uint32_t i = 0; i < DATA_PTR_NUM; i++) {
		uint32_t p = inode.data_ptr[i];
		if (p == 0) {
			continue;
		}
		if (i < 7) {
			free_block(p);
		} else if (i < 10) {
			free_indirect_block(p, 1);
		} else if (i < 12) {
			free_indirect_block(p, 2);
		} else {
			free_indirect_block(p, 3);
		}
		inode.data_ptr[i] = 0;
	}

	// Clear inode bitmap.
	uint32_t inode_idx = (inum == 0) ? 0 : (inum - 1u);
	uint32_t byte_off = superblock.inode_map_offset + inode_idx / 8u;
	uint32_t bit = inode_idx % 8u;
	char v;
	read_disk(byte_off, &v, 1);
	v = (char)(v & (char)(~(1u << bit)));
	write_disk(byte_off, &v, 1);

	// Clear inode record.
	memset(&inode, 0, sizeof(inode_t));
	write_disk(inode_off, (char *)&inode, sizeof(inode_t));
}

int do_ls(char *path, int option)
{
	uint32_t start = cwd_inum;
	uint32_t target = 0;

	if (path == NULL || path[0] == '\0') {
		target = start;
	} else {
		start = (path[0] == '/') ? 1u : cwd_inum;
		target = resolve_path(start, path, INODE_MODE_DIR);
		if (target == 0) {
			printk("ls: Can not find %s\n", path);
			return -1;
		}
	}

	internal_ls(target, option != 0);
	return 0;
}

int do_touch(char *path)
{
	if (path == NULL || path[0] == '\0') {
		printk("touch: invalid path\n");
		return -1;
	}

	char path_bak[PATH_BUF_SIZE];
	strncpy(path_bak, path, PATH_BUF_SIZE - 1);
	path_bak[PATH_BUF_SIZE - 1] = '\0';

	uint32_t start = (path[0] == '/') ? 1u : cwd_inum;
	uint32_t parent_inum = 0;
	char name[DENTRY_NAME_SIZE];
	if (split_parent_child(start, path, &parent_inum, name, sizeof(name)) != 0) {
		printk("touch: Can not find %s\n", path_bak);
		return -1;
	}
	if (parent_inum == 0 || name[0] == '\0') {
		printk("touch: Can not find %s\n", path_bak);
		return -1;
	}
	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		printk("touch: invalid name\n");
		return -1;
	}

	// If exists as a file, succeed.
	uint32_t existing = find_in_dir(parent_inum, name, INODE_MODE_FILE);
	if (existing != 0) {
		return 0;
	}
	// If exists as a directory, error.
	if (find_in_dir(parent_inum, name, INODE_MODE_DIR) != 0) {
		printk("touch: %s File exists\n", path_bak);
		return -1;
	}

	uint32_t new_inum = 0;
	uint32_t inode_off = alloc_inode(&new_inum);
	if (inode_off == 0) {
		printk("touch: No space\n");
		return -1;
	}

	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));
	inode.mode = INODE_MODE_FILE;
	inode.link_num = 1;
	inode.size = 0;
	write_disk(inode_off, (char *)&inode, sizeof(inode_t));

	uint32_t parent_off = get_inode_offset(parent_inum);
	if (parent_off == 0) {
		return -1;
	}
	add_dentry(parent_off, new_inum, name);
	return 0;
}

int do_cat(char *path)
{
	if (path == NULL || path[0] == '\0') {
		printk("cat: invalid path\n");
		return -1;
	}
	uint32_t start = (path[0] == '/') ? 1u : cwd_inum;
	uint32_t inum = resolve_path(start, path, INODE_MODE_FILE);
	if (inum == 0) {
		printk("cat: Can not find %s\n", path);
		return -1;
	}
	uint32_t inode_off = get_inode_offset(inum);
	if (inode_off == 0) {
		printk("cat: Can not find %s\n", path);
		return -1;
	}
	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));
	if (inode.mode != INODE_MODE_FILE) {
		printk("cat: Can not find %s\n", path);
		return -1;
	}

	for (uint32_t off = 0; off < inode.size; off++) {
		uint32_t block_off = get_block_ro(&inode, off);
		if (block_off == 0) {
			break;
		}
		char ch;
		read_disk(block_off + (off % DISK_BLOCK_SIZE), &ch, 1);
		printk("%c", ch);
	}
	return 0;
}

// ============================================================
// mkdir/ls helpers
// ============================================================

static int is_sep(char c)
{
	return c == '/';
}

static const char *skip_seps(const char *p)
{
	while (p && is_sep(*p)) {
		p++;
	}
	return p;
}

// Copy next path component into out (NUL terminated). Return pointer to next char after component.
static const char *next_component(const char *p, char *out, uint32_t out_size)
{
	uint32_t n = 0;
	if (!p || !out || out_size == 0) {
		if (out && out_size > 0) {
			out[0] = '\0';
		}
		return NULL;
	}

	p = skip_seps(p);
	if (*p == '\0') {
		out[0] = '\0';
		return p;
	}

	while (*p != '\0' && !is_sep(*p)) {
		if (n + 1 < out_size) {
			out[n++] = *p;
		}
		p++;
	}
	out[n] = '\0';
	return p;
}

static uint32_t find_in_dir(uint32_t dir_inum, const char *name, uint16_t mode)
{
	if (dir_inum == 0 || name == NULL || name[0] == '\0') {
		return 0;
	}
	uint32_t dir_off = get_inode_offset(dir_inum);
	if (dir_off == 0) {
		return 0;
	}

	inode_t dir_inode;
	read_disk(dir_off, (char *)&dir_inode, sizeof(inode_t));
	uint32_t block_off = 0;
	for (uint32_t ptr = 0; ptr < dir_inode.size; ptr += sizeof(dentry_t)) {
		dentry_t d;
		if ((ptr % DISK_BLOCK_SIZE) == 0) {
			block_off = get_block(&dir_inode, dir_off, ptr);
		}
		read_disk(block_off + (ptr % DISK_BLOCK_SIZE), (char *)&d, sizeof(dentry_t));
		if (strcmp(name, d.name) != 0) {
			continue;
		}
		// If caller doesn't care, accept any.
		if (mode == (uint16_t)0xFFFFu) {
			return d.inum;
		}
		uint32_t inode_off = get_inode_offset(d.inum);
		if (inode_off == 0) {
			continue;
		}
		inode_t inode;
		read_disk(inode_off, (char *)&inode, sizeof(inode_t));
		if (inode.mode == mode) {
			return d.inum;
		}
	}
	return 0;
}

static uint32_t resolve_path(uint32_t start_inum, const char *path, uint16_t want_mode)
{
	if (path == NULL) {
		return 0;
	}
	if (path[0] == '\0') {
		return start_inum;
	}

	uint32_t cur = start_inum;
	const char *p = path;
	char name[DENTRY_NAME_SIZE];

	while (1) {
		p = next_component(p, name, sizeof(name));
		if (name[0] == '\0') {
			break;
		}
		if (strcmp(name, ".") == 0) {
			continue;
		}
		if (strcmp(name, "..") == 0) {
			uint32_t parent = find_in_dir(cur, "..", INODE_MODE_DIR);
			if (parent != 0) {
				cur = parent;
			}
			continue;
		}
		// For intermediate components, must be a directory.
		uint16_t mode = (*skip_seps(p) == '\0') ? want_mode : INODE_MODE_DIR;
		cur = find_in_dir(cur, name, mode);
		if (cur == 0) {
			return 0;
		}
	}
	return cur;
}

// Split path into (parent_inum, last_component_name).
static int split_parent_child(uint32_t start_inum, const char *path, uint32_t *out_parent, char *out_name,
	                     uint32_t out_name_size)
{
	if (!out_parent || !out_name || out_name_size == 0 || !path) {
		return -1;
	}
	*out_parent = 0;
	out_name[0] = '\0';

	const char *p = path;
	uint32_t cur = start_inum;
	uint32_t last_parent = 0;
	char name[DENTRY_NAME_SIZE];

	while (1) {
		p = next_component(p, name, sizeof(name));
		if (name[0] == '\0') {
			break;
		}
		if (strcmp(name, ".") == 0) {
			continue;
		}
		if (strcmp(name, "..") == 0) {
			uint32_t parent = find_in_dir(cur, "..", INODE_MODE_DIR);
			if (parent != 0) {
				cur = parent;
			}
			continue;
		}

		// Is this the last component?
		const char *after = skip_seps(p);
		if (after && *after == '\0') {
			last_parent = cur;
			strncpy(out_name, name, (int)out_name_size - 1);
			out_name[out_name_size - 1] = '\0';
			*out_parent = last_parent;
			return 0;
		}

		// Need to traverse into existing directory component.
		cur = find_in_dir(cur, name, INODE_MODE_DIR);
		if (cur == 0) {
			return -1;
		}
	}
	return -1;
}

static int internal_ls(uint32_t dir_inum, int detailed)
{
	uint32_t dir_off = get_inode_offset(dir_inum);
	if (dir_off == 0) {
		return -1;
	}
	inode_t inode;
	read_disk(dir_off, (char *)&inode, sizeof(inode_t));
	if (inode.mode != INODE_MODE_DIR) {
		return -1;
	}

	uint32_t block_off = 0;
	for (uint32_t ptr = 0; ptr < inode.size; ptr += sizeof(dentry_t)) {
		dentry_t d;
		if ((ptr % DISK_BLOCK_SIZE) == 0) {
			block_off = get_block(&inode, dir_off, ptr);
		}
		read_disk(block_off + (ptr % DISK_BLOCK_SIZE), (char *)&d, sizeof(dentry_t));
		if (d.name[0] == '\0') {
			continue;
		}
		if (detailed) {
			inode_t ent;
			uint32_t ent_off = get_inode_offset(d.inum);
			if (ent_off) {
				read_disk(ent_off, (char *)&ent, sizeof(inode_t));
				printk("%12s   inum : %4d   ln_num : %4d   size : 0x%08X\n",
				       d.name, d.inum, ent.link_num, ent.size);
			}
		} else {
			printk("   %s", d.name);
			if (((ptr / sizeof(dentry_t)) % 5 == 4) || (ptr + sizeof(dentry_t) >= inode.size)) {
				printk("\n");
			}
		}
	}
	return 0;
}

int do_open(char *path, int mode)
{
	if (path == NULL || path[0] == '\0') {
		printk("open: invalid path\n");
		return -1;
	}
	if (mode != O_RDONLY && mode != O_WRONLY && mode != O_RDWR) {
		printk("open: invalid mode\n");
		return -1;
	}

	uint32_t start = (path[0] == '/') ? 1u : cwd_inum;
	uint32_t inum = resolve_path(start, path, INODE_MODE_FILE);

	// Create file if not found and caller isn't read-only.
	if (inum == 0 && mode != O_RDONLY) {
		uint32_t parent_inum = 0;
		char name[DENTRY_NAME_SIZE];
		if (split_parent_child(start, path, &parent_inum, name, sizeof(name)) != 0 ||
		    parent_inum == 0 || name[0] == '\0') {
			printk("open: Can not find %s\n", path);
			return -1;
		}
		// If a directory with same name exists, fail.
		if (find_in_dir(parent_inum, name, INODE_MODE_DIR) != 0) {
			printk("open: %s File exists\n", path);
			return -1;
		}

		uint32_t new_inum = 0;
		uint32_t inode_off = alloc_inode(&new_inum);
		if (inode_off == 0) {
			printk("open: No space\n");
			return -1;
		}
		inode_t inode;
		read_disk(inode_off, (char *)&inode, sizeof(inode_t));
		inode.mode = INODE_MODE_FILE;
		inode.link_num = 1;
		inode.size = 0;
		write_disk(inode_off, (char *)&inode, sizeof(inode_t));

		uint32_t parent_off = get_inode_offset(parent_inum);
		if (parent_off == 0) {
			return -1;
		}
		add_dentry(parent_off, new_inum, name);
		inum = new_inum;
	}

	if (inum == 0) {
		printk("open: Can not find %s\n", path);
		return -1;
	}

	uint32_t pid = get_current_cpu_id();
	for (int i = 0; i < (int)NUM_FDESCS; i++) {
		if (fdesc_array[i].used) {
			continue;
		}
		fdesc_array[i].used = 1;
		fdesc_array[i].inum = inum;
		fdesc_array[i].owner_pid = pid;
		fdesc_array[i].mode = (uint32_t)mode;
		// Keep independent read/write offsets (matches rwfile test's expectation).
		fdesc_array[i].rpos = 0;
		fdesc_array[i].wpos = 0;
		return i + 1;
	}
	printk("open: No more fd\n");
	return -1;
}

int do_read(int fd, char *buff, int length)
{
	if (buff == NULL || length <= 0) {
		return 0;
	}
	int idx = fd - 1;
	if (idx < 0 || idx >= (int)NUM_FDESCS) {
		return -1;
	}
	uint32_t pid = get_current_cpu_id();
	if (!fdesc_array[idx].used || fdesc_array[idx].owner_pid != pid) {
		printk("read: you do not own this fd\n");
		return -1;
	}
	if (fdesc_array[idx].mode != O_RDONLY && fdesc_array[idx].mode != O_RDWR) {
		printk("read: bad fd access\n");
		return -1;
	}

	uint32_t inode_off = get_inode_offset(fdesc_array[idx].inum);
	if (inode_off == 0) {
		return -1;
	}
	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));
	uint32_t pos = fdesc_array[idx].rpos;
	if (pos >= inode.size) {
		return 0;
	}
	uint32_t remain = inode.size - pos;
	uint32_t to_read = (remain < (uint32_t)length) ? remain : (uint32_t)length;

	uint32_t done = 0;
	while (done < to_read) {
		uint32_t off = pos + done;
		uint32_t block_off = get_block_ro(&inode, off);
		uint32_t inblk = off % DISK_BLOCK_SIZE;
		uint32_t n = DISK_BLOCK_SIZE - inblk;
		uint32_t left = to_read - done;
		if (n > left) n = left;
		// Support sparse files: missing blocks read as zero.
		if (block_off == 0) {
			bzero(buff + done, n);
		} else {
			read_disk(block_off + inblk, buff + done, (int)n);
		}
		done += n;
	}

	fdesc_array[idx].rpos += done;
	return (int)done;
}

int do_write(int fd, char *buff, int length)
{
	if (buff == NULL || length <= 0) {
		return 0;
	}
	int idx = fd - 1;
	if (idx < 0 || idx >= (int)NUM_FDESCS) {
		return -1;
	}
	uint32_t pid = get_current_cpu_id();
	if (!fdesc_array[idx].used || fdesc_array[idx].owner_pid != pid) {
		printk("write: you do not own this fd\n");
		return -1;
	}
	if (fdesc_array[idx].mode != O_WRONLY && fdesc_array[idx].mode != O_RDWR) {
		printk("write: bad fd access\n");
		return -1;
	}

	uint32_t inode_off = get_inode_offset(fdesc_array[idx].inum);
	if (inode_off == 0) {
		return -1;
	}
	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));

	uint32_t pos = fdesc_array[idx].wpos;
	uint32_t done = 0;
	while (done < (uint32_t)length) {
		uint32_t off = pos + done;
		uint32_t block_off = get_block(&inode, inode_off, off);
		if (block_off == 0) {
			break;
		}
		uint32_t inblk = off % DISK_BLOCK_SIZE;
		uint32_t n = DISK_BLOCK_SIZE - inblk;
		uint32_t left = (uint32_t)length - done;
		if (n > left) n = left;
		write_disk(block_off + inblk, buff + done, (int)n);
		done += n;
	}

	fdesc_array[idx].wpos += done;
	if (fdesc_array[idx].wpos > inode.size) {
		inode.size = fdesc_array[idx].wpos;
		write_disk(inode_off, (char *)&inode, sizeof(inode_t));
	}
	return (int)done;
}

int do_close(int fd)
{
	int idx = fd - 1;
	if (idx < 0 || idx >= (int)NUM_FDESCS) {
		return -1;
	}
	uint32_t pid = get_current_cpu_id();
	if (!fdesc_array[idx].used || fdesc_array[idx].owner_pid != pid) {
		printk("close: you do not own this fd\n");
		return -1;
	}
	fdesc_array[idx].used = 0;
	fdesc_array[idx].inum = 0;
	fdesc_array[idx].owner_pid = 0;
	fdesc_array[idx].rpos = 0;
	fdesc_array[idx].wpos = 0;
	fdesc_array[idx].mode = 0;
	return 0;
}

int do_ln(char *src_path, char *dst_path)
{
	if (src_path == NULL || dst_path == NULL || src_path[0] == '\0' || dst_path[0] == '\0') {
		printk("ln: invalid path\n");
		return -1;
	}

	// Resolve source (must be a file)
	uint32_t src_start = (src_path[0] == '/') ? 1u : cwd_inum;
	uint32_t src_inum = resolve_path(src_start, src_path, INODE_MODE_FILE);
	if (src_inum == 0) {
		printk("ln: Can not find %s\n", src_path);
		return -1;
	}
	uint32_t src_off = get_inode_offset(src_inum);
	if (src_off == 0) {
		printk("ln: Can not find %s\n", src_path);
		return -1;
	}
	inode_t src_inode;
	read_disk(src_off, (char *)&src_inode, sizeof(inode_t));
	if (src_inode.mode != INODE_MODE_FILE) {
		printk("ln: Can not link directory %s\n", src_path);
		return -1;
	}

	// Destination parent + name
	uint32_t dst_start = (dst_path[0] == '/') ? 1u : cwd_inum;
	uint32_t parent_inum = 0;
	char name[DENTRY_NAME_SIZE];
	if (split_parent_child(dst_start, dst_path, &parent_inum, name, sizeof(name)) != 0 ||
	    parent_inum == 0 || name[0] == '\0') {
		printk("ln: Can not find %s\n", dst_path);
		return -1;
	}
	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		printk("ln: invalid name\n");
		return -1;
	}

	// Already exists?
	if (find_in_dir(parent_inum, name, (uint16_t)0xFFFFu) != 0) {
		printk("ln: %s File exists\n", dst_path);
		return -1;
	}

	uint32_t parent_off = get_inode_offset(parent_inum);
	if (parent_off == 0) {
		printk("ln: Can not find %s\n", dst_path);
		return -1;
	}
	add_dentry(parent_off, src_inum, name);

	// Increase link count
	src_inode.link_num++;
	write_disk(src_off, (char *)&src_inode, sizeof(inode_t));
	return 0;
}

int do_rm(char *path)
{
	if (path == NULL || path[0] == '\0') {
		printk("rm: invalid path\n");
		return -1;
	}

	uint32_t start = (path[0] == '/') ? 1u : cwd_inum;
	uint32_t parent_inum = 0;
	char name[DENTRY_NAME_SIZE];
	if (split_parent_child(start, path, &parent_inum, name, sizeof(name)) != 0 ||
	    parent_inum == 0 || name[0] == '\0') {
		printk("rm: Can not find %s\n", path);
		return -1;
	}
	if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
		printk("rm: invalid name\n");
		return -1;
	}

	uint32_t inum = find_in_dir(parent_inum, name, INODE_MODE_FILE);
	if (inum == 0) {
		// Distinguish directory error
	if (find_in_dir(parent_inum, name, INODE_MODE_DIR) != 0) {
			printk("rm: failed to remove %s: Is a directory\n", path);
			return -1;
		}
		printk("rm: Can not find %s\n", path);
		return -1;
	}

	if (del_dentry(parent_inum, inum, name) != 0) {
		printk("rm: Can not find %s\n", path);
		return -1;
	}

	uint32_t inode_off = get_inode_offset(inum);
	if (inode_off == 0) {
		return -1;
	}
	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));
	if (inode.link_num <= 1) {
		free_inode(inum);
	} else {
		inode.link_num--;
		write_disk(inode_off, (char *)&inode, sizeof(inode_t));
	}
	return 0;
}

int do_lseek(int fd, int offset, int whence)
{
	int idx = fd - 1;
	if (idx < 0 || idx >= (int)NUM_FDESCS) {
		return -1;
	}
	uint32_t pid = get_current_cpu_id();
	if (!fdesc_array[idx].used || fdesc_array[idx].owner_pid != pid) {
		printk("lseek: you do not own this fd\n");
		return -1;
	}

	uint32_t inode_off = get_inode_offset(fdesc_array[idx].inum);
	if (inode_off == 0) {
		return -1;
	}
	inode_t inode;
	read_disk(inode_off, (char *)&inode, sizeof(inode_t));

	int64_t base = 0;
	switch (whence) {
	case SEEK_SET:
		base = 0;
		break;
	case SEEK_CUR:
		// Use write position as the shared file offset.
		base = (int64_t)fdesc_array[idx].wpos;
		break;
	case SEEK_END:
		base = (int64_t)inode.size;
		break;
	default:
		printk("lseek: unknown whence\n");
		return -1;
	}

	int64_t newpos = base + (int64_t)offset;
	if (newpos < 0) {
		printk("lseek: error offset\n");
		return -1;
	}
	// Support large/sparse files: allow seeking beyond EOF.
	if (newpos > 0x7fffffffll) {
		printk("lseek: offset too large\n");
		return -1;
	}

	fdesc_array[idx].rpos = (uint32_t)newpos;
	fdesc_array[idx].wpos = (uint32_t)newpos;
	return (int)newpos;
}

// ============================================================
// No-cache disk I/O helpers
// ============================================================

static char *read_disk_block(uint32_t offset)
{
	uint64_t sector = fs_sector_base() + offset / SECTOR_SIZE;
	sector -= sector % (DISK_BLOCK_SIZE / SECTOR_SIZE);
	bios_sd_read((unsigned)kva2pa((uintptr_t)disk_block_buf),
	            DISK_BLOCK_SIZE / SECTOR_SIZE, (unsigned)sector);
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
		bios_sd_read((unsigned)kva2pa((uintptr_t)disk_block_buf),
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

		bios_sd_write((unsigned)kva2pa((uintptr_t)disk_block_buf),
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
	uint32_t inode_capacity = (uint32_t)(superblock.inode_size / sizeof(inode_t));
	if (inode_capacity == 0) {
		return 0;
	}

	for (uint32_t map_off = 0; map_off < superblock.inode_map_size; map_off += DISK_BLOCK_SIZE) {
		char *imap = read_disk_block(superblock.inode_map_offset + map_off);
		for (uint32_t j = 0; j < DISK_BLOCK_SIZE; ++j) {
			for (uint32_t k = 0; k < 8; ++k) {
				uint32_t inode_idx = (map_off + j) * 8u + k;
				if (inode_idx >= inode_capacity) {
					return 0;
				}
				if ((imap[j] & (1u << k)) != 0) continue;
				char v = (char)(imap[j] | (1u << k));
				write_disk(superblock.inode_map_offset + map_off + j, &v, 1);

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
	uint32_t block_capacity = (uint32_t)(superblock.data_size / DISK_BLOCK_SIZE);
	if (block_capacity == 0) {
		return 0;
	}

	for (uint32_t map_off = 0; map_off < superblock.block_map_size; map_off += DISK_BLOCK_SIZE) {
		char *bmap = read_disk_block(superblock.block_map_offset + map_off);
		for (uint32_t j = 0; j < DISK_BLOCK_SIZE; ++j) {
			for (uint32_t k = 0; k < 8; ++k) {
				uint32_t block_idx = (map_off + j) * 8u + k;
				if (block_idx >= block_capacity) {
					return 0;
				}
				if ((bmap[j] & (1u << k)) != 0) continue;
				char v = (char)(bmap[j] | (1u << k));
				write_disk(superblock.block_map_offset + map_off + j, &v, 1);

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

static uint32_t get_block_ro(const inode_t *inode, uint32_t byte_off)
{
	axis_t pos;
	parse_inode_ptr(&pos, byte_off);
	assert(pos.axis[0] < DATA_PTR_NUM);

	uint32_t p0 = inode->data_ptr[pos.axis[0]];
	if (p0 == 0) {
		return 0;
	}
	if (pos.axis[0] < 7) {
		return p0;
	}

	uint32_t l1 = 0;
	read_disk(p0 + pos.axis[1] * sizeof(uint32_t), (char *)&l1, sizeof(uint32_t));
	if (l1 == 0) {
		return 0;
	}
	if (pos.axis[0] < 10) {
		return l1;
	}

	uint32_t l2 = 0;
	read_disk(l1 + pos.axis[2] * sizeof(uint32_t), (char *)&l2, sizeof(uint32_t));
	if (l2 == 0) {
		return 0;
	}
	if (pos.axis[0] < 12) {
		return l2;
	}

	uint32_t l3 = 0;
	read_disk(l2 + pos.axis[3] * sizeof(uint32_t), (char *)&l3, sizeof(uint32_t));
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
