#include <unistd.h>

int lseek(int fd, int offset, int whence)
{
    return sys_lseek(fd, offset, whence);
}

