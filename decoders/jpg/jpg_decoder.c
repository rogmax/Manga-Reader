#include "image_plugin.h"
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <jpeglib.h>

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
    struct jpeg_error_mgr pub;
    jmp_buf setjmp_buffer;
    char error_msg[JMSG_LENGTH_MAX];
} JpegErrorMgr;

static void jpg_error_exit(j_common_ptr cinfo) {
    JpegErrorMgr *err = (JpegErrorMgr *)cinfo->err;
    (*cinfo->err->format_message)(cinfo, err->error_msg);
    fprintf(stderr, "[JPG ERROR] libjpeg fallo: %s\n", err->error_msg);
    fflush(stderr);
    longjmp(err->setjmp_buffer, 1);
}

PLUGIN_EXPORT const char* plugin_get_extensions(void) {
    return "jpg,jpeg";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer) {
    if (!data || size < 4 || !out_buffer) return false;

    if (data[0] != 0xFF || data[1] != 0xD8) {
        return false;
    }

    struct jpeg_decompress_struct cinfo;
    JpegErrorMgr jerr;

    uint8_t *pixels = NULL;
    uint8_t *row_buffer = NULL;

    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpg_error_exit;

    if (setjmp(jerr.setjmp_buffer)) {
        free(row_buffer);
        free(pixels);
        jpeg_destroy_decompress(&cinfo);
        return false;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, data, (unsigned long)size);

    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }

    bool is_cmyk = (cinfo.jpeg_color_space == JCS_CMYK || cinfo.jpeg_color_space == JCS_YCCK);
    cinfo.out_color_space = is_cmyk ? JCS_CMYK : JCS_RGB;

    jpeg_start_decompress(&cinfo);

    int width = (int)cinfo.output_width;
    int height = (int)cinfo.output_height;
    int components = cinfo.output_components;
    int pitch = width * 4;

    pixels = (uint8_t *)malloc((size_t)pitch * (size_t)height);
    row_buffer = (uint8_t *)malloc((size_t)width * (size_t)components);

    if (!pixels || !row_buffer) {
        free(row_buffer);
        free(pixels);
        jpeg_destroy_decompress(&cinfo);
        return false;
    }

    while (cinfo.output_scanline < cinfo.output_height) {
        int current_y = (int)cinfo.output_scanline;
        JSAMPROW row_ptr = row_buffer;

        jpeg_read_scanlines(&cinfo, &row_ptr, 1);

        uint8_t *dst_row = pixels + ((size_t)current_y * (size_t)pitch);

        if (!is_cmyk) {
            for (int x = 0; x < width; x++) {
                dst_row[x * 4 + 0] = row_buffer[x * 3 + 0];
                dst_row[x * 4 + 1] = row_buffer[x * 3 + 1];
                dst_row[x * 4 + 2] = row_buffer[x * 3 + 2];
                dst_row[x * 4 + 3] = 255;
            }
        } else {
            for (int x = 0; x < width; x++) {
                int c = row_buffer[x * 4 + 0];
                int m = row_buffer[x * 4 + 1];
                int y = row_buffer[x * 4 + 2];
                int k = row_buffer[x * 4 + 3];
                dst_row[x * 4 + 0] = (uint8_t)((c * k) / 255);
                dst_row[x * 4 + 1] = (uint8_t)((m * k) / 255);
                dst_row[x * 4 + 2] = (uint8_t)((y * k) / 255);
                dst_row[x * 4 + 3] = 255;
            }
        }
    }

    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    free(row_buffer);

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
