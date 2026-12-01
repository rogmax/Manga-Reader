#include "image_plugin.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gif_lib.h>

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
} GifMemReader;

static int gif_read_mem_cb(GifFileType *gif, GifByteType *buf, int count) {
    GifMemReader *reader = (GifMemReader *)gif->UserData;
    if (!reader || count <= 0) return 0;

    size_t remaining = (reader->offset < reader->size) ? (reader->size - reader->offset) : 0;
    size_t to_copy = ((size_t)count < remaining) ? (size_t)count : remaining;

    if (to_copy > 0) {
        memcpy(buf, reader->data + reader->offset, to_copy);
        reader->offset += to_copy;
    }
    return (int)to_copy;
}

PLUGIN_EXPORT const char* plugin_get_extensions(void) {
    return "gif";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer) {
    if (!data || size < 6 || !out_buffer) return false;

    GifMemReader reader = { .data = data, .size = size, .offset = 0 };
    int err = 0;

    GifFileType *gif = DGifOpen(&reader, gif_read_mem_cb, &err);
    if (!gif) return false;

    if (DGifSlurp(gif) != GIF_OK || gif->ImageCount <= 0) {
        DGifCloseFile(gif, &err);
        return false;
    }

    int width = gif->SWidth;
    int height = gif->SHeight;
    int pitch = width * 4;

    uint8_t *pixels = (uint8_t *)calloc((size_t)pitch * (size_t)height, 1);
    if (!pixels) {
        DGifCloseFile(gif, &err);
        return false;
    }

    // Renderizar primer fotograma
    SavedImage *frame = &gif->SavedImages[0];
    ColorMapObject *cmap = frame->ImageDesc.ColorMap ? frame->ImageDesc.ColorMap : gif->SColorMap;

    if (!cmap) {
        free(pixels);
        DGifCloseFile(gif, &err);
        return false;
    }

    // Buscar índice transparente si existe en Graphics Control Extension
    int transparent_idx = -1;
    for (int i = 0; i < frame->ExtensionBlockCount; i++) {
        ExtensionBlock *eb = &frame->ExtensionBlocks[i];
        if (eb->Function == GRAPHICS_EXT_FUNC_CODE && eb->ByteCount >= 4) {
            if (eb->Bytes[0] & 0x01) {
                transparent_idx = (unsigned char)eb->Bytes[3];
            }
        }
    }

    int fw = frame->ImageDesc.Width;
    int fh = frame->ImageDesc.Height;
    int fx = frame->ImageDesc.Left;
    int fy = frame->ImageDesc.Top;

    for (int y = 0; y < fh; y++) {
        int dst_y = fy + y;
        if (dst_y < 0 || dst_y >= height) continue;

        for (int x = 0; x < fw; x++) {
            int dst_x = fx + x;
            if (dst_x < 0 || dst_x >= width) continue;

            uint8_t idx = frame->RasterBits[y * fw + x];
            uint8_t *dst = pixels + ((size_t)dst_y * (size_t)pitch) + ((size_t)dst_x * 4);

            if ((int)idx == transparent_idx || idx >= cmap->ColorCount) {
                dst[0] = 0;
                dst[1] = 0;
                dst[2] = 0;
                dst[3] = 0;
            } else {
                GifColorType c = cmap->Colors[idx];
                dst[0] = c.Red;
                dst[1] = c.Green;
                dst[2] = c.Blue;
                dst[3] = 255;
            }
        }
    }

    DGifCloseFile(gif, &err);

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