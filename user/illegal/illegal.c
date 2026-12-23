/* /bin/illegal: executes an illegal instruction. */
#include "../sys.h"

int main(void)
{
    print("illegal: about to execute word 0\n");
    __asm__ volatile(".long 0");
    print("illegal: still alive (wrong)\n");
    return 0;
}
