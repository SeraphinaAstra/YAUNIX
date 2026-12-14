#ifndef YAUNIX_PPC_OF_H
#define YAUNIX_PPC_OF_H

typedef int (*of_entry_t)(void *);

void of_init(of_entry_t entry);
void of_putc(char c);
void of_puts(const char *s);
int  of_getc(void);              /* -1 if no key is waiting */
void of_exit(void);

#endif
