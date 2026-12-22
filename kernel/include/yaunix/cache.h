#ifndef YAUNIX_CACHE_H
#define YAUNIX_CACHE_H
#include <stdint.h>

#define CACHE_LINE 32u

/* Make instructions written as data visible to instruction fetch. */
static inline void icache_sync(const void *p, uint32_t len)
{
    uint32_t a = (uint32_t)p & ~(CACHE_LINE - 1), end = (uint32_t)p + len;

    for (uint32_t x = a; x < end; x += CACHE_LINE)
        __asm__ volatile("dcbst 0,%0" :: "r"(x) : "memory");
    __asm__ volatile("sync" ::: "memory");
    for (uint32_t x = a; x < end; x += CACHE_LINE)
        __asm__ volatile("icbi 0,%0" :: "r"(x) : "memory");
    __asm__ volatile("sync; isync" ::: "memory");
}

#endif
