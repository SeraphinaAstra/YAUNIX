/* /init: prints a line, reads keys until Enter, echoes them, prints the line. */
#include "../sys.h"

int main(int argc, char **argv)
{
    char line[64];
    unsigned n = 0;

    (void)argv;
    print("init: type a line, then Enter\n");
    for (;;) {
        char c;
        long r = read(0, &c, 1);

        if (r < 0)
            return 1;
        if (r == 0)
            continue;
        if (c == '\r' || c == '\n')
            break;
        write(1, &c, 1);                       /* the keyboard gives no echo of its own */
        if (n < sizeof line - 1)
            line[n++] = c;
    }
    line[n] = 0;
    print("\ninit: you typed: ");
    print(line);
    print("\n");
    return argc == 1 ? 0 : 2;                  /* run with no arguments */
}
