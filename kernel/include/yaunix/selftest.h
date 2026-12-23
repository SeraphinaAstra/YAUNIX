#ifndef YAUNIX_SELFTEST_H
#define YAUNIX_SELFTEST_H
#include "printk.h"

/* For the self-tests. A test function declares `int bad = 0;` and
 * `const char *test_name = "x self-test";` and ends with
 * printk("%s: %s\n", test_name, bad ? "FAILED" : "ok").
 *
 * FAIL_IF(cond) reports the line and the condition when cond is TRUE, so write
 * it as the opposite of what should hold: FAIL_IF(f(x) != 3). */
#define FAIL_IF(c) do { \
        if (c) { \
            printk("%s: line %d: %s\n", test_name, __LINE__, #c); \
            bad = 1; \
        } \
    } while (0)

#endif
