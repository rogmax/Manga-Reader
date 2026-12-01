#ifndef IMAGE_PLUGIN_H
#define IMAGE_PLUGIN_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#if defined(_WIN32)
    #define PLUGIN_EXPORT __declspec(dllexport)
#else
    #define PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

typedef struct {
    uint8_t *pixels;    // Buffer RGBA8888
    int width;
    int height;
    int pitch;          // width * 4
} ImageBuffer;

typedef const char* (*GetSupportedExtsFn)(void);
typedef bool (*DecodeImageFn)(const char *filepath, ImageBuffer *out_buffer);
typedef bool (*DecodeMemoryFn)(const uint8_t *data, size_t size, ImageBuffer *out_buffer);
typedef void (*FreeImageFn)(ImageBuffer *buffer);

#ifdef __cplusplus
extern "C" {
#endif

PLUGIN_EXPORT const char* plugin_get_extensions(void);
PLUGIN_EXPORT bool plugin_decode(const char *filepath, ImageBuffer *out_buffer);
PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer);
PLUGIN_EXPORT void plugin_free(ImageBuffer *buffer);

#ifdef __cplusplus
}
#endif

#endif
