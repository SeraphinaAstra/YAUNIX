/* Kernel formatting and the message log. No libc, no 64-bit division helpers. */
#include <stdint.h>
#include "console.h"
#include "printk.h"

#define LOG_SIZE 16384u          /* must be a power of two */

static char logbuf[LOG_SIZE];
static unsigned logged;          /* total characters ever logged */

struct out {
    char *buf;
    size_t size, len;
};

static void emit(struct out *o, char c)
{
    if (o->len + 1 < o->size)
        o->buf[o->len] = c;
    o->len++;
}

/* Divide *v by base in place and return the remainder (long division). */
static unsigned divmod(unsigned long long *v, unsigned base)
{
    unsigned long long q = 0;
    unsigned r = 0;

    for (int i = 63; i >= 0; i--) {
        r = r << 1 | ((*v >> i) & 1);
        if (r >= base) {
            r -= base;
            q |= 1ull << i;
        }
    }
    *v = q;
    return r;
}

static void field(struct out *o, const char *s, int n, char sign, int width,
                  int left, int zero)
{
    int pad = width - n - (sign != 0);

    if (!left && !zero)
        while (pad-- > 0)
            emit(o, ' ');
    if (sign)
        emit(o, sign);
    if (!left && zero)
        while (pad-- > 0)
            emit(o, '0');
    while (n--)
        emit(o, *s++);
    while (pad-- > 0)
        emit(o, ' ');
}

static void number(struct out *o, unsigned long long v, unsigned base,
                   int upper, char sign, int width, int left, int zero)
{
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[24];
    int i = sizeof tmp;

    do
        tmp[--i] = digits[divmod(&v, base)];
    while (v);
    field(o, tmp + i, sizeof tmp - i, sign, width, left, zero);
}

int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    struct out o = { buf, size, 0 };

    for (; *fmt; fmt++) {
        int left = 0, zero = 0, width = 0, lng = 0;

        if (*fmt != '%') {
            emit(&o, *fmt);
            continue;
        }
        for (fmt++; *fmt == '-' || *fmt == '0'; fmt++)
            if (*fmt == '-')
                left = 1;
            else
                zero = 1;
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
        for (; *fmt == 'l' || *fmt == 'z'; fmt++)
            lng += *fmt == 'l';

        switch (*fmt) {
        case 'd':
        case 'i': {
            long long v = lng >= 2 ? va_arg(ap, long long) : va_arg(ap, int);

            number(&o, v < 0 ? -(unsigned long long)v : (unsigned long long)v,
                   10, 0, v < 0 ? '-' : 0, width, left, zero);
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            unsigned long long v = lng >= 2 ? va_arg(ap, unsigned long long)
                                            : va_arg(ap, unsigned);

            number(&o, v, *fmt == 'u' ? 10 : 16, *fmt == 'X', 0, width, left, zero);
            break;
        }
        case 'p':
            emit(&o, '0');
            emit(&o, 'x');
            number(&o, (uintptr_t)va_arg(ap, void *), 16, 0, 0, 8, 0, 1);
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            int n = 0;

            if (!s)
                s = "(null)";
            while (s[n])
                n++;
            field(&o, s, n, 0, width, left, 0);
            break;
        }
        case 'c': {
            char c = va_arg(ap, int);

            field(&o, &c, 1, 0, width, left, 0);
            break;
        }
        case '%':
            emit(&o, '%');
            break;
        default:                 /* unknown: show it, do not guess an argument */
            emit(&o, '%');
            if (!*fmt)
                fmt--;
            else
                emit(&o, *fmt);
        }
    }
    if (size)
        buf[o.len < size ? o.len : size - 1] = 0;
    return o.len;
}

int ksnprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

int printk(const char *fmt, ...)
{
    char line[256];
    int level = 6;
    va_list ap;

    if (fmt[0] == '<' && fmt[1] >= '0' && fmt[1] <= '7' && fmt[2] == '>') {
        level = fmt[1] - '0';
        fmt += 3;
    }
    va_start(ap, fmt);
    int n = kvsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);

    for (const char *p = line; *p; p++) {
        logbuf[logged++ % LOG_SIZE] = *p;
        if (level < 7)
            con_putc(*p);
    }
    return n;
}

void printk_write(const char *s, size_t n)
{
    for (; n; n--, s++) {
        if (!*s)                      /* the log is read as text */
            continue;
        logbuf[logged++ % LOG_SIZE] = *s;
        con_putc(*s);
    }
}

void dmesg(void)
{
    unsigned end = logged;

    for (unsigned i = end > LOG_SIZE ? end - LOG_SIZE : 0; i < end; i++)
        con_putc(logbuf[i % LOG_SIZE]);
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static int check(const char *want, const char *fmt, ...)
{
    char got[64];
    va_list ap;

    va_start(ap, fmt);
    kvsnprintf(got, sizeof got, fmt, ap);
    va_end(ap);
    if (same(got, want))
        return 0;
    printk("FAIL: \"%s\" gave \"%s\", wanted \"%s\"\n", fmt, got, want);
    return 1;
}

void printk_selftest(void)
{
    char small[4];
    int bad = 0;

    bad += check("-2147483648", "%d", -2147483647 - 1);
    bad += check("4294967295", "%u", 0xffffffffu);
    bad += check("18446744073709551615", "%llu", ~0ull);
    bad += check("-42|  -42|-0042|-42  |", "%d|%5d|%05d|%-5d|", -42, -42, -42, -42);
    bad += check("00beef BEEF", "%06x %X", 0xbeef, 0xbeef);
    bad += check("0x0000002a", "%p", (void *)42);
    bad += check("[ab  ][  ab] c 100%", "[%-4s][%4s] %c %d%%", "ab", "ab", 'c', 100);
    bad += check("7 8 9", "%lu %zu %d", 7ul, (size_t)8, 9);
    if (ksnprintf(small, sizeof small, "%s", "abcdef") != 6 || !same(small, "abc")) {
        printk("FAIL: truncation\n");
        bad++;
    }
    printk("printk self-test: %s\n", bad ? "FAILED" : "ok");
}
