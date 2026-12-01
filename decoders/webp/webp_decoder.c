#include "image_plugin.h"
#include <stdio.h>
#include <stdlib.h>
#include <webp/decode.h>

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

PLUGIN_EXPORT const char* plugin_get_extensions(void) {
    return "webp";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer) {
    if (!data || size == 0 || !out_buffer) return false;

    int width = 0, height = 0;
    if (!WebPGetInfo(data, size, &width, &height) || width <= 0 || height <= 0) {
        return false;
    }

    uint8_t *pixels = WebPDecodeRGBA(data, size, &width, &height);
    if (!pixels) return false;

    out_buffer->pixels = pixels;
    out_buffer->width  = width;
    out_buffer->height = height;
    out_buffer->pitch  = width * 4;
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
        WebPFree(buffer->pixels);
        buffer->pixels = NULL;
        buffer->width  = 0;
        buffer->height = 0;
        buffer->pitch  = 0;
    }
}
