/*
 * src/ndis/support.c - freestanding memory primitives.
 *
 * The driver image is linked with -nostdlib, so the compiler must not emit
 * calls into a C runtime that does not exist in kernel mode.  GCC can still
 * turn a struct assignment or a zeroing loop into memcpy()/memset(), so the
 * driver provides the three primitives itself.  They are compiled with
 * -fno-builtin to keep the definitions from being folded back into calls.
 */
#include <stddef.h>

void *memset(void *destination, int value, size_t length)
{
    unsigned char *bytes = (unsigned char *)destination;

    while (length-- > 0) {
        *bytes++ = (unsigned char)value;
    }
    return destination;
}

void *memcpy(void *destination, const void *source, size_t length)
{
    unsigned char *to = (unsigned char *)destination;
    const unsigned char *from = (const unsigned char *)source;

    while (length-- > 0) {
        *to++ = *from++;
    }
    return destination;
}

void *memmove(void *destination, const void *source, size_t length)
{
    unsigned char *to = (unsigned char *)destination;
    const unsigned char *from = (const unsigned char *)source;

    if (to == from || length == 0) {
        return destination;
    }
    if (to < from) {
        while (length-- > 0) {
            *to++ = *from++;
        }
    } else {
        to += length;
        from += length;
        while (length-- > 0) {
            *--to = *--from;
        }
    }
    return destination;
}
