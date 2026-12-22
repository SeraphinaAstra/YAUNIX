/* System call dispatch. The convention is in abi/yaunix/syscall.h. */
#include <stdint.h>
#include <yaunix/errno.h>
#include <yaunix/syscall.h>
#include "ksyscall.h"
#include "proc.h"
#include "trapframe.h"

#define CR0_SO 0x10000000u

/* A handler returns the result (>= 0) or a negative errno. */
typedef int32_t (*sysfn)(struct trapframe *tf);

static int32_t sys_exit(struct trapframe *tf)
{
    proc_finish(tf->gpr[3] & 0xff);
}

static const sysfn table[SYS_COUNT] = {
    [SYS_exit] = sys_exit,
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
