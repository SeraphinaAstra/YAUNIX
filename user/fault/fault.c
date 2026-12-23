/* /bin/fault: stores to address 0. The kernel must kill it, not itself. */
#include "../sys.h"

int main(void)
{
    print("fault: about to store to address 0\n");
    *(volatile int *)0 = 1;
    print("fault: still alive (wrong)\n");
    return 0;
}
