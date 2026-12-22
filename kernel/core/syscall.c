/* System call dispatch. The convention is in abi/yaunix/syscall.h. */
#include <stdint.h>
#include <yaunix/errno.h>
#include <yaunix/syscall.h>
#include "console.h"
#include "ksyscall.h"
#include "printk.h"
#include "proc.h"
#include "trapframe.h"
#include "uaccess.h"

#define CR0_SO 0x10000000u

/* A handler returns the result (>= 0) or a negative errno. */
typedef int32_t (*sysfn)(struct trapframe *tf);

static int32_t sys_exit(struct trapframe *tf)
{
    proc_finish(tf->gpr[3] & 0xff);
}

/* write(fd, buf, len): fd 1 and 2 are the screen and the kernel log. */
static int32_t sys_write(struct trapframe *tf)
{
    uint32_t fd = tf->gpr[3], buf = tf->gpr[4], len = tf->gpr[5], done = 0;
    char chunk[128];
    int r;

    if (fd != 1 && fd != 2)
        return -EBADF;
    if (len > 0x7fffffff)
        return -EFAULT;
    r = user_range_ok(buf, len, 0);          /* all or nothing: no half-printed output */
    if (r)
        return r;
    while (done < len) {
        uint32_t n = len - done < sizeof chunk ? len - done : sizeof chunk;

        r = copy_from_user(chunk, buf + done, n);
        if (r)
            return r;
        printk_write(chunk, n);
        done += n;
    }
    return len;
}

/* read(fd, buf, len): fd 0 is the keyboard. Polls until at least one key is
 * there, then returns the keys waiting now, up to len. Raw: no echo, no line
 * editing, and the keys are what the driver gives (Return is '\r'). */
static int32_t sys_read(struct trapframe *tf)
{
    uint32_t fd = tf->gpr[3], buf = tf->gpr[4], len = tf->gpr[5], n = 0;
    uint8_t keys[64];
    int c, r;

    if (fd != 0)
        return -EBADF;
    if (!len)
        return 0;
    r = user_range_ok(buf, len < sizeof keys ? len : sizeof keys, 1);
    if (r)                                   /* before waiting, not after */
        return r;
    while ((c = con_getc()) < 0)
        ;
    do
        keys[n++] = c;
    while (n < len && n < sizeof keys && (c = con_getc()) >= 0);
    r = copy_to_user(buf, keys, n);
    return r ? r : (int32_t)n;
}

static const sysfn table[SYS_COUNT] = {
    [SYS_exit]  = sys_exit,
    [SYS_read]  = sys_read,
    [SYS_write] = sys_write,
};

void syscall_dispatch(struct trapframe *tf)
{
    uint32_t nr = tf->gpr[0];
    int32_t r = -ENOSYS;

    if (nr < SYS_COUNT && table[nr])
        r = table[nr](tf);
    if (r < 0) {
        tf->gpr[3] = (uint32_t)-r;
        tf->cr |= CR0_SO;
    } else {
        tf->gpr[3] = (uint32_t)r;
        tf->cr &= ~CR0_SO;
    }
}
