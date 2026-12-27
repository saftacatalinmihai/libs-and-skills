/* Freestanding string.h: only what marshal_stream.h uses. Bodies are in presence.c. */
#ifndef ARCHI_STRING_H
#define ARCHI_STRING_H
#include <stddef.h>
void *memcpy(void *dst, const void *src, size_t size);
void *memset(void *dst, int value, size_t size);
int   memcmp(const void *a, const void *b, size_t size);
#endif
