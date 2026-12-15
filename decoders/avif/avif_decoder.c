#include "image_plugin.h"
#include "anim_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <avif/avif.h>

typedef struct {
    uint8_t *raw_data;
    size_t raw_size;
    avifDecoder *decoder;
    int width;
    int height;
} AvifStreamCtx;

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
    return "avif,avis";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer) {
    if (!data || size == 0 || !out_buffer) return false;

    avifDecoder *decoder = avifDecoderCreate();
    if (!decoder) return false;
    decoder->strictFlags = AVIF_STRICT_DISABLED;

    if (avifDecoderSetIOMemory(decoder, data, size) != AVIF_RESULT_OK) {
        avifDecoderDestroy(decoder);
        return false;
    }

    if (avifDecoderParse(decoder) != AVIF_RESULT_OK || avifDecoderNextImage(decoder) != AVIF_RESULT_OK) {
        avifDecoderDestroy(decoder);
        return false;
    }

    int width = (int)decoder->image->width;
    int height = (int)decoder->image->height;
    int pitch = width * 4;

    uint8_t *pixels = (uint8_t *)malloc((size_t)pitch * (size_t)height);
    if (!pixels) {
        avifDecoderDestroy(decoder);
        return false;
    }

    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, decoder->image);
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.depth = 8;
    rgb.pixels = pixels;
    rgb.rowBytes = (uint32_t)pitch;

    if (avifImageYUVToRGB(decoder->image, &rgb) != AVIF_RESULT_OK) {
        free(pixels);
        avifDecoderDestroy(decoder);
        return false;
    }

    avifDecoderDestroy(decoder);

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
///////

static bool avif_cb_next_frame(void *ctx, uint8_t *out_rgba, int pitch, int *out_delay_ms) {
    AvifStreamCtx *a = (AvifStreamCtx *)ctx;
    if (!a || !a->decoder) return false;

    avifResult res = avifDecoderNextImage(a->decoder);
    if (res == AVIF_RESULT_NO_IMAGES_REMAINING) {
        return false; // Fin de ciclo -> anim_stream llamará a reset()
    }
    if (res != AVIF_RESULT_OK || !a->decoder->image) {
        return false;
    }

    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, a->decoder->image);
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.depth = 8;
    rgb.pixels = out_rgba;
    rgb.rowBytes = (uint32_t)pitch;

    if (avifImageYUVToRGB(a->decoder->image, &rgb) != AVIF_RESULT_OK) {
        return false;
    }

    // imageTiming.duration está expresado en segundos (double)
    int delay_ms = (int)(a->decoder->imageTiming.duration * 1000.0 + 0.5);
    *out_delay_ms = (delay_ms >= 10) ? delay_ms : 100;
    return true;
}

static void avif_cb_reset(void *ctx) {
    AvifStreamCtx *a = (AvifStreamCtx *)ctx;
    if (a && a->decoder) {
        avifDecoderReset(a->decoder);
    }
}

static void avif_cb_destroy(void *ctx) {
    AvifStreamCtx *a = (AvifStreamCtx *)ctx;
    if (!a) return;
    if (a->decoder) {
        avifDecoderDestroy(a->decoder);
    }
    free(a->raw_data);
    free(a);
}

PLUGIN_EXPORT AnimStreamPlayer* plugin_open_stream(const AnimStreamAPI *api, const uint8_t *data, size_t size) {
    if (!api || !api->create || !data || size == 0) return NULL;

    AvifStreamCtx *ctx = (AvifStreamCtx *)calloc(1, sizeof(AvifStreamCtx));
    if (!ctx) return NULL;

    ctx->raw_data = (uint8_t *)malloc(size);
    if (!ctx->raw_data) {
        free(ctx);
        return NULL;
    }
    memcpy(ctx->raw_data, data, size);
    ctx->raw_size = size;

    ctx->decoder = avifDecoderCreate();
    if (!ctx->decoder) {
        free(ctx->raw_data);
        free(ctx);
        return NULL;
    }
    ctx->decoder->maxThreads = 4;

    // Permitir secuencias animadas (ignorar restricción de ítem primario único)
    ctx->decoder->strictFlags = AVIF_STRICT_DISABLED;

    if (avifDecoderSetIOMemory(ctx->decoder, ctx->raw_data, ctx->raw_size) != AVIF_RESULT_OK ||
        avifDecoderParse(ctx->decoder) != AVIF_RESULT_OK) {
        avif_cb_destroy(ctx);
        return NULL;
    }

    // Si tiene 1 solo fotograma (AVIF estático), delegar al flujo estático normal
    if (ctx->decoder->imageCount <= 1 || !ctx->decoder->image ||
        ctx->decoder->image->width == 0 || ctx->decoder->image->height == 0) {
        avif_cb_destroy(ctx);
        return NULL;
    }

    ctx->width = (int)ctx->decoder->image->width;
    ctx->height = (int)ctx->decoder->image->height;

    AnimDecoderCallbacks cbs = {
        .decoder_ctx = ctx,
        .next_frame  = avif_cb_next_frame,
        .reset       = avif_cb_reset,
        .destroy     = avif_cb_destroy
    };

    return api->create(ctx->width, ctx->height, cbs);
}
