#include "prefetch_manager.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define PF_PATH_SIZE 1024
#define PF_EXT_SIZE 32

static void pf_extract_ext(const char *filepath, char *out_ext, size_t max_len) {
    SDL_strlcpy(out_ext, "bin", max_len);
    const char *filename = path_get_filename(filepath);
    const char *dot = strrchr(filename, '.');
    if (!dot || *(dot + 1) == '\0') return;

    size_t len = strlen(dot + 1);
    if (len >= max_len) return;

    for (size_t i = 0; i <= len; i++) {
        out_ext[i] = (char)tolower((unsigned char)dot[1 + i]);
    }
}

static LoadedPlugin* pf_find_plugin_by_ext(PluginManager *pm, const char *filepath) {
    char ext[PF_EXT_SIZE];
    pf_extract_ext(filepath, ext, sizeof(ext));

    for (int i = 0; i < pm->count; i++) {
        char copy[EXT_BUFFER_SIZE];
        SDL_strlcpy(copy, pm->items[i].extensions, sizeof(copy));

        char *token = strtok(copy, ",");
        while (token) {
            if (strcmp(token, ext) == 0) {
                return &pm->items[i];
            }
            token = strtok(NULL, ",");
        }
    }
    return NULL;
}

// Decodifica bytes en RAM hacia un ImageBuffer RGBA8888 (100% seguro para hilos secundarios)
static bool decode_bytes_to_buffer(
    PluginManager *pm,
    const char *virtual_filename,
    const uint8_t *data,
    size_t size,
    const char *temp_tag,
    ImageBuffer *out_buf,
    LoadedPlugin **out_plugin
) {
    if (!pm || !data || size == 0 || !out_buf || !out_plugin) return false;
    memset(out_buf, 0, sizeof(ImageBuffer));
    *out_plugin = NULL;

    // 1. Intentar decodificación directa en RAM si el plugin expone plugin_decode_memory
    LoadedPlugin *primary = pf_find_plugin_by_ext(pm, virtual_filename);
    if (primary && primary->handle) {
        DecodeMemoryFn mem_fn = (DecodeMemoryFn)SDL_LoadFunction(primary->handle, "plugin_decode_memory");
        if (mem_fn && mem_fn(data, size, out_buf) && out_buf->pixels) {
            *out_plugin = primary;
            return true;
        }
    }

    // 2. Respaldo con archivo temporal aislado por hilo (temp_tag: "main" o "bg")
    char ext[PF_EXT_SIZE];
    pf_extract_ext(virtual_filename, ext, sizeof(ext));

    const char *pref_dir = SDL_GetPrefPath("Manga Reader", "TempCache");
    if (!pref_dir) return false;

    char temp_path[PF_PATH_SIZE];
    SDL_snprintf(temp_path, sizeof(temp_path), "%spage_temp_%s.%s", pref_dir, temp_tag, ext);
    SDL_free((void *)pref_dir);

    SDL_IOStream *io = SDL_IOFromFile(temp_path, "wb");
    if (!io) return false;
    SDL_WriteIO(io, data, size);
    SDL_CloseIO(io);

    bool ok = false;
    if (primary && primary->decode(temp_path, out_buf) && out_buf->pixels) {
        *out_plugin = primary;
        ok = true;
    } else {
        for (int i = 0; i < pm->count; i++) {
            if (&pm->items[i] == primary) continue;
            if (pm->items[i].decode(temp_path, out_buf) && out_buf->pixels) {
                *out_plugin = &pm->items[i];
                ok = true;
                break;
            }
        }
    }

    SDL_RemovePath(temp_path);
    return ok;
}

// Carga y decodifica una página específica (desde disco o desde el contenedor) a RAM
static bool decode_page_to_ram(
    PluginManager *pm,
    const GalleryManager *gm,
    int page_index,
    const char *temp_tag,
    ImageBuffer *out_buf,
    LoadedPlugin **out_plugin
) {
    if (!pm || !gm || page_index < 0 || page_index >= gm->count) return false;
    const char *entry_path = gm->paths[page_index];

    if (!gm->is_archive) {
        size_t file_size = 0;
        void *file_data = SDL_LoadFile(entry_path, &file_size);
        if (!file_data || file_size == 0) {
            if (file_data) SDL_free(file_data);
            return false;
        }
        bool ok = decode_bytes_to_buffer(
            pm, entry_path, (const uint8_t *)file_data, file_size, temp_tag, out_buf, out_plugin
        );
        SDL_free(file_data);
        return ok;
    } else {
        size_t data_size = 0;
        uint8_t *data = archive_manager_extract_to_memory(gm->am, gm->archive_path, entry_path, &data_size);
        if (!data || data_size == 0) return false;

        bool ok = decode_bytes_to_buffer(
            pm, entry_path, data, data_size, temp_tag, out_buf, out_plugin
        );
        archive_manager_free_memory(gm->am, gm->archive_path, data);
        return ok;
    }
}

