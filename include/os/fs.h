#ifndef __INCLUDE_OS_FS_H__
#define __INCLUDE_OS_FS_H__

#include <type.h>

/* macros of file system */
#define SUPERBLOCK_MAGIC 0xDF4C4459
#define NUM_FDESCS 16

#define DATA_PTR_NUM 13
#define DENTRY_NAME_SIZE 124
#define FS_SIZE (1ul << 30)
#define DISK_BLOCK_SIZE (1ul << 12)
#define SECTOR_SIZE 512
#define BLOCK_MAP_SIZE 0x6000
#define INODE_MAP_SIZE 0x4000

/* data structures of file system */
typedef struct superblock {
    // TODO [P6-task1]: Implement the data structure of superblock
	uint64_t magic_number;
	uint32_t block_map_offset, block_map_size;
	uint32_t inode_map_offset, inode_map_size;
	uint32_t inode_offset, inode_size;
	uint32_t data_offset, data_size;
	uint32_t size;

} superblock_t;

typedef struct dentry {
    // TODO [P6-task1]: Implement the data structure of directory entry
	uint32_t inum;
	char name[DENTRY_NAME_SIZE];
} dentry_t;


typedef struct inode { 
    // TODO [P6-task1]: Implement the data structure of inode
	uint16_t mode;
	uint16_t link_num;
	uint32_t size;
	uint32_t inum;
	uint32_t data_ptr[DATA_PTR_NUM];
} inode_t;

typedef struct axis {
	uint32_t axis[4];
} axis_t;

typedef struct fdesc {
	uint32_t used;
	uint32_t inum;
	uint32_t owner_pid;
	uint32_t rpos;
	uint32_t wpos;
	uint32_t mode;
} fdesc_t;

/* modes of do_open */
#define O_RDONLY 1  /* read only open */
#define O_WRONLY 2  /* write only open */
#define O_RDWR   3  /* read/write open */

/* whence of do_lseek */
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* fs function declarations */
extern int do_mkfs(int force_flag);
extern int do_statfs(void);
extern int do_cd(char *path);
extern int do_mkdir(char *path);
extern int do_rmdir(char *path);
extern int do_ls(char *path, int option);
extern int do_touch(char *path);
extern int do_cat(char *path);
extern int do_open(char *path, int mode);
extern int do_read(int fd, char *buff, int length);
extern int do_write(int fd, char *buff, int length);
extern int do_close(int fd);
extern int do_ln(char *src_path, char *dst_path);
extern int do_rm(char *path);
extern int do_lseek(int fd, int offset, int whence);


#endif