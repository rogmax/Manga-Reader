#include "image_plugin.h"
#include <webp/decode.h>
#include <webp/demux.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static FILE *open_file_utf8(const char *filepath)
{
    int wlen = MultiByteToWideChar(CP_UTF8, 0, filepath, -1, NULL, 0);
    if (wlen <= 0) return fopen(filepath, "rb");
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath) return fopen(filepath, "rb");
    MultiByteToWideChar(CP_UTF8, 0, filepath, -1, wpath, wlen);
    FILE *f = _wfopen(wpath, L"rb");
    free(wpath);
    return f;
}
#else
static FILE *open_file_utf8(const char *filepath)
{
    return fopen(filepath, "rb");
}
#endif


static bool decode_webp_from_buffer(const uint8_t *data, size_t size, ImageBuffer *out)
{
    if (!data || size == 0 || !out)
        return false;
    memset(out, 0, sizeof(ImageBuffer));

    WebPData webp_data = { data, size };
    WebPAnimDecoderOptions opt;
    WebPAnimDecoderOptionsInit(&opt);
    opt.color_mode = MODE_RGBA;

    WebPAnimDecoder *dec = WebPAnimDecoderNew(&webp_data, &opt);
    if (!dec)
    {
        // Respaldo con decodificador estático clásico
        int w = 0, h = 0;
        uint8_t *rgba = WebPDecodeRGBA(data, size, &w, &h);
        if (!rgba || w <= 0 || h <= 0)
        {
            if (rgba)
                WebPFree(rgba);
            return false;
        }
        size_t total = (size_t)w * (size_t)h * 4;
        out->pixels = (uint8_t *)malloc(total);
        if (!out->pixels)
        {
            WebPFree(rgba);
            return false;
        }
        memcpy(out->pixels, rgba, total);
        WebPFree(rgba);
        out->width = w;
        out->height = h;
        out->pitch = w * 4;
        return true;
    }

    WebPAnimInfo info;
    if (!WebPAnimDecoderGetInfo(dec, &info) || info.canvas_width == 0 || info.canvas_height == 0)
    {
        WebPAnimDecoderDelete(dec);
        return false;
    }

    uint8_t *frame_buf = NULL;
    int timestamp = 0;
    if (!WebPAnimDecoderGetNext(dec, &frame_buf, &timestamp) || !frame_buf)
    {
        WebPAnimDecoderDelete(dec);
        return false;
    }

    int w = (int)info.canvas_width;
    int h = (int)info.canvas_height;
    size_t total = (size_t)w * (size_t)h * 4;

    out->pixels = (uint8_t *)malloc(total);
    if (!out->pixels)
    {
        WebPAnimDecoderDelete(dec);
        return false;
    }

    memcpy(out->pixels, frame_buf, total);
    out->width = w;
    out->height = h;
    out->pitch = w * 4;

    WebPAnimDecoderDelete(dec);
    return true;
}

PLUGIN_EXPORT const char *plugin_get_name(void)
{
    return "WebP Decoder (libwebp + demux)";
}

PLUGIN_EXPORT const char *plugin_get_extensions(void)
{
    return "webp";
}

PLUGIN_EXPORT bool plugin_decode(const char *filepath, ImageBuffer *out_buffer)
{
    if (!filepath || !out_buffer)
        return false;

    FILE *f = open_file_utf8(filepath);
    if (!f)
        return false;

    if (fseek(f, 0, SEEK_END) != 0)
    {
        fclose(f);
        return false;
    }
    long fsize = ftell(f);
    if (fsize <= 0)
    {
        fclose(f);
        return false;
    }
    rewind(f);

    uint8_t *data = (uint8_t *)malloc((size_t)fsize);
    if (!data)
    {
        fclose(f);
        return false;
    }

    size_t read_bytes = fread(data, 1, (size_t)fsize, f);
    fclose(f);

    if (read_bytes != (size_t)fsize)
    {
        free(data);
        return false;
    }

    bool ok = decode_webp_from_buffer(data, (size_t)fsize, out_buffer);
    free(data);
    return ok;
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer)
{
    return decode_webp_from_buffer(data, size, out_buffer);
}

PLUGIN_EXPORT void plugin_free(ImageBuffer *buffer)
{
    if (!buffer)
        return;
    if (buffer->pixels)
    {
        free(buffer->pixels);
        buffer->pixels = NULL;
    }
    buffer->width = 0;
    buffer->height = 0;
    buffer->pitch = 0;
}