static void clear_slot(PrefetchSlot *slot) {
    if (slot->buffer.pixels && slot->owner_plugin) {
        slot->owner_plugin->free_buffer(&slot->buffer);
    }
    memset(&slot->buffer, 0, sizeof(ImageBuffer));
    slot->owner_plugin = NULL;
    slot->page_index = -1;
    slot->generation = 0;
}

static bool has_page_locked(const PrefetchManager *pf, int page_index) {
    for (int i = 0; i < PREFETCH_SLOTS; i++) {
        if (pf->slots[i].page_index == page_index && pf->slots[i].buffer.pixels != NULL) {
            return true;
        }
    }
    return false;
}

static void store_in_slot_locked(
    PrefetchManager *pf,
    int page_index,
    uint64_t gen,
    const ImageBuffer *buf,
    LoadedPlugin *owner
) {
    // 1. Buscar una ranura vacía o que ya tuviera esa página
    int chosen = -1;
    for (int i = 0; i < PREFETCH_SLOTS; i++) {
        if (pf->slots[i].page_index == -1 || pf->slots[i].page_index == page_index) {
            chosen = i;
            break;
        }
    }

    // 2. Si todas están llenas, desalojar la más lejana al target_index actual (o la más vieja)
    if (chosen == -1) {
        int max_dist = -1;
        uint64_t oldest_gen = UINT64_MAX;
        for (int i = 0; i < PREFETCH_SLOTS; i++) {
            int dist = abs(pf->slots[i].page_index - pf->target_index);
            if (dist > max_dist || (dist == max_dist && pf->slots[i].generation < oldest_gen)) {
                max_dist = dist;
                oldest_gen = pf->slots[i].generation;
                chosen = i;
            }
        }
    }

    clear_slot(&pf->slots[chosen]);
    pf->slots[chosen].page_index = page_index;
    pf->slots[chosen].generation = gen;
    pf->slots[chosen].buffer = *buf;
    pf->slots[chosen].owner_plugin = owner;
}

static int SDLCALL prefetch_worker_fn(void *userdata) {
    PrefetchManager *pf = (PrefetchManager *)userdata;

    SDL_LockMutex(pf->mutex);
    while (pf->running) {
        int candidate = -1;
        uint64_t current_gen = pf->generation;
        int target = pf->target_index;
        int total_pages = pf->gm ? pf->gm->count : 0;

        if (target >= 0 && total_pages > 0) {
            // Prioridad 1: Página siguiente (target + 1)
            if (target + 1 < total_pages && !has_page_locked(pf, target + 1)) {
                candidate = target + 1;
            }
            // Prioridad 2: Página anterior (target - 1)
            else if (target - 1 >= 0 && !has_page_locked(pf, target - 1)) {
                candidate = target - 1;
            }
        }

        if (candidate == -1) {
            SDL_WaitCondition(pf->cond, pf->mutex);
            continue;
        }

        // Liberar el mutex mientras se extrae y decodifica en CPU para no bloquear la UI
        SDL_UnlockMutex(pf->mutex);

        ImageBuffer buf = {0};
        LoadedPlugin *owner = NULL;
        bool decoded = decode_page_to_ram(pf->pm, pf->gm, candidate, "bg", &buf, &owner);

        SDL_LockMutex(pf->mutex);

        // Si el usuario sigue en la misma generación (o cerca), guardar en caché; si saltó lejos, descartar
        if (decoded && buf.pixels) {
            if (pf->running && abs(candidate - pf->target_index) <= 1 && pf->gm && pf->gm->count > 0) {
                store_in_slot_locked(pf, candidate, current_gen, &buf, owner);
                SDL_Log("[Prefetch] Pagina %d lista en RAM (%dx%d)", candidate + 1, buf.width, buf.height);
            } else {
                owner->free_buffer(&buf);
            }
        }
    }
    SDL_UnlockMutex(pf->mutex);
    return 0;
}

void prefetch_manager_init(PrefetchManager *pf, PluginManager *pm, const GalleryManager *gm) {
    if (!pf) return;
    memset(pf, 0, sizeof(PrefetchManager));
    pf->pm = pm;
    pf->gm = gm;
    pf->target_index = -1;
    pf->running = true;

    for (int i = 0; i < PREFETCH_SLOTS; i++) {
        pf->slots[i].page_index = -1;
    }

    pf->mutex = SDL_CreateMutex();
    pf->cond = SDL_CreateCondition();
    pf->worker_thread = SDL_CreateThread(prefetch_worker_fn, "VisorPrefetchWorker", pf);
}

void prefetch_manager_destroy(PrefetchManager *pf) {
    if (!pf) return;

    if (pf->mutex && pf->cond) {
        SDL_LockMutex(pf->mutex);
        pf->running = false;
        pf->target_index = -1;
        SDL_BroadcastCondition(pf->cond);
        SDL_UnlockMutex(pf->mutex);
    }

    if (pf->worker_thread) {
        SDL_WaitThread(pf->worker_thread, NULL);
        pf->worker_thread = NULL;
    }

    for (int i = 0; i < PREFETCH_SLOTS; i++) {
        clear_slot(&pf->slots[i]);
    }

    if (pf->cond) {
        SDL_DestroyCondition(pf->cond);
        pf->cond = NULL;
    }
    if (pf->mutex) {
        SDL_DestroyMutex(pf->mutex);
        pf->mutex = NULL;
    }
}

