#ifndef OBJECT_H
#define OBJECT_H

#include "esp_heap_caps.h"
#include <string.h>

static inline void *object_new(size_t size) {
    void *ret = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
    if (ret) {
        memset(ret, 0, size);
    }
    return ret;
}

#endif