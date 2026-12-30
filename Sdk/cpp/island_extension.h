/*
 * island_extension.h - native extension C ABI, version 1.
 *
 * Plain C types cross the boundary: integers, pointers, UTF-8 strings and opaque handles.
 * No C++ classes, no STL, no exceptions. The host allocates and frees every string and
 * buffer it passes to the plugin; the plugin never frees host memory.
 *
 * A native extension is a DLL with the entry file `plugin.dll` and manifest entry
 *   {"kind": "native", "file": "plugin.dll", "abi": 1}
 * It exports one symbol:
 *   const island_extension_v1* island_extension_query(void);
 * returning NULL when the plugin does not want to load. The struct must have abi == 1 and
 * struct_size == sizeof(island_extension_v1) of the ABI it was built against.
 */
#ifndef ISLAND_EXTENSION_H
#define ISLAND_EXTENSION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ISLAND_EXTENSION_ABI 1u

/* View the widget reports to the host. Fixed char buffers are owned by the host. */
typedef struct island_widget_view {
    unsigned int struct_size; /* sizeof(island_widget_view) */
    char title[128];
    char value[128];
    char detail[256];
    char symbol[64]; /* Segoe Fluent glyph (UTF-8) or a host symbol name */
    int on;          /* 0 or 1 */
    double slider;   /* 0..1 while has_slider is 1 */
    int has_slider;
    char error[512]; /* non-empty shows the widget error state */
} island_widget_view;

/*
 * Host services. The returned string pointers stay valid until the next host call on the
 * same thread (the host keeps them in a scratch buffer). Never free them.
 */
typedef struct island_host_api {
    unsigned int struct_size; /* sizeof(island_host_api) */
    void* host;               /* opaque host handle, pass back to the functions below */
    const char* (*get_setting)(void* host, const char* key);
    const char* (*get_data)(void* host, const char* name);
    void (*log)(void* host, const char* message);
} island_host_api;

typedef struct island_extension_v1 {
    unsigned int struct_size; /* sizeof(island_extension_v1) */
    unsigned int abi;         /* ISLAND_EXTENSION_ABI */
    void (*init)(const island_host_api* host);
    void (*shutdown)(void);
    void (*refresh)(void);
    void (*click)(void);
    void (*slider)(double value);
    int (*action)(const char* id); /* 0 = ran, non-zero = error */
    void (*view)(island_widget_view* out);
} island_extension_v1;

/* Exported by the plugin:
 * const island_extension_v1* island_extension_query(void);
 */
#ifdef __cplusplus
}
#endif

#endif /* ISLAND_EXTENSION_H */
