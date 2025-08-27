#ifndef MYLIST_H
#define MYLIST_H

#include "object.h"
#include <stddef.h>
#include "esp_log.h"

typedef struct {
    void **ptr;      // 列表内存空间指针
    size_t size;     // 当前列表指针所指向的空间已使用的大小
    size_t capacity; // 当前列表指针所指向的空间总容量
} mylist_t;

#define mylist_create() object_new(sizeof(mylist_t))

/**
 * @brief 向列表中添加一个元素
 *
 * @param self
 * @param item
 */
static inline void mylist_add(mylist_t *self, void *item) {
    // 如果列表已满，先进性扩容
    if (self->size >= self->capacity) {
        size_t new_capacity = self->capacity == 0 ? 1 : self->capacity * 2;
        void **new_ptr = (void **)heap_caps_realloc(
            self->ptr, new_capacity * sizeof(void *), MALLOC_CAP_SPIRAM);
        if (!new_ptr)
        {
            ESP_LOGE("Mylist", "Failed to reallocate memory");
            return;
        }
        self->ptr = new_ptr;
        self->capacity = new_capacity;
    }
    // 直接追加元素
    self->ptr[self->size] = item;
    self->size++;
}

#endif