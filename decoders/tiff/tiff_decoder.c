#include "image_plugin.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tiffio.h>

#if defined(_WIN32)
#include <windows.h>
static FILE *abrir_archivo_utf8(const char *filepath)
{
    int wlen = MultiByteToWideChar(CP_UTF8, 0, filepath, -1, NULL, 0);
    if (wlen <= 0)
        return NULL;
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath)
        return NULL;
    MultiByteToWideChar(CP_UTF8, 0, filepath, -1, wpath, wlen);
    FILE *fp = _wfopen(wpath, L"rb");
    free(wpath);
    return fp;
}
#else
static FILE *abrir_archivo_utf8(const char *filepath)
{
    return fopen(filepath, "rb");
}
#endif

typedef struct
{
    const uint8_t *data;
    toff_t size;
    toff_t offset;
} TiffMemReader;

static tmsize_t tiff_read_cb(thandle_t handle, void *buf, tmsize_t size)
{
    TiffMemReader *r = (TiffMemReader *)handle;
    if (!r || size <= 0 || r->offset >= r->size)
        return 0;
    toff_t avail = r->size - r->offset;
    tmsize_t to_read = ((toff_t)size < avail) ? size : (tmsize_t)avail;
    memcpy(buf, r->data + r->offset, (size_t)to_read);
    r->offset += (toff_t)to_read;
    return to_read;
}

static tmsize_t tiff_write_cb(thandle_t handle, void *buf, tmsize_t size)
{
    (void)handle;
    (void)buf;
    (void)size;
    return -1;
}

static toff_t tiff_seek_cb(thandle_t handle, toff_t off, int whence)
{
    TiffMemReader *r = (TiffMemReader *)handle;
    if (!r)
        return (toff_t)-1;
    toff_t new_off = 0;
    switch (whence)
    {
    case SEEK_SET:
        new_off = off;
        break;
    case SEEK_CUR:
        new_off = r->offset + off;
        break;
    case SEEK_END:
        new_off = r->size + off;
        break;
    default:
        return (toff_t)-1;
    }
    if (new_off > r->size)
        return (toff_t)-1;
    r->offset = new_off;
    return r->offset;
}

static int tiff_close_cb(thandle_t handle)
{
    (void)handle;
    return 0;
}

static toff_t tiff_size_cb(thandle_t handle)
{
    TiffMemReader *r = (TiffMemReader *)handle;
    return r ? r->size : 0;
}

static int tiff_map_cb(thandle_t handle, void **base, toff_t *size)
{
    (void)handle;
    (void)base;
    (void)size;
    return 0;
}

static void tiff_unmap_cb(thandle_t handle, void *base, toff_t size)
{
    (void)handle;
    (void)base;
    (void)size;
}

PLUGIN_EXPORT const char *plugin_get_extensions(void)
{
    return "tif,tiff";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer)
{
    if (!data || size < 8 || !out_buffer)
        return false;

    bool is_le = (data[0] == 'I' && data[1] == 'I' && (data[2] == 0x2A || data[2] == 0x2B) && data[3] == 0x00);
    bool is_be = (data[0] == 'M' && data[1] == 'M' && data[2] == 0x00 && (data[3] == 0x2A || data[3] == 0x2B));
    if (!is_le && !is_be)
        return false;

    TIFFSetErrorHandler(NULL);
    TIFFSetWarningHandler(NULL);

    TiffMemReader reader = {.data = data, .size = (toff_t)size, .offset = 0};

    TIFF *tif = TIFFClientOpen(
        "memory.tiff", "rm", (thandle_t)&reader,
        tiff_read_cb, tiff_write_cb, tiff_seek_cb,
        tiff_close_cb, tiff_size_cb, tiff_map_cb, tiff_unmap_cb);
    if (!tif)
        return false;

    uint32_t w = 0, h = 0;
    TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &w);
    TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &h);

    if (w == 0 || h == 0)
    {
        TIFFClose(tif);
        return false;
    }

    int width = (int)w;
    int height = (int)h;
    int pitch = width * 4;

    uint32_t *raster = (uint32_t *)malloc((size_t)width * (size_t)height * sizeof(uint32_t));
    if (!raster)
    {
        TIFFClose(tif);
        return false;
    }

    if (!TIFFReadRGBAImageOriented(tif, w, h, raster, ORIENTATION_TOPLEFT, 0))
    {
        free(raster);
        TIFFClose(tif);
        return false;
    }

    TIFFClose(tif);

    // Convertir de formato ABGR empaquetado de libtiff a bytes RGBA8888
    uint8_t *pixels = (uint8_t *)raster;
    size_t total_pixels = (size_t)width * (size_t)height;
    for (size_t i = 0; i < total_pixels; i++)
    {
        uint32_t px = raster[i];
        pixels[i * 4 + 0] = (uint8_t)TIFFGetR(px);
        pixels[i * 4 + 1] = (uint8_t)TIFFGetG(px);
        pixels[i * 4 + 2] = (uint8_t)TIFFGetB(px);
        pixels[i * 4 + 3] = (uint8_t)TIFFGetA(px);
    }

    out_buffer->pixels = pixels;
    out_buffer->width = width;
    out_buffer->height = height;
    out_buffer->pitch = pitch;
    return true;
}

PLUGIN_EXPORT bool plugin_decode(const char *filepath, ImageBuffer *out_buffer)
{
    if (!filepath || !out_buffer)
        return false;
    FILE *fp = abrir_archivo_utf8(filepath);
    if (!fp)
        return false;

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    rewind(fp);

    if (fsize <= 0)
    {
        fclose(fp);
        return false;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf)
    {
        fclose(fp);
        return false;
    }

    size_t read_bytes = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);

    bool ok = (read_bytes == (size_t)fsize) && plugin_decode_memory(buf, (size_t)fsize, out_buffer);
    free(buf);
    return ok;
}

PLUGIN_EXPORT void plugin_free(ImageBuffer *buffer)
{
    if (buffer && buffer->pixels)
    {
        free(buffer->pixels);
        buffer->pixels = NULL;
        buffer->width = 0;
        buffer->height = 0;
        buffer->pitch = 0;
    }
}