void prefetch_manager_reset(PrefetchManager *pf) {
    if (!pf || !pf->mutex) return;
    SDL_LockMutex(pf->mutex);
    pf->generation++;
    pf->target_index = -1;
    for (int i = 0; i < PREFETCH_SLOTS; i++) {
        clear_slot(&pf->slots[i]);
    }
    SDL_UnlockMutex(pf->mutex);
}

void prefetch_manager_notify_page(PrefetchManager *pf, int current_index) {
    if (!pf || !pf->mutex) return;
    SDL_LockMutex(pf->mutex);
    pf->generation++;
    pf->target_index = current_index;
    SDL_SignalCondition(pf->cond);
    SDL_UnlockMutex(pf->mutex);
}

static SDL_Texture* create_texture_from_buffer(
    SDL_Renderer *renderer,
    const ImageBuffer *buf,
    bool night_mode,
    int *out_w,
    int *out_h
) {
    SDL_Texture *tex = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STATIC,
        buf->width,
        buf->height
    );
    if (!tex) return NULL;

    if (night_mode) {
        size_t total_bytes = (size_t)buf->height * (size_t)buf->pitch;
        uint8_t *inv_pixels = (uint8_t *)malloc(total_bytes);
        if (inv_pixels) {
            for (int y = 0; y < buf->height; y++) {
                const uint8_t *src = buf->pixels + ((size_t)y * (size_t)buf->pitch);
                uint8_t *dst = inv_pixels + ((size_t)y * (size_t)buf->pitch);
                for (int x = 0; x < buf->width; x++) {
                    uint8_t ir = 255 - src[x * 4 + 0];
                    uint8_t ig = 255 - src[x * 4 + 1];
                    uint8_t ib = 255 - src[x * 4 + 2];
                    // Papel carbón suave (22) y tinta blanco hueso (228) para no cansar la vista
                    dst[x * 4 + 0] = (uint8_t)(22 + (ir * 206) / 255);
                    dst[x * 4 + 1] = (uint8_t)(22 + (ig * 206) / 255);
                    dst[x * 4 + 2] = (uint8_t)(22 + (ib * 206) / 255);
                    dst[x * 4 + 3] = src[x * 4 + 3];
                }
            }
            SDL_UpdateTexture(tex, NULL, inv_pixels, buf->pitch);
            free(inv_pixels);
        } else {
            SDL_UpdateTexture(tex, NULL, buf->pixels, buf->pitch);
        }
    } else {
        SDL_UpdateTexture(tex, NULL, buf->pixels, buf->pitch);
    }

    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    if (out_w) *out_w = buf->width;
    if (out_h) *out_h = buf->height;
    return tex;
}

SDL_Texture* prefetch_manager_get_texture(
    PrefetchManager *pf,
    SDL_Renderer *renderer,
    int page_index,
    bool night_mode,
    int *out_w,
    int *out_h
) {
    if (!pf || !renderer || !pf->gm || page_index < 0 || page_index >= pf->gm->count) return NULL;

    // 1. Revisar si el hilo en segundo plano ya dejó esta página lista en RAM
    SDL_LockMutex(pf->mutex);

    for (int i = 0; i < PREFETCH_SLOTS; i++) {
    if (pf->slots[i].page_index == page_index && pf->slots[i].buffer.pixels != NULL) {
    pf->slots[i].generation = ++pf->generation;
    SDL_Texture *tex = create_texture_from_buffer(renderer, &pf->slots[i].buffer, night_mode, out_w, out_h);
    SDL_UnlockMutex(pf->mutex);
    if (tex) {
        SDL_Log("[Cache HIT] Pagina %d subida a GPU al instante", page_index + 1);
        prefetch_manager_notify_page(pf, page_index);
    return tex;
    }
    break;
    }
}

SDL_UnlockMutex(pf->mutex);

// 2. Cache MISS (ej. primera página al abrir el tomo): decodificar en el hilo principal
ImageBuffer buf = {0};
LoadedPlugin *owner = NULL;

if (!decode_page_to_ram(pf->pm, pf->gm, page_index, "main", &buf, &owner) || !buf.pixels) {
    return NULL;
}
    SDL_Texture *tex = create_texture_from_buffer(renderer, &buf, night_mode, out_w, out_h);
    // Guardar también en caché por si el usuario va y vuelve rápido
    SDL_LockMutex(pf->mutex);
    uint64_t gen = ++pf->generation;
    store_in_slot_locked(pf, page_index, gen, &buf, owner);
    SDL_UnlockMutex(pf->mutex);
    prefetch_manager_notify_page(pf, page_index);
    return tex;
}