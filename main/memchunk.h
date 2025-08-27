#ifndef MEMCHUNK_H
#define MEMCHUNK_H

#include <stddef.h>

typedef struct memchunk {
    void *data;
    size_t size;
} memchunk_t;

memchunk_t *memchunk_create(void);

void memchunk_destroy(memchunk_t *chunk);

void memchunk_append(memchunk_t *chunk, void *data, size_t size);

void memchunk_reset(memchunk_t *chunk);

#endif