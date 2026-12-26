#include "archive_plugin.h"
#include <mupdf/fitz.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PDF_RENDER_DPI 180.0f
#define EPUB_PAGE_W 600.0f
#define EPUB_PAGE_H 850.0f
#define EPUB_FONT_SIZE 14.0f

static SDL_Mutex *s_mupdf_mutex = NULL;
static fz_context *s_ctx = NULL;
static fz_document *s_cached_doc = NULL;
static char s_cached_path[2048] = {0};
static int s_cached_page_count = 0;

static void silent_warning_cb(void *user, const char *message)
{
    (void)user;
    (void)message;
}

static void ensure_mupdf_initialized(void)
{
    if (!s_mupdf_mutex)
    {
        s_mupdf_mutex = SDL_CreateMutex();
    }
    if (!s_ctx)
    {
        s_ctx = fz_new_context(NULL, NULL, 64 * 1024 * 1024); // Límite de caché interno 64 MB
        if (s_ctx)
        {
            fz_set_warning_callback(s_ctx, silent_warning_cb, NULL);
            fz_set_error_callback(s_ctx, silent_warning_cb, NULL);
            fz_register_document_handlers(s_ctx);
        }
    }
}

// Abre el documento o reutiliza el que ya está maquetado en caché (requiere s_mupdf_mutex bloqueado)
static fz_document *get_or_open_document_locked(const char *archive_path, int *out_pages)
{
    ensure_mupdf_initialized();
    if (!s_ctx || !archive_path)
        return NULL;

    if (s_cached_doc && strcmp(s_cached_path, archive_path) == 0)
    {
        if (out_pages)
            *out_pages = s_cached_page_count;
        return s_cached_doc;
    }

    if (s_cached_doc)
    {
        fz_drop_document(s_ctx, s_cached_doc);
        s_cached_doc = NULL;
        s_cached_path[0] = '\0';
        s_cached_page_count = 0;
    }

    fz_document *doc = NULL;
    int pages = 0;

    fz_try(s_ctx)
    {
        doc = fz_open_document(s_ctx, archive_path);
        if (fz_needs_password(s_ctx, doc))
        {
            fz_throw(s_ctx, FZ_ERROR_GENERIC, "Document is password protected");
        }
        // Maquetar libros reflowable (EPUB/FB2/MOBI) a tamaño estándar de novela
        fz_layout_document(s_ctx, doc, EPUB_PAGE_W, EPUB_PAGE_H, EPUB_FONT_SIZE);
        pages = fz_count_pages(s_ctx, doc);
    }
    fz_catch(s_ctx)
    {
        if (doc)
            fz_drop_document(s_ctx, doc);
        return NULL;
    }

    if (pages <= 0)
    {
        fz_drop_document(s_ctx, doc);
        return NULL;
    }

    s_cached_doc = doc;
    SDL_strlcpy(s_cached_path, archive_path, sizeof(s_cached_path));
    s_cached_page_count = pages;

    if (out_pages)
        *out_pages = pages;
    return s_cached_doc;
}

static uint8_t *pack_rgb_to_bmp_memory(const uint8_t *rgb, int width, int height, int stride, size_t *out_size)
{
    uint32_t row_bytes = (uint32_t)width * 4;
    uint32_t pixel_data_size = row_bytes * (uint32_t)height;
    uint32_t header_size = 54;
    uint32_t total_size = header_size + pixel_data_size;

    uint8_t *bmp = (uint8_t *)malloc(total_size);
    if (!bmp)
        return NULL;
    memset(bmp, 0, header_size);

    bmp[0] = 'B';
    bmp[1] = 'M';
    memcpy(bmp + 2, &total_size, 4);
    memcpy(bmp + 10, &header_size, 4);

    uint32_t info_size = 40;
    int32_t bmp_w = width;
    int32_t bmp_h = -height;
    uint16_t planes = 1;
    uint16_t bpp = 32;

    memcpy(bmp + 14, &info_size, 4);
    memcpy(bmp + 18, &bmp_w, 4);
    memcpy(bmp + 22, &bmp_h, 4);
    memcpy(bmp + 26, &planes, 2);
    memcpy(bmp + 28, &bpp, 2);
    memcpy(bmp + 34, &pixel_data_size, 4);

    uint8_t *dst = bmp + header_size;
    for (int y = 0; y < height; y++)
    {
        const uint8_t *src_row = rgb + ((size_t)y * (size_t)stride);
        uint8_t *dst_row = dst + ((size_t)y * (size_t)row_bytes);
        for (int x = 0; x < width; x++)
        {
            dst_row[x * 4 + 0] = src_row[x * 3 + 2];
            dst_row[x * 4 + 1] = src_row[x * 3 + 1];
            dst_row[x * 4 + 2] = src_row[x * 3 + 0];
            dst_row[x * 4 + 3] = 255;
        }
    }

    if (out_size)
        *out_size = total_size;
    return bmp;
}

