/* /bin/badptr: system calls with bad pointers must fail with EFAULT, not crash. */
#include "../sys.h"

int main(void)
{
    long a = write(1, (void *)0xdead0000, 16);     /* above user space */
    long b = write(1, (void *)0xc0000000, 16);     /* the kernel's first address */
    long c = write(1, (void *)0x20000000, 16);     /* user space, but nothing there */
    long d = write(1, (void *)0x0, 16);            /* the unmapped first pages */
    long e = read(0, (void *)0xc0000000, 16);      /* reading into the kernel: refused before waiting */

    if (a == -EFAULT && b == -EFAULT && c == -EFAULT && d == -EFAULT && e == -EFAULT) {
        print("badptr ok\n");
        return 0;
    }
    print("badptr FAILED\n");
    return 1;
}
