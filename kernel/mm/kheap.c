/* kmalloc on top of yanix's linked-list allocator (kernel/mm/linkedlist.c). */
#include <mm/linkedlist.h>
#include "kheap.h"
#include "console.h"

static struct linkedlist list;
static struct linkedlist *heap;
int errno;

/* linkedlist.c asks for this once, to hold its list header. */
void *simple_alloc(size_t size, int align)
{
    (void)size, (void)align;
    return &list;
}

void debug_print(char *str) { con_puts(str); }

void debug_print_hex(unsigned int val)
{
    con_hex(val);
}

int kheap_init(void *base, size_t size)
{
    if (!base)
        return -1;
    heap = create_linkedlist((uintptr_t)base + 4, size - 4, 0);   /* 8-byte pointers */
    return 0;
}

void *kmalloc(size_t size)
{
    struct ll_node *n;

    if (!heap || size > heap->maxsize)
        return 0;
    /* node header is 12 bytes: keep (header + size) a multiple of 8 */
    size = ((size + sizeof *n + 7) & ~(size_t)7) - sizeof *n;
    n = get_free(size, heap, 0);
    return n ? (char *)n + sizeof *n : 0;
}

int kfree(void *ptr)
{
    if (!heap || !ptr)
        return -1;
    return free_node((struct ll_node *)((char *)ptr - sizeof(struct ll_node)), heap);
}
