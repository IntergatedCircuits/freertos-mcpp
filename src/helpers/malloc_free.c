/**
 * @file      malloc_free.c
 * @brief     Redirection of C default memory allocation to FreeRTOS heap management.
 *            Replaces malloc, calloc, realloc and free, and with newlib, their reentrant
 *            variants too, so all C allocations (including the C library's own) use one heap.
 * @note      Each allocation carries a small header that stores its size,
 *            since the FreeRTOS heap has no API to query it, and realloc needs it.
 * @author    Benedek Kupper
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "FreeRTOS.h"

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1)

/* keeps the user memory aligned the same way as pvPortMalloc() */
typedef union
{
    size_t size;
    uint8_t align[portBYTE_ALIGNMENT];
} alloc_header_t;

_Static_assert(sizeof(alloc_header_t) == portBYTE_ALIGNMENT,
               "portBYTE_ALIGNMENT must be at least sizeof(size_t)");

void* malloc(size_t size)
{
    if (size > (SIZE_MAX - sizeof(alloc_header_t)))
    {
        return NULL;
    }
    alloc_header_t* header = (alloc_header_t*)pvPortMalloc(sizeof(alloc_header_t) + size);
    if (header == NULL)
    {
        return NULL;
    }
    header->size = size;
    return header + 1;
}

void free(void* p)
{
    if (p != NULL)
    {
        vPortFree((alloc_header_t*)p - 1);
    }
}

void* calloc(size_t count, size_t size)
{
    if ((size != 0) && (count > (SIZE_MAX / size)))
    {
        return NULL;
    }
    void* p = malloc(count * size);
    if (p != NULL)
    {
        memset(p, 0, count * size);
    }
    return p;
}

void* realloc(void* p, size_t size)
{
    if (p == NULL)
    {
        return malloc(size);
    }
    if (size == 0)
    {
        free(p);
        return NULL;
    }
    const size_t old_size = ((alloc_header_t*)p - 1)->size;
    if (size <= old_size)
    {
        /* shrinking in place, the heap can't split the block */
        return p;
    }
    void* new_p = malloc(size);
    if (new_p != NULL)
    {
        memcpy(new_p, p, old_size);
        free(p);
    }
    return new_p;
}

#ifdef _NEWLIB_VERSION
/* newlib's own allocations (e.g. stdio buffers) use the reentrant variants */
#include <reent.h>

void* _malloc_r(struct _reent* r, size_t size)
{
    (void)r;
    return malloc(size);
}

void _free_r(struct _reent* r, void* p)
{
    (void)r;
    free(p);
}

void* _calloc_r(struct _reent* r, size_t count, size_t size)
{
    (void)r;
    return calloc(count, size);
}

void* _realloc_r(struct _reent* r, void* p, size_t size)
{
    (void)r;
    return realloc(p, size);
}
#endif /* _NEWLIB_VERSION */

#endif /* (configSUPPORT_DYNAMIC_ALLOCATION == 1) */
