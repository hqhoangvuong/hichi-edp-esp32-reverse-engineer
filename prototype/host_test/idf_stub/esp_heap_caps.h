#pragma once
#include <stddef.h>
#include <stdint.h>
#define MALLOC_CAP_DMA (1 << 3)
void *heap_caps_malloc(size_t size, uint32_t caps);
void heap_caps_free(void *ptr);
