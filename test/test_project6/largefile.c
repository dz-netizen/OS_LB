#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define BLKSZ 4096
#define FILESZ (128 * 1024 * 1024)

static char head_blk[BLKSZ];
static char tail_blk[BLKSZ];
static char read_blk[BLKSZ];

static void fill_pattern(char *buf, int len, unsigned seed)
{
    for (int i = 0; i < len; i++) {
        buf[i] = (char)((seed + (unsigned)i * 131u) & 0xffu);
    }
}

static int all_zero(const char *buf, int len)
{
    for (int i = 0; i < len; i++) {
        if (buf[i] != 0) return 0;
    }
    return 1;
}

static int buf_equal(const char *a, const char *b, int len)
{
    for (int i = 0; i < len; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

int main(void)
{
    const char *path = "bigfile_128m";
    int tail_off = FILESZ - BLKSZ;

    sys_rm((char *)path);

    fill_pattern(head_blk, BLKSZ, 0x11u);
    fill_pattern(tail_blk, BLKSZ, 0x77u);

    int fd = sys_open((char *)path, O_RDWR);
    if (fd < 0) {
        printf("[largefile] open failed\n");
        return -1;
    }

    if (sys_lseek(fd, 0, SEEK_SET) < 0) {
        printf("[largefile] lseek head failed\n");
        return -1;
    }
    if (sys_write(fd, head_blk, BLKSZ) != BLKSZ) {
        printf("[largefile] write head failed\n");
        return -1;
    }

    if (sys_lseek(fd, tail_off, SEEK_SET) < 0) {
        printf("[largefile] lseek tail failed\n");
        return -1;
    }
    if (sys_write(fd, tail_blk, BLKSZ) != BLKSZ) {
        printf("[largefile] write tail failed\n");
        return -1;
    }

    int end = sys_lseek(fd, 0, SEEK_END);
    if (end != FILESZ) {
        printf("[largefile] size mismatch: got %d expect %d\n", end, FILESZ);
        return -1;
    }

    sys_close(fd);

    fd = sys_open((char *)path, O_RDONLY);
    if (fd < 0) {
        printf("[largefile] reopen failed\n");
        return -1;
    }

    memset(read_blk, 0, BLKSZ);
    if (sys_read(fd, read_blk, BLKSZ) != BLKSZ || !buf_equal(read_blk, head_blk, BLKSZ)) {
        printf("[largefile] head verify failed\n");
        return -1;
    }

    if (sys_lseek(fd, FILESZ / 2, SEEK_SET) < 0) {
        printf("[largefile] lseek middle failed\n");
        return -1;
    }
    memset(read_blk, 0x5a, BLKSZ);
    if (sys_read(fd, read_blk, BLKSZ) != BLKSZ || !all_zero(read_blk, BLKSZ)) {
        printf("[largefile] hole read is not zero\n");
        return -1;
    }

    if (sys_lseek(fd, tail_off, SEEK_SET) < 0) {
        printf("[largefile] lseek tail(read) failed\n");
        return -1;
    }
    memset(read_blk, 0, BLKSZ);
    if (sys_read(fd, read_blk, BLKSZ) != BLKSZ || !buf_equal(read_blk, tail_blk, BLKSZ)) {
        printf("[largefile] tail verify failed\n");
        return -1;
    }

    sys_close(fd);
    printf("[largefile] PASS: sparse 128MB file via lseek\n");
    return 0;
}
