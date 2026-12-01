#include "image_plugin.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

PLUGIN_EXPORT const char* plugin_get_extensions(void) {
    return "bmp";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer) {
    if (!data || size == 0 || !out_buffer) return false;

    SDL_IOStream *io = SDL_IOFromConstMem(data, size);
    if (!io) return false;

    SDL_Surface *surf = SDL_LoadBMP_IO(io, true);
    if (!surf) return false;

    SDL_Surface *rgba = SDL_ConvertSurface(surf, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surf);
    if (!rgba) return false;

    int width = rgba->w;
    int height = rgba->h;
    int pitch = width * 4;

    uint8_t *pixels = (uint8_t *)malloc((size_t)pitch * (size_t)height);
    if (!pixels) {
        SDL_DestroySurface(rgba);
        return false;
    }

    for (int y = 0; y < height; y++) {
        memcpy(
            pixels + ((size_t)y * (size_t)pitch),
            (const uint8_t *)rgba->pixels + ((size_t)y * (size_t)rgba->pitch),
            (size_t)pitch
        );
    }

    SDL_DestroySurface(rgba);

    out_buffer->pixels = pixels;
    out_buffer->width  = width;
    out_buffer->height = height;
    out_buffer->pitch  = pitch;
    return true;
}

PLUGIN_EXPORT bool plugin_decode(const char *filepath, ImageBuffer *out_buffer) {
    if (!filepath || !out_buffer) return false;

    size_t size = 0;
    void *data = SDL_LoadFile(filepath, &size);
    if (!data || size == 0) {
        if (data) SDL_free(data);
        return false;
    }

    bool ok = plugin_decode_memory((const uint8_t *)data, size, out_buffer);
    SDL_free(data);
    return ok;
}

PLUGIN_EXPORT void plugin_free(ImageBuffer *buffer) {
    if (buffer && buffer->pixels) {
        free(buffer->pixels);
        buffer->pixels = NULL;
        buffer->width  = 0;
        buffer->height = 0;
        buffer->pitch  = 0;
    }
}
