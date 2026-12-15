#include "image_plugin.h"
#include "anim_stream.h"
#include <gif_lib.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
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

// =========================================================================
// Lector único en memoria para DGifOpen y utilidades compartidas
// =========================================================================
typedef struct
{
    const uint8_t *data;
    size_t size;
    size_t offset;
} GifMemReader;

static int gif_read_mem_cb(GifFileType *gif, GifByteType *buf, int count)
{
    GifMemReader *reader = (GifMemReader *)gif->UserData;
    if (!reader || count <= 0)
        return 0;

    size_t remaining = (reader->offset < reader->size) ? (reader->size - reader->offset) : 0;
    size_t to_copy = ((size_t)count < remaining) ? (size_t)count : remaining;

    if (to_copy > 0)
    {
        memcpy(buf, reader->data + reader->offset, to_copy);
        reader->offset += to_copy;
    }
    return (int)to_copy;
}

static void gif_read_gcb_safe(GifFileType *gif, int frame_idx, GraphicsControlBlock *out_gcb)
{
    out_gcb->DisposalMode = DISPOSAL_UNSPECIFIED;
    out_gcb->UserInputFlag = false;
    out_gcb->DelayTime = 0;
    out_gcb->TransparentColor = NO_TRANSPARENT_COLOR;
    DGifSavedExtensionToGCB(gif, frame_idx, out_gcb);
}

static void gif_paint_frame_to_canvas(
    GifFileType *gif,
    int frame_idx,
    const GraphicsControlBlock *gcb,
    uint8_t *canvas,
    int canvas_w,
    int canvas_h)
{
    SavedImage *img = &gif->SavedImages[frame_idx];
    GifImageDesc *desc = &img->ImageDesc;
    ColorMapObject *cmap = desc->ColorMap ? desc->ColorMap : gif->SColorMap;
    if (!cmap || !img->RasterBits)
        return;

    static const int interlace_offset[4] = {0, 4, 2, 1};
    static const int interlace_jump[4] = {8, 8, 4, 2};

    int src_row = 0;
    int passes = desc->Interlace ? 4 : 1;

    for (int pass = 0; pass < passes; pass++)
    {
        int y = desc->Interlace ? interlace_offset[pass] : 0;
        int step = desc->Interlace ? interlace_jump[pass] : 1;

        for (; y < desc->Height && src_row < desc->Height; y += step, src_row++)
        {
            int dst_y = desc->Top + y;
            if (dst_y < 0 || dst_y >= canvas_h)
                continue;

            for (int x = 0; x < desc->Width; x++)
            {
                int dst_x = desc->Left + x;
                if (dst_x < 0 || dst_x >= canvas_w)
                    continue;

                uint8_t color_idx = img->RasterBits[src_row * desc->Width + x];
                if (gcb->TransparentColor != NO_TRANSPARENT_COLOR &&
                    color_idx == gcb->TransparentColor)
                {
                    continue;
                }

                if (color_idx < cmap->ColorCount)
                {
                    GifColorType c = cmap->Colors[color_idx];
                    size_t dst_idx = ((size_t)dst_y * (size_t)canvas_w + (size_t)dst_x) * 4;
                    canvas[dst_idx + 0] = c.Red;
                    canvas[dst_idx + 1] = c.Green;
                    canvas[dst_idx + 2] = c.Blue;
                    canvas[dst_idx + 3] = 255;
                }
            }
        }
    }
}

// =========================================================================
// 1. Contrato estático (Miniaturas, LibraryGrid y GIFs de 1 solo frame)
// =========================================================================
PLUGIN_EXPORT const char *plugin_get_name(void)
{
    return "GIF Decoder (giflib + anim_stream)";
}

PLUGIN_EXPORT const char *plugin_get_extensions(void)
{
    return "gif";
}

PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer)
{
    if (!data || size < 6 || !out_buffer)
        return false;

    GifMemReader reader = {.data = data, .size = size, .offset = 0};
    int err = 0;

    GifFileType *gif = DGifOpen(&reader, gif_read_mem_cb, &err);
    if (!gif)
        return false;

    if (DGifSlurp(gif) != GIF_OK || gif->ImageCount <= 0 ||
        gif->SWidth <= 0 || gif->SHeight <= 0)
    {
        DGifCloseFile(gif, &err);
        return false;
    }

    int width = gif->SWidth;
    int height = gif->SHeight;
    int pitch = width * 4;

    uint8_t *pixels = (uint8_t *)calloc((size_t)pitch * (size_t)height, 1);
    if (!pixels)
    {
        DGifCloseFile(gif, &err);
        return false;
    }

    GraphicsControlBlock gcb;
    gif_read_gcb_safe(gif, 0, &gcb);
    gif_paint_frame_to_canvas(gif, 0, &gcb, pixels, width, height);

    DGifCloseFile(gif, &err);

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

// =========================================================================
// 2. Contrato de streaming animado (delegado a anim_stream)
// =========================================================================
typedef struct
{
    uint8_t *raw_data;
    size_t raw_size;
    GifFileType *gif;

    uint8_t *canvas;
    uint8_t *prev_canvas;
    int canvas_w;
    int canvas_h;

    int current_frame;
    int prev_disposal;
    int prev_left, prev_top, prev_w, prev_h;
} GifStreamCtx;

static void gif_clear_rect_rgba(uint8_t *canvas, int cw, int ch, int left, int top, int w, int h)
{
    for (int y = top; y < top + h && y < ch; y++)
    {
        if (y < 0)
            continue;
        for (int x = left; x < left + w && x < cw; x++)
        {
            if (x < 0)
                continue;
            size_t idx = ((size_t)y * (size_t)cw + (size_t)x) * 4;
            canvas[idx + 0] = 0;
            canvas[idx + 1] = 0;
            canvas[idx + 2] = 0;
            canvas[idx + 3] = 0;
        }
    }
}

static bool gif_cb_next_frame(void *ctx, uint8_t *out_rgba, int pitch, int *out_delay_ms)
{
    GifStreamCtx *g = (GifStreamCtx *)ctx;
    if (!g || !g->gif || g->current_frame >= g->gif->ImageCount)
    {
        return false;
    }

    size_t total_bytes = (size_t)g->canvas_w * (size_t)g->canvas_h * 4;

    if (g->current_frame == 0)
    {
        memset(g->canvas, 0, total_bytes);
    }
    else if (g->prev_disposal == DISPOSE_BACKGROUND)
    {
        gif_clear_rect_rgba(g->canvas, g->canvas_w, g->canvas_h,
                            g->prev_left, g->prev_top, g->prev_w, g->prev_h);
    }
    else if (g->prev_disposal == DISPOSE_PREVIOUS && g->prev_canvas)
    {
        memcpy(g->canvas, g->prev_canvas, total_bytes);
    }

    SavedImage *img = &g->gif->SavedImages[g->current_frame];
    GifImageDesc *desc = &img->ImageDesc;

    GraphicsControlBlock gcb;
    gif_read_gcb_safe(g->gif, g->current_frame, &gcb);

    if (gcb.DisposalMode == DISPOSE_PREVIOUS && g->prev_canvas)
    {
        memcpy(g->prev_canvas, g->canvas, total_bytes);
    }

    gif_paint_frame_to_canvas(g->gif, g->current_frame, &gcb, g->canvas, g->canvas_w, g->canvas_h);

    int row_bytes = g->canvas_w * 4;
    for (int y = 0; y < g->canvas_h; y++)
    {
        memcpy(out_rgba + (size_t)y * (size_t)pitch,
               g->canvas + (size_t)y * (size_t)row_bytes,
               (size_t)row_bytes);
    }

    int delay_ms = gcb.DelayTime * 10;
    *out_delay_ms = (delay_ms >= 20) ? delay_ms : 100;

    g->prev_disposal = gcb.DisposalMode;
    g->prev_left = desc->Left;
    g->prev_top = desc->Top;
    g->prev_w = desc->Width;
    g->prev_h = desc->Height;
    g->current_frame++;
    return true;
}

static void gif_cb_reset(void *ctx)
{
    GifStreamCtx *g = (GifStreamCtx *)ctx;
    if (!g)
        return;
    g->current_frame = 0;
    g->prev_disposal = DISPOSAL_UNSPECIFIED;
}

static void gif_cb_destroy(void *ctx)
{
    GifStreamCtx *g = (GifStreamCtx *)ctx;
    if (!g)
        return;
    if (g->gif)
    {
        int err = 0;
        DGifCloseFile(g->gif, &err);
    }
    free(g->canvas);
    free(g->prev_canvas);
    free(g->raw_data);
    free(g);
}

PLUGIN_EXPORT AnimStreamPlayer *plugin_open_stream(const AnimStreamAPI *api, const uint8_t *data, size_t size)
{
    if (!api || !api->create || !data || size < 6)
        return NULL;

    GifStreamCtx *ctx = (GifStreamCtx *)calloc(1, sizeof(GifStreamCtx));
    if (!ctx)
        return NULL;

    ctx->raw_data = (uint8_t *)malloc(size);
    if (!ctx->raw_data)
    {
        free(ctx);
        return NULL;
    }
    memcpy(ctx->raw_data, data, size);
    ctx->raw_size = size;

    GifMemReader reader = {.data = ctx->raw_data, .size = ctx->raw_size, .offset = 0};
    int err = 0;
    ctx->gif = DGifOpen(&reader, gif_read_mem_cb, &err);
    if (!ctx->gif)
    {
        free(ctx->raw_data);
        free(ctx);
        return NULL;
    }

    if (DGifSlurp(ctx->gif) != GIF_OK || ctx->gif->ImageCount <= 1 ||
        ctx->gif->SWidth <= 0 || ctx->gif->SHeight <= 0)
    {
        DGifCloseFile(ctx->gif, &err);
        free(ctx->raw_data);
        free(ctx);
        return NULL;
    }
    ctx->canvas_w = ctx->gif->SWidth;
    ctx->canvas_h = ctx->gif->SHeight;
    size_t total_bytes = (size_t)ctx->canvas_w * (size_t)ctx->canvas_h * 4;
    ctx->canvas = (uint8_t *)calloc(1, total_bytes);
    ctx->prev_canvas = (uint8_t *)calloc(1, total_bytes);
    if (!ctx->canvas || !ctx->prev_canvas)
    {
        gif_cb_destroy(ctx);
        return NULL;
    }
    AnimDecoderCallbacks cbs = {
        .decoder_ctx = ctx,
        .next_frame = gif_cb_next_frame,
        .reset = gif_cb_reset,
        .destroy = gif_cb_destroy};
    return api->create(ctx->canvas_w, ctx->canvas_h, cbs);
}