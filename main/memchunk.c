#include "memchunk.h"
#include "object.h"

memchunk_t *memchunk_create(void) {
    memchunk_t *chunk = object_new(sizeof(memchunk_t));
    return chunk;
}

void memchunk_destroy(memchunk_t *chunk) {
    free(chunk->data);
    free(chunk);
}

void memchunk_append(memchunk_t *chunk, void *data, size_t size) {
    size_t new_size = chunk->size + size;
    void *new_ptr = heap_caps_realloc(chunk->data, new_size, MALLOC_CAP_SPIRAM);
    if (!new_ptr) {
        return;
    }
    chunk->data = new_ptr;
    memcpy(chunk->data + chunk->size, data, size);
    chunk->size = new_size;
}

void memchunk_reset(memchunk_t *chunk) {
    free(chunk->data);
    chunk->data = NULL;
    chunk->size = 0;
}
