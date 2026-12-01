#include "image_plugin.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <png.h>

#if defined(_WIN32)
    #include <windows.h>
    static FILE* abrir_archivo_utf8(const char *filepath) {
        int wlen = MultiByteToWideChar(CP_UTF8, 0, filepath, -1, NULL, 0);
        if (wlen <= 0) return NULL;
        wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
        if (!wpath) return NULL;
        MultiByteToWideChar(CP_UTF8, 0, filepath, -1, wpath, wlen);
        FILE *fp = _wfopen(wpath, L"rb");
        free(wpath);
        return fp;
    }
#else
    static FILE* abrir_archivo_utf8(const char *filepath) {
        return fopen(filepath, "rb");
    }
#endif

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t offset;
} PngMemReader;

static void png_read_mem_cb(png_structp png_ptr, png_bytep out_bytes, png_size_t count) {
    PngMemReader *reader = (PngMemReader *)png_get_io_ptr(png_ptr);
    if (!reader || reader->offset + count > reader->size) {
        png_error(png_ptr, "Lectura PNG fuera de limites en memoria");
        return;
    }
    memcpy(out_bytes, reader->data + reader->offset, count);
    reader->offset += count;
}

PLUGIN_EXPORT const char* plugin_get_extensions(void) {
    return "png";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer) {
    if (!data || size < 8 || !out_buffer) return false;

    if (png_sig_cmp((png_const_bytep)data, 0, 8) != 0) {
        return false;
    }

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) return false;

    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, NULL, NULL);
        return false;
    }

    uint8_t *pixels = NULL;
    png_bytep *row_pointers = NULL;

    if (setjmp(png_jmpbuf(png))) {
        free(row_pointers);
        free(pixels);
        png_destroy_read_struct(&png, &info, NULL);
        return false;
    }

    PngMemReader reader = { .data = data, .size = size, .offset = 8 };
    png_set_read_fn(png, &reader, png_read_mem_cb);
    png_set_sig_bytes(png, 8);

    png_read_info(png, info);

    int width = (int)png_get_image_width(png, info);
    int height = (int)png_get_image_height(png, info);
    png_byte color_type = png_get_color_type(png, info);
    png_byte bit_depth = png_get_bit_depth(png, info);

    // Normalizar cualquier formato PNG (paleta, 16-bit, escala de grises, RGB sin alfa) a RGBA8888
    if (bit_depth == 16) png_set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (color_type == PNG_COLOR_TYPE_RGB ||
        color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png);
    }

    png_read_update_info(png, info);

    int pitch = width * 4;
    pixels = (uint8_t *)malloc((size_t)pitch * (size_t)height);
    row_pointers = (png_bytep *)malloc((size_t)height * sizeof(png_bytep));

    if (!pixels || !row_pointers) {
        free(row_pointers);
        free(pixels);
        png_destroy_read_struct(&png, &info, NULL);
        return false;
    }

    for (int y = 0; y < height; y++) {
        row_pointers[y] = pixels + ((size_t)y * (size_t)pitch);
    }

    png_read_image(png, row_pointers);
    png_read_end(png, NULL);

    free(row_pointers);
    png_destroy_read_struct(&png, &info, NULL);

    out_buffer->pixels = pixels;
    out_buffer->width  = width;
    out_buffer->height = height;
    out_buffer->pitch  = pitch;
    return true;
}

PLUGIN_EXPORT bool plugin_decode(const char *filepath, ImageBuffer *out_buffer) {
    if (!filepath || !out_buffer) return false;
    FILE *fp = abrir_archivo_utf8(filepath);
    if (!fp) return false;

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    rewind(fp);

    if (fsize <= 0) {
        fclose(fp);
        return false;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf) {
        fclose(fp);
        return false;
    }

    size_t read_bytes = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);

    bool ok = (read_bytes == (size_t)fsize) && plugin_decode_memory(buf, (size_t)fsize, out_buffer);
    free(buf);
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