PLUGIN_EXPORT const char *archive_plugin_get_extensions(void)
{
    return "pdf,epub,xps,fb2";
}

PLUGIN_EXPORT char **archive_plugin_list_entries(const char *archive_path, int *out_count)
{
    if (out_count)
        *out_count = 0;
    if (!archive_path)
        return NULL;

    ensure_mupdf_initialized();
    if (!s_mupdf_mutex)
        return NULL;

    SDL_LockMutex(s_mupdf_mutex);
    int page_count = 0;
    fz_document *doc = get_or_open_document_locked(archive_path, &page_count);
    SDL_UnlockMutex(s_mupdf_mutex);

    if (!doc || page_count <= 0)
        return NULL;

    char **list = (char **)malloc((size_t)page_count * sizeof(char *));
    if (!list)
        return NULL;

    for (int i = 0; i < page_count; i++)
    {
        char name[32];
        snprintf(name, sizeof(name), "page_%04d.bmp", i + 1);
        size_t len = strlen(name) + 1;
        list[i] = (char *)malloc(len);
        if (list[i])
        {
            memcpy(list[i], name, len);
        }
    }

    if (out_count)
        *out_count = page_count;
    return list;
}

PLUGIN_EXPORT void archive_plugin_free_list(char **list, int count)
{
    if (!list)
        return;
    for (int i = 0; i < count; i++)
    {
        free(list[i]);
    }
    free(list);
}

PLUGIN_EXPORT uint8_t *archive_plugin_extract_memory(
    const char *archive_path,
    const char *entry_name,
    size_t *out_size)
{
    if (out_size)
        *out_size = 0;
    if (!archive_path || !entry_name)
        return NULL;

    int page_num_1based = 0;
    if (sscanf(entry_name, "page_%d.bmp", &page_num_1based) != 1 || page_num_1based < 1)
    {
        return NULL;
    }
    int page_idx = page_num_1based - 1;

    ensure_mupdf_initialized();
    if (!s_mupdf_mutex)
        return NULL;

    SDL_LockMutex(s_mupdf_mutex);

    int total = 0;
    fz_document *doc = get_or_open_document_locked(archive_path, &total);
    fz_pixmap *pix = NULL;
    uint8_t *bmp_buffer = NULL;

    if (doc && page_idx >= 0 && page_idx < total)
    {
        fz_try(s_ctx)
        {
            float zoom = PDF_RENDER_DPI / 72.0f;
            fz_matrix ctm = fz_scale(zoom, zoom);
            pix = fz_new_pixmap_from_page_number(s_ctx, doc, page_idx, ctm, fz_device_rgb(s_ctx), 0);

            if (pix && pix->samples && pix->n == 3)
            {
                bmp_buffer = pack_rgb_to_bmp_memory(pix->samples, pix->w, pix->h, pix->stride, out_size);
            }
        }
        fz_catch(s_ctx)
        {
            bmp_buffer = NULL;
        }
        if (pix)
            fz_drop_pixmap(s_ctx, pix);
    }

    SDL_UnlockMutex(s_mupdf_mutex);
    return bmp_buffer;
}

PLUGIN_EXPORT void archive_plugin_free_memory(uint8_t *buffer)
{
    free(buffer);
}
PLUGIN_EXPORT ArchiveStatus archive_plugin_probe(const char *archive_path) {
    if (!archive_path) return ARCHIVE_STATUS_IO_ERROR;

    ensure_mupdf_initialized();
    if (!s_mupdf_mutex || !s_ctx) return ARCHIVE_STATUS_UNSUPPORTED;

    SDL_LockMutex(s_mupdf_mutex);

    fz_document *doc = NULL;
    int pages = 0;
    bool needs_pass = false;
    bool failed = false;

    fz_try(s_ctx) {
        doc = fz_open_document(s_ctx, archive_path);
        if (fz_needs_password(s_ctx, doc)) {
            needs_pass = true;
        } else {
            fz_layout_document(s_ctx, doc, EPUB_PAGE_W, EPUB_PAGE_H, EPUB_FONT_SIZE);
            pages = fz_count_pages(s_ctx, doc);
        }
    }
    fz_catch(s_ctx) {
        failed = true;
    }

    if (doc) fz_drop_document(s_ctx, doc);
    SDL_UnlockMutex(s_mupdf_mutex);

    if (needs_pass) return ARCHIVE_STATUS_ENCRYPTED;
    if (failed) return ARCHIVE_STATUS_CORRUPT;
    if (pages <= 0) return ARCHIVE_STATUS_EMPTY;
    return ARCHIVE_STATUS_OK;
}
