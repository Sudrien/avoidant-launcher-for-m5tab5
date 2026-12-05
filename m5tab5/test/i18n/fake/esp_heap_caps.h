/* test/i18n: ESP-IDF's heap_caps_*, as malloc, for main/i18n.c on a host. */
#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM   (1 << 10)
#define MALLOC_CAP_8BIT     (1 << 2)
#define heap_caps_malloc(n, caps)   ((void)(caps), malloc(n))
#define heap_caps_free(p)           free(p)
