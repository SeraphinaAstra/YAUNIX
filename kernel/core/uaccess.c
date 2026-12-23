/* Copy to and from user memory. See uaccess.h and docs/USER.md section 4. */
#include <stdint.h>
#include <yaunix/errno.h>
#include "layout.h"
#include "pmm.h"
#include "printk.h"
#include "proc.h"
#include "selftest.h"
#include "string.h"
#include "uaccess.h"
#include "vm.h"

static struct aspace *space(void)
{
    return current_proc ? current_proc->as : 0;
}

int user_range_ok(uint32_t addr, uint32_t len, int write)
{
    struct aspace *as = space();

    if (!as)
        return -EFAULT;
    if (!len)
        return 0;
    if (addr < USER_BASE || addr >= USER_END || len > USER_END - addr)
        return -EFAULT;                              /* also rules out wrapping */
    for (uint32_t p = addr & ~(PAGE_SIZE - 1); p < addr + len; p += PAGE_SIZE)
        if (!aspace_access(as, p, write))
            return -EFAULT;
    return 0;
}

static int copy(uint8_t *k, uint32_t u, uint32_t len, int to_user)
{
    int r = user_range_ok(u, len, to_user);
    struct aspace *as = space();

    if (r)
        return r;
    while (len) {
        uint32_t n = PAGE_SIZE - (u & (PAGE_SIZE - 1));
        uint8_t *up = phys_to_virt(aspace_access(as, u, to_user));

        if (n > len)
            n = len;
        if (to_user)
            memcpy(up, k, n);
        else
            memcpy(k, up, n);
        k += n;
        u += n;
        len -= n;
    }
    return 0;
}

int copy_from_user(void *dst, uint32_t src, uint32_t len)
{
    return copy(dst, src, len, 0);
}

int copy_to_user(uint32_t dst, const void *src, uint32_t len)
{
    return copy((uint8_t *)src, dst, len, 1);
}

int strncpy_from_user(char *dst, uint32_t src, uint32_t max)
{
    struct aspace *as = space();
    uint32_t i = 0;

    if (!as)
        return -EFAULT;
    while (i < max) {
        uint32_t a = src + i, pa, n;
        const char *up;

        if (a < USER_BASE || a >= USER_END)
            return -EFAULT;
        pa = aspace_access(as, a, 0);
        if (!pa)
            return -EFAULT;
        up = phys_to_virt(pa);
        n = PAGE_SIZE - (a & (PAGE_SIZE - 1));
        for (uint32_t k = 0; k < n && i < max; k++, i++) {
            dst[i] = up[k];
            if (!up[k])
                return 0;
        }
    }
    return -ERANGE;
}

/* ---- self-test ------------------------------------------------------- */

static uint8_t blank[2 * PAGE_SIZE];

/* Pages: 0x10000000 and 0x10001000 writable, a hole at 0x10002000, and a
 * read-only page at 0x10003000. */
void uaccess_selftest(void)
{
    uint32_t free0 = pmm_free_pages();
    struct proc *p = proc_create();
    uint8_t src[64], dst[64];
    char s[16];
    const char *test_name = "uaccess self-test";
    int bad = 0;

    if (!p || proc_map_bytes(p, 0x10000000, blank, sizeof blank, VM_WRITE) ||
        proc_map_bytes(p, 0x10003000, blank, PAGE_SIZE, 0)) {
        printk("uaccess self-test: FAILED (out of memory)\n");
        proc_destroy(p);
        return;
    }
    current_proc = p;                  /* never entered; only its space is used */
    for (int i = 0; i < 64; i++)
        src[i] = i + 1;

    /* across a page boundary */
    FAIL_IF(copy_to_user(0x10000ff0, src, 32) != 0);
    memset(dst, 0, sizeof dst);
    FAIL_IF(copy_from_user(dst, 0x10000ff0, 32) != 0);
    FAIL_IF(memcmp(dst, src, 32) != 0);

    /* into the hole: nothing is copied, in either direction */
    memset(dst, 0xaa, sizeof dst);
    FAIL_IF(copy_from_user(dst, 0x10001ff0, 32) != -EFAULT);
    FAIL_IF(dst[0] != 0xaa);
    FAIL_IF(copy_to_user(0x10001ff0, src, 32) != -EFAULT);
    FAIL_IF(copy_from_user(dst, 0x10001ff0, 16) != 0);
    FAIL_IF(dst[0] != 0 || dst[15] != 0);                      /* still the blank page */

    /* read-only page: reading is fine, writing is not */
    FAIL_IF(copy_from_user(dst, 0x10003000, 8) != 0);
    FAIL_IF(copy_to_user(0x10003000, src, 8) != -EFAULT);

    /* addresses that are never valid; zero length is always fine */
    FAIL_IF(copy_from_user(dst, 0, 4) != -EFAULT);
    FAIL_IF(copy_from_user(dst, 0xffc, 4) != -EFAULT);         /* below 64 KB */
    FAIL_IF(copy_from_user(dst, 0xdead0000, 16) != -EFAULT);
    FAIL_IF(copy_from_user(dst, 0xc0000000, 16) != -EFAULT);   /* kernel RAM */
    FAIL_IF(copy_from_user(dst, 0xf0000000, 16) != -EFAULT);
    FAIL_IF(copy_from_user(dst, 0xbffffff0, 0x20) != -EFAULT); /* runs past the end */
    FAIL_IF(copy_from_user(dst, 0xfffffff8, 16) != -EFAULT);   /* wraps */
    FAIL_IF(copy_from_user(dst, 0x10000000, 0xffffffff) != -EFAULT);
    FAIL_IF(copy_from_user(dst, 0xdead0000, 0) != 0);
    FAIL_IF(user_range_ok(0x10000000, 8192, 1) != 0);
    FAIL_IF(user_range_ok(0x10000000, 8193, 1) != -EFAULT);

    /* strings */
    FAIL_IF(copy_to_user(0x10000100, "hello", 6) != 0);
    FAIL_IF(strncpy_from_user(s, 0x10000100, sizeof s) != 0 || strcmp(s, "hello") != 0);
    FAIL_IF(strncpy_from_user(s, 0x10000100, 5) != -ERANGE);   /* no room for the NUL */
    FAIL_IF(strncpy_from_user(s, 0x10000100, 6) != 0);
    FAIL_IF(copy_to_user(0x10001ffe, "ab", 2) != 0);           /* runs into the hole */
    FAIL_IF(strncpy_from_user(s, 0x10001ffe, sizeof s) != -EFAULT);
    FAIL_IF(copy_to_user(0x10001ffe, "a", 2) != 0);            /* NUL before the hole */
    FAIL_IF(strncpy_from_user(s, 0x10001ffe, sizeof s) != 0 || strcmp(s, "a") != 0);
    FAIL_IF(strncpy_from_user(s, 0xdead0000, sizeof s) != -EFAULT);

    /* with no process nothing is reachable */
    current_proc = 0;
    FAIL_IF(copy_from_user(dst, 0x10000000, 4) != -EFAULT);
    FAIL_IF(strncpy_from_user(s, 0x10000000, sizeof s) != -EFAULT);

    proc_destroy(p);
    FAIL_IF(pmm_free_pages() != free0);
    printk("uaccess self-test: %s\n", bad ? "FAILED" : "ok");
}
