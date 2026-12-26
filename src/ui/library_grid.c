#include "ui/library_grid.h"
#include "core/gallery_manager.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "ui/ui_theme.h"

static SDL_Time get_file_mtime(const char *path);
static ThumbCacheEntry *cache_lookup(LibraryGrid *lg, const char *path, SDL_Time mtime);
static void cache_insert(LibraryGrid *lg, const char *path, SDL_Time mtime, SDL_Texture *tex, int w, int h);
static void cache_destroy_all(LibraryGrid *lg);
static bool compute_scrollbar_rects(
    const LibraryGrid *lg,
    int win_w,
    int win_h,
    SDL_FRect *out_track,
    SDL_FRect *out_thumb,
    float *out_max_scroll);

static int natural_cmp_grid(const char *s1, const char *s2)
{
    while (*s1 && *s2)
    {
        if (isdigit((unsigned char)*s1) && isdigit((unsigned char)*s2))
        {
            char *e1 = NULL, *e2 = NULL;
            unsigned long n1 = strtoul(s1, &e1, 10);
            unsigned long n2 = strtoul(s2, &e2, 10);
            if (n1 != n2)
                return (n1 < n2) ? -1 : 1;
            s1 = e1;
            s2 = e2;
        }
        else
        {
            int c1 = tolower((unsigned char)*s1);
            int c2 = tolower((unsigned char)*s2);
            if (c1 != c2)
                return c1 - c2;
            s1++;
            s2++;
        }
    }
    return (unsigned char)*s1 - (unsigned char)*s2;
}

static int compare_cards(const void *a, const void *b)
{
    const LibraryCard *ca = (const LibraryCard *)a;
    const LibraryCard *cb = (const LibraryCard *)b;
    if (ca->info.type == ENTRY_PARENT_DIR)
        return -1;
    if (cb->info.type == ENTRY_PARENT_DIR)
        return 1;

    bool a_dir = (ca->info.type == ENTRY_DIRECTORY);
    bool b_dir = (cb->info.type == ENTRY_DIRECTORY);
    if (a_dir != b_dir)
        return a_dir ? -1 : 1;

    return natural_cmp_grid(ca->info.name, cb->info.name);
}

static void clean_slashes(char *p)
{
    size_t len = strlen(p);
    while (len > 1 && (p[len - 1] == '/' || p[len - 1] == '\\'))
    {
        if (len == 3 && p[1] == ':')
            break;
        p[len - 1] = '\0';
        len--;
    }
}

static void parent_dir_of(const char *path, char *out, size_t max_len)
{
    char tmp[BROWSER_MAX_PATH];
    SDL_strlcpy(tmp, path, sizeof(tmp));
    clean_slashes(tmp);

    const char *s1 = strrchr(tmp, '/');
    const char *s2 = strrchr(tmp, '\\');
    const char *slash = (s1 > s2) ? s1 : s2;
    if (!slash)
    {
        SDL_strlcpy(out, ".", max_len);
        return;
    }
    size_t len = (size_t)(slash - tmp);
    if (len == 2 && tmp[1] == ':')
        len = 3;
    else if (len == 0)
        len = 1;
    if (len >= max_len)
        len = max_len - 1;
    memcpy(out, tmp, len);
    out[len] = '\0';
}

// Reduce un buffer RGBA8888 grande a una miniatura ligera usando muestreo bilineal/vecino rápido
static uint8_t *downscale_rgba(const uint8_t *src, int src_w, int src_h, int src_pitch, int *out_w, int *out_h)
{
    float scale_x = (float)UI_THUMB_MAX_W / (float)src_w;
    float scale_y = (float)UI_THUMB_MAX_H / (float)src_h;
    float scale = (scale_x < scale_y) ? scale_x : scale_y;
    if (scale > 1.0f)
        scale = 1.0f;

    int dst_w = (int)(src_w * scale);
    int dst_h = (int)(src_h * scale);
    if (dst_w < 1)
        dst_w = 1;
    if (dst_h < 1)
        dst_h = 1;

    uint8_t *dst = (uint8_t *)malloc((size_t)dst_w * (size_t)dst_h * 4);
    if (!dst)
        return NULL;

    for (int y = 0; y < dst_h; y++)
    {
        int sy = (int)((float)y / scale);
        if (sy >= src_h)
            sy = src_h - 1;
        const uint8_t *src_row = src + ((size_t)sy * (size_t)src_pitch);
        uint8_t *dst_row = dst + ((size_t)y * (size_t)dst_w * 4);

        for (int x = 0; x < dst_w; x++)
        {
            int sx = (int)((float)x / scale);
            if (sx >= src_w)
                sx = src_w - 1;
            memcpy(dst_row + x * 4, src_row + sx * 4, 4);
        }
    }

    *out_w = dst_w;
    *out_h = dst_h;
    return dst;
}

// Busca y decodifica la portada (primera imagen) de un archivo, tomo o carpeta
// Busca y decodifica la portada (primera imagen) de un archivo, tomo o carpeta
static uint8_t *extract_cover_thumbnail(
    PluginManager *pm,
    const ArchiveManager *am,
    const char *item_path,
    BrowserEntryType type,
    int *out_w,
    int *out_h)
{
    if (type == ENTRY_PARENT_DIR)
        return NULL;

    GalleryManager temp_gm;
    gallery_init(&temp_gm);
    bool use_temp_gm = false;

    const char *first_entry = NULL;
    uint8_t *raw_data = NULL;
    size_t raw_size = 0;
    bool from_sdl = false;

    if (type == ENTRY_IMAGE)
    {
        // Si es una imagen suelta, leerla directamente sin escanear el resto de la carpeta
        first_entry = item_path;
        raw_data = (uint8_t *)SDL_LoadFile(item_path, &raw_size);
        from_sdl = true;
    }
    else
    {
        // Si es una carpeta o tomo comprimido (.cbz/.pdf), buscar su primera página ordenada
        if (!gallery_load_from_file(&temp_gm, pm, am, item_path) || temp_gm.count <= 0)
        {
            gallery_destroy(&temp_gm);
            return NULL;
        }
        use_temp_gm = true;
        first_entry = temp_gm.paths[0];

        if (!temp_gm.is_archive)
        {
            raw_data = (uint8_t *)SDL_LoadFile(first_entry, &raw_size);
            from_sdl = true;
        }
        else
        {
            raw_data = archive_manager_extract_to_memory(am, temp_gm.archive_path, first_entry, &raw_size);
        }
    }

    if (!raw_data || raw_size == 0)
    {
        if (raw_data && from_sdl)
            SDL_free(raw_data);
        if (use_temp_gm)
            gallery_destroy(&temp_gm);
        return NULL;
    }

    // 1. Intento directo por extensión (O(1), sin probar decoders innecesarios)
    ImageBuffer img = {0};
    LoadedPlugin *used = NULL;
    const char *ext_dot = strrchr(path_get_filename(first_entry), '.');

    if (ext_dot && *(ext_dot + 1) != '\0')
    {
        const char *ext = ext_dot + 1;
        for (int i = 0; i < pm->count; i++)
        {
            if (SDL_strcasestr(pm->items[i].extensions, ext) != NULL && pm->items[i].handle)
            {
                DecodeMemoryFn mem_fn = (DecodeMemoryFn)SDL_LoadFunction(pm->items[i].handle, "plugin_decode_memory");
                if (mem_fn && mem_fn(raw_data, raw_size, &img) && img.pixels)
                {
                    used = &pm->items[i];
                    break;
                }
            }
        }
    }

    // 2. Respaldo inteligente por Magic Bytes (O(1)): solo invoca el plugin real si la firma coincide
    if (!used)
    {
        const char *magic_ext = plugin_manager_detect_magic_ext(raw_data, raw_size);
        if (magic_ext)
        {
            for (int i = 0; i < pm->count; i++)
            {
                if (pm->items[i].handle && SDL_strcasestr(pm->items[i].extensions, magic_ext) != NULL)
                {
                    DecodeMemoryFn mem_fn = (DecodeMemoryFn)SDL_LoadFunction(pm->items[i].handle, "plugin_decode_memory");
                    if (mem_fn && mem_fn(raw_data, raw_size, &img) && img.pixels)
                    {
                        used = &pm->items[i];
                        break;
                    }
                }
            }
        }
    }

    if (from_sdl)
        SDL_free(raw_data);
    else
        archive_manager_free_memory(am, temp_gm.archive_path, raw_data);

    if (use_temp_gm)
        gallery_destroy(&temp_gm);

    if (!used || !img.pixels)
        return NULL;

    uint8_t *thumb = downscale_rgba(img.pixels, img.width, img.height, img.pitch, out_w, out_h);
    used->free_buffer(&img);
    return thumb;
}

static int SDLCALL thumb_worker_fn(void *userdata)
{
    LibraryGrid *lg = (LibraryGrid *)userdata;

    SDL_LockMutex(lg->mutex);
    while (lg->worker_running)
    {
        // Esperar si el grid está cerrado o si ya hay una miniatura lista pendiente de subir a GPU
        if (!lg->is_open || lg->ready_pixels != NULL)
        {
            SDL_WaitCondition(lg->cond, lg->mutex);
            continue;
        }

        int target_idx = -1;
        for (int i = 0; i < lg->count; i++)
        {
            if (lg->cards[i].info.type != ENTRY_PARENT_DIR &&
                !lg->cards[i].thumb_requested &&
                !lg->cards[i].thumb_failed)
            {
                target_idx = i;
                lg->cards[i].thumb_requested = true;
                break;
            }
        }

        if (target_idx == -1)
        {
            SDL_WaitCondition(lg->cond, lg->mutex);
            continue;
        }

        uint64_t gen = lg->directory_gen;
        char path_copy[BROWSER_MAX_PATH];
        SDL_strlcpy(path_copy, lg->cards[target_idx].info.full_path, sizeof(path_copy));
        BrowserEntryType type = lg->cards[target_idx].info.type;

        SDL_UnlockMutex(lg->mutex);

        int tw = 0, th = 0;
        uint8_t *thumb = extract_cover_thumbnail(lg->pm, lg->am, path_copy, type, &tw, &th);

        SDL_LockMutex(lg->mutex);
        if (lg->worker_running && lg->directory_gen == gen && target_idx < lg->count)
        {
            if (thumb)
            {
                lg->ready_card_index = target_idx;
                lg->ready_gen = gen;
                lg->ready_pixels = thumb;
                lg->ready_w = tw;
                lg->ready_h = th;
            }
            else
            {
                lg->cards[target_idx].thumb_failed = true;
                if (type == ENTRY_ARCHIVE && lg->am)
                {
                    lg->cards[target_idx].status = archive_manager_probe_file(lg->am, path_copy);
                }
                else
                {
                    lg->cards[target_idx].status = ARCHIVE_STATUS_CORRUPT;
                }
            }
        }
        else
        {
            free(thumb);
        }
    }
    SDL_UnlockMutex(lg->mutex);
    return 0;
}

static void clear_cards_locked(LibraryGrid *lg)
{
    if (lg->ready_pixels)
    {
        free(lg->ready_pixels);
        lg->ready_pixels = NULL;
    }
    lg->ready_card_index = -1;

    if (lg->cards)
    {
        for (int i = 0; i < lg->count; i++)
        {
            if (lg->cards[i].thumb_tex)
            {
                //                SDL_DestroyTexture(lg->cards[i].thumb_tex);
            }
        }
        free(lg->cards);
        lg->cards = NULL;
    }
    lg->count = 0;
    lg->selected_index = 0;
    lg->scroll_y = 0.0f;
    lg->scrollbar_dragging = false;
}

void library_grid_init(LibraryGrid *lg, PluginManager *pm, const ArchiveManager *am)
{
    if (!lg)
        return;
    memset(lg, 0, sizeof(LibraryGrid));
    text_renderer_init(&lg->text_ui);

    lg->pm = pm;
    lg->am = am;
    lg->ready_card_index = -1;
    lg->worker_running = true;

    const char *home = SDL_GetUserFolder(SDL_FOLDER_PICTURES);
    if (!home)
        home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    SDL_strlcpy(lg->current_dir, home ? home : ".", sizeof(lg->current_dir));
    clean_slashes(lg->current_dir);

    lg->mutex = SDL_CreateMutex();
    lg->cond = SDL_CreateCondition();
    lg->thumb_thread = SDL_CreateThread(thumb_worker_fn, "VisorThumbWorker", lg);
}

void library_grid_destroy(LibraryGrid *lg)
{
    if (!lg)
        return;

    SDL_LockMutex(lg->mutex);
    lg->worker_running = false;
    lg->is_open = false;
    SDL_BroadcastCondition(lg->cond);
    SDL_UnlockMutex(lg->mutex);

    if (lg->thumb_thread)
    {
        SDL_WaitThread(lg->thumb_thread, NULL);
    }

    SDL_LockMutex(lg->mutex);
    clear_cards_locked(lg);
    cache_destroy_all(lg);
    SDL_UnlockMutex(lg->mutex);

    SDL_DestroyCondition(lg->cond);

    if (lg->icon_folder)
        SDL_DestroyTexture(lg->icon_folder);
    if (lg->icon_up)
        SDL_DestroyTexture(lg->icon_up);

    text_renderer_destroy(&lg->text_ui);

    SDL_DestroyMutex(lg->mutex);
}

void library_grid_close(LibraryGrid *lg)
{
    if (!lg)
        return;
    SDL_LockMutex(lg->mutex);
    lg->is_open = false;
    SDL_UnlockMutex(lg->mutex);
}

void library_grid_open_dir(LibraryGrid *lg, const char *dir_path, const char *highlight_name)
{

    if (!lg)
        return;
    const char *target = (dir_path && dir_path[0] != '\0') ? dir_path : lg->current_dir;
    char resolved_dir[BROWSER_MAX_PATH];
    SDL_PathInfo info;
    if (SDL_GetPathInfo(target, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
    {
        SDL_strlcpy(resolved_dir, target, sizeof(resolved_dir));
        clean_slashes(resolved_dir);
    }
    else
    {
        parent_dir_of(target, resolved_dir, sizeof(resolved_dir));
    }

    // Unificar separadores a '/' para evitar mezclar '\' y '/' en config.json
    for (char *p = resolved_dir; *p; p++)
    {
        if (*p == '\\')
            *p = '/';
    }

    int raw_count = 0;
    char **items = SDL_GlobDirectory(resolved_dir, "*", 0, &raw_count);

    SDL_LockMutex(lg->mutex);
    lg->directory_gen++;
    clear_cards_locked(lg);
    SDL_strlcpy(lg->current_dir, resolved_dir, sizeof(lg->current_dir));

    lg->cards = (LibraryCard *)calloc((size_t)(raw_count + 2), sizeof(LibraryCard));
    int idx = 0;

    char parent[BROWSER_MAX_PATH];
    parent_dir_of(lg->current_dir, parent, sizeof(parent));
    if (strcmp(parent, lg->current_dir) != 0)
    {
        SDL_strlcpy(lg->cards[idx].info.name, ".. (Subir)", sizeof(lg->cards[idx].info.name));
        SDL_strlcpy(lg->cards[idx].info.full_path, parent, sizeof(lg->cards[idx].info.full_path));
        lg->cards[idx].info.type = ENTRY_PARENT_DIR;
        idx++;
    }
    if (items)
    {
        bool is_root = (strlen(lg->current_dir) == 3 && lg->current_dir[1] == ':');
        for (int i = 0; i < raw_count; i++)
        {
            if (items[i][0] == '.')
                continue;
            char full[BROWSER_MAX_PATH];
            if (is_root)
                SDL_snprintf(full, sizeof(full), "%s%s", lg->current_dir, items[i]);
            else
                SDL_snprintf(full, sizeof(full), "%s/%s", lg->current_dir, items[i]);
            SDL_PathInfo item_info;
            if (!SDL_GetPathInfo(full, &item_info))
                continue;
            BrowserEntryType type;
            if (item_info.type == SDL_PATHTYPE_DIRECTORY)
            {
                type = ENTRY_DIRECTORY;
            }
            else if (item_info.type == SDL_PATHTYPE_FILE)
            {
                if (lg->am && archive_manager_supports_file(lg->am, items[i]))
                    type = ENTRY_ARCHIVE;
                else if (lg->pm && plugin_manager_supports_file(lg->pm, items[i]))
                    type = ENTRY_IMAGE;
                else
                    continue;
            }
            else
            {
                continue;
            }
            SDL_strlcpy(lg->cards[idx].info.name, items[i], sizeof(lg->cards[idx].info.name));
            SDL_strlcpy(lg->cards[idx].info.full_path, full, sizeof(lg->cards[idx].info.full_path));
            lg->cards[idx].info.type = type;
            idx++;
        }
        SDL_free(items);
    }
    lg->count = idx;
    if (lg->count > 1)
    {
        qsort(lg->cards, (size_t)lg->count, sizeof(LibraryCard), compare_cards);
    }
    lg->needs_scroll_to_selected = false;
    for (int i = 0; i < lg->count; i++)
    {
        if (lg->cards[i].info.type == ENTRY_PARENT_DIR)
            continue;

        // 1. Buscar miniatura en caché
        SDL_Time mtime = get_file_mtime(lg->cards[i].info.full_path);
        ThumbCacheEntry *hit = cache_lookup(lg, lg->cards[i].info.full_path, mtime);
        if (hit && hit->tex)
        {
            lg->cards[i].thumb_tex = hit->tex;
            lg->cards[i].thumb_w = hit->w;
            lg->cards[i].thumb_h = hit->h;
            lg->cards[i].thumb_requested = true;
        }

        // 2. Resaltar y marcar auto-scroll hacia el tomo del que saliste
        if (highlight_name && highlight_name[0] != '\0' &&
            SDL_strcasecmp(lg->cards[i].info.name, highlight_name) == 0)
        {
            lg->selected_index = i;
            lg->needs_scroll_to_selected = true;
        }
    }
    lg->is_open = true;
    SDL_SignalCondition(lg->cond);
    SDL_UnlockMutex(lg->mutex);
}
static int compute_columns(int win_w)
{
    int cols = (int)((win_w - UI_GRID_CARD_GAP) / (UI_GRID_CARD_W + UI_GRID_CARD_GAP));
    return (cols < 1) ? 1 : cols;
}
static void ensure_card_visible(LibraryGrid *lg, int win_w, int win_h)
{
    if (lg->count <= 0)
        return;
    int cols = compute_columns(win_w);
    int row = lg->selected_index / cols;
    float card_top = (float)row * (UI_GRID_CARD_H + UI_GRID_CARD_GAP);
    float card_bottom = card_top + UI_GRID_CARD_H;
    float view_h = (float)win_h - UI_GRID_HEADER_H - UI_GRID_CARD_GAP;
    if (card_top < lg->scroll_y)
        lg->scroll_y = card_top;
    else if (card_bottom > lg->scroll_y + view_h)
        lg->scroll_y = card_bottom - view_h;
    if (lg->scroll_y < 0.0f)
        lg->scroll_y = 0.0f;
}
bool library_grid_handle_event(
    LibraryGrid *lg,
    const SDL_Event *event,
    SDL_Window *window,
    char *out_selected_path,
    size_t max_len)
{
    if (!lg || !lg->is_open || !event)
        return false;
    int win_w = 0, win_h = 0;
    SDL_GetWindowSizeInPixels(window, &win_w, &win_h);
    int cols = compute_columns(win_w);
    switch (event->type)
    {
    case SDL_EVENT_KEY_DOWN:
    {
        switch (event->key.key)
        {
        case SDLK_ESCAPE:
        case SDLK_TAB:
            library_grid_close(lg);
            return false;
        case SDLK_RIGHT:
            if (lg->selected_index + 1 < lg->count)
                lg->selected_index++;
            ensure_card_visible(lg, win_w, win_h);
            return false;
        case SDLK_LEFT:
            if (lg->selected_index > 0)
                lg->selected_index--;
            ensure_card_visible(lg, win_w, win_h);
            return false;
        case SDLK_DOWN:
            if (lg->selected_index + cols < lg->count)
                lg->selected_index += cols;
            else if (lg->count > 0)
                lg->selected_index = lg->count - 1;
            ensure_card_visible(lg, win_w, win_h);
            return false;
        case SDLK_UP:
            if (lg->selected_index - cols >= 0)
                lg->selected_index -= cols;
            else
                lg->selected_index = 0;
            ensure_card_visible(lg, win_w, win_h);
            return false;
        case SDLK_BACKSPACE:
        {
            char parent[BROWSER_MAX_PATH];
            parent_dir_of(lg->current_dir, parent, sizeof(parent));
            library_grid_open_dir(lg, parent, path_get_filename(lg->current_dir));
            return false;
        }
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:
        {

            if (lg->count <= 0)
                return false;

            BrowserEntry sel = lg->cards[lg->selected_index].info;
            if (sel.type == ENTRY_ARCHIVE &&
                lg->cards[lg->selected_index].status != ARCHIVE_STATUS_OK &&
                lg->cards[lg->selected_index].thumb_failed)
            {
                return false; // No cierra el grid ni intenta abrir un archivo roto/cifrado
            }

            if (sel.type == ENTRY_PARENT_DIR)
            {
                library_grid_open_dir(lg, sel.full_path, path_get_filename(lg->current_dir));
                return false;
            }
            else
            {
                // Tanto si es carpeta, tomo o imagen, delegamos al controlador para que la abra
                // (y si la carpeta contiene subcarpetas, el controlador volverá a abrir el grid dentro de ella)
                SDL_strlcpy(out_selected_path, sel.full_path, max_len);
                library_grid_close(lg);
                return true;
            }
        }
        }
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL:
    {
        lg->scroll_y -= event->wheel.y * UI_GRID_SCROLL_STEP;
        int total_rows = (lg->count + cols - 1) / cols;
        float max_scroll = (float)total_rows * (UI_GRID_CARD_H + UI_GRID_CARD_GAP) - ((float)win_h - UI_GRID_HEADER_H);
        if (max_scroll < 0.0f)
            max_scroll = 0.0f;
        if (lg->scroll_y < 0.0f)
            lg->scroll_y = 0.0f;
        if (lg->scroll_y > max_scroll)
            lg->scroll_y = max_scroll;
        return false;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
    {
        if (event->button.button == SDL_BUTTON_LEFT && lg->scrollbar_dragging)
        {
            lg->scrollbar_dragging = false;
            return false;
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    {

        float mx = (event->type == SDL_EVENT_MOUSE_MOTION) ? event->motion.x : event->button.x;
        float my = (event->type == SDL_EVENT_MOUSE_MOTION) ? event->motion.y : event->button.y;

        SDL_FRect track, thumb;
        float max_scroll = 0.0f;
        if (compute_scrollbar_rects(lg, win_w, win_h, &track, &thumb, &max_scroll))
        {
            // Continuar arrastrando el thumb
            if (event->type == SDL_EVENT_MOUSE_MOTION && lg->scrollbar_dragging)
            {
                float travel = track.h - thumb.h;
                if (travel > 0.0f)
                {
                    float new_thumb_y = my - lg->scrollbar_drag_offset;
                    float ratio = (new_thumb_y - track.y) / travel;
                    if (ratio < 0.0f) ratio = 0.0f;
                    if (ratio > 1.0f) ratio = 1.0f;
                    lg->scroll_y = ratio * max_scroll;
                }
                return false;
            }

            // Clic izquierdo sobre la pista o el thumb de la barra
            if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                event->button.button == SDL_BUTTON_LEFT &&
                mx >= track.x - 4.0f && mx <= track.x + track.w + 4.0f &&
                my >= track.y && my <= track.y + track.h)
            {
                lg->scrollbar_dragging = true;
                if (my >= thumb.y && my <= thumb.y + thumb.h)
                {
                    lg->scrollbar_drag_offset = my - thumb.y;
                }
                else
                {
                    // Salto directo al punto donde hiciste clic
                    lg->scrollbar_drag_offset = thumb.h * 0.5f;
                    float travel = track.h - thumb.h;
                    float ratio = (travel > 0.0f) ? ((my - lg->scrollbar_drag_offset - track.y) / travel) : 0.0f;
                    if (ratio < 0.0f) ratio = 0.0f;
                    if (ratio > 1.0f) ratio = 1.0f;
                    lg->scroll_y = ratio * max_scroll;
                }
                return false;
            }
        }

        
        if (my > UI_GRID_HEADER_H && lg->count > 0)
        {
            float grid_w = (float)cols * UI_GRID_CARD_W + (float)(cols - 1) * UI_GRID_CARD_GAP;
            float start_x = ((float)win_w - grid_w) * 0.5f;
            if (start_x < UI_GRID_CARD_GAP)
                start_x = UI_GRID_CARD_GAP;
            float rel_x = mx - start_x;
            float rel_y = my - UI_GRID_HEADER_H - UI_GRID_CARD_GAP + lg->scroll_y;
            if (rel_x >= 0.0f && rel_y >= 0.0f)
            {
                int col = (int)(rel_x / (UI_GRID_CARD_W + UI_GRID_CARD_GAP));
                int row = (int)(rel_y / (UI_GRID_CARD_H + UI_GRID_CARD_GAP));
                float in_card_x = rel_x - (float)col * (UI_GRID_CARD_W + UI_GRID_CARD_GAP);
                float in_card_y = rel_y - (float)row * (UI_GRID_CARD_H + UI_GRID_CARD_GAP);
                if (col < cols && in_card_x <= UI_GRID_CARD_W && in_card_y <= UI_GRID_CARD_H)
                {
                    int idx = row * cols + col;
                    if (idx >= 0 && idx < lg->count)
                    {
                        lg->selected_index = idx;
                        if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.button == SDL_BUTTON_LEFT)
                        {
                            BrowserEntry sel = lg->cards[idx].info;
                            if (sel.type == ENTRY_ARCHIVE &&
                                lg->cards[idx].status != ARCHIVE_STATUS_OK &&
                                lg->cards[idx].thumb_failed)
                            {
                                return false; // No cierra el grid ni intenta abrir un archivo roto/cifrado
                            }

                            if (sel.type == ENTRY_PARENT_DIR)
                            {
                                library_grid_open_dir(lg, sel.full_path, path_get_filename(lg->current_dir));
                                return false;
                            }
                            else
                            {
                                SDL_strlcpy(out_selected_path, sel.full_path, max_len);
                                library_grid_close(lg);
                                return true;
                            }
                        }
                    }
                }
            }
        }
        break;
    }
    }
    return false;
}

///
static void ensure_ui_icons_loaded(LibraryGrid *lg, SDL_Renderer *renderer)
{
    if (lg->icons_loaded || !renderer || !lg->pm)
        return;
    lg->icons_loaded = true;

    const char *base = SDL_GetBasePath();
    if (!base)
        return;

    char path_folder[BROWSER_MAX_PATH];
    char path_up[BROWSER_MAX_PATH];
    SDL_snprintf(path_folder, sizeof(path_folder), "%sassets/folder.png", base);
    SDL_snprintf(path_up, sizeof(path_up), "%sassets/up.png", base);

    lg->icon_folder = plugin_manager_load_texture(lg->pm, renderer, path_folder, &lg->icon_folder_w, &lg->icon_folder_h);
    lg->icon_up = plugin_manager_load_texture(lg->pm, renderer, path_up, &lg->icon_up_w, &lg->icon_up_h);
}

// Dibuja un ícono PNG centrado dentro del recuadro de portada (limitado a 110x110 px para que luzca nítido)
static void draw_centered_icon(SDL_Renderer *renderer, SDL_FRect box, SDL_Texture *tex, int iw, int ih)
{
    if (!tex || iw <= 0 || ih <= 0)
        return;

    float max_dim = UI_GRID_ICON_MAX_DIM;
    float sx = max_dim / (float)iw;
    float sy = max_dim / (float)ih;
    float s = (sx < sy) ? sx : sy;

    float dw = (float)iw * s;
    float dh = (float)ih * s;

    SDL_FRect dst = {
        box.x + (box.w - dw) * 0.5f,
        box.y + (box.h - dh) * 0.5f,
        dw, dh};
    SDL_RenderTexture(renderer, tex, NULL, &dst);
}

// Avanza al siguiente carácter UTF-8 sin cortar bytes multibyte (tildes, ñ, kanjis) a la mitad
static size_t next_utf8_char_offset(const char *str, size_t current_offset, size_t total_len)
{
    if (current_offset >= total_len)
        return total_len;
    size_t next = current_offset + 1;
    while (next < total_len && ((unsigned char)str[next] & 0xC0) == 0x80)
    {
        next++;
    }
    return next;
}

// Dibuja el nombre de la tarjeta en hasta 3 renglones midiendo el ancho real en píxeles (UTF-8)
static void draw_card_multiline_label(
    TextRenderer *tr,
    SDL_Renderer *renderer,
    float x,
    float y,
    float max_w,
    SDL_Color color,
    const char *text)
{
    size_t total_len = strlen(text);
    size_t offset = 0;
    float line_h = UI_GRID_LABEL_LINE_H;
    const int max_lines = UI_GRID_LABEL_MAX_LINES;

    for (int line = 0; line < max_lines && offset < total_len; line++)
    {
        size_t end_offset = offset;
        size_t last_good_offset = offset;

        while (end_offset < total_len)
        {
            size_t candidate = next_utf8_char_offset(text, end_offset, total_len);
            int w = text_renderer_measure_width(tr, 1, text + offset, candidate - offset);
            if (w > (int)max_w && last_good_offset > offset)
            {
                break;
            }
            last_good_offset = candidate;
            end_offset = candidate;
        }

        char chunk[128];
        size_t take = last_good_offset - offset;
        if (take >= sizeof(chunk))
            take = sizeof(chunk) - 1;
        memcpy(chunk, text + offset, take);
        chunk[take] = '\0';

        // Si en el 3er renglón aún queda texto, añadir "..." al final sin romper UTF-8
        if (line == max_lines - 1 && last_good_offset < total_len)
        {
            while (take > 0 && ((unsigned char)chunk[take - 1] & 0xC0) == 0x80)
            {
                take--;
            }
            if (take > 0)
                take--;
            chunk[take] = '\0';
            SDL_strlcat(chunk, "...", sizeof(chunk));
        }

        int line_w = text_renderer_measure_width(tr, 1, chunk, strlen(chunk));
        float draw_x = x + (max_w - (float)line_w) * 0.5f;
        if (draw_x < x)
            draw_x = x;

        text_renderer_draw(tr, renderer, draw_x, y + (float)line * line_h, 1, color, chunk);
        offset = last_good_offset;
    }
}

void library_grid_render(LibraryGrid *lg, SDL_Renderer *renderer, int win_w, int win_h)
{
    if (!lg || !lg->is_open || !renderer)
        return;

    ensure_ui_icons_loaded(lg, renderer);

    if (lg->needs_scroll_to_selected && lg->count > 0)
    {
        int cols = compute_columns(win_w);
        int row = lg->selected_index / cols;
        float view_h = (float)win_h - UI_GRID_HEADER_H - UI_GRID_CARD_GAP;
        float card_center = (float)row * (UI_GRID_CARD_H + UI_GRID_CARD_GAP) + UI_GRID_CARD_H * 0.5f;

        lg->scroll_y = card_center - view_h * 0.5f;

        int total_rows = (lg->count + cols - 1) / cols;
        float max_scroll = (float)total_rows * (UI_GRID_CARD_H + UI_GRID_CARD_GAP) - view_h;
        if (max_scroll < 0.0f)
            max_scroll = 0.0f;
        if (lg->scroll_y < 0.0f)
            lg->scroll_y = 0.0f;
        if (lg->scroll_y > max_scroll)
            lg->scroll_y = max_scroll;

        lg->needs_scroll_to_selected = false;
    }

    // 1. Subir a GPU la miniatura que haya terminado el hilo en segundo plano
    SDL_LockMutex(lg->mutex);
    if (lg->ready_pixels != NULL)
    {
        if (lg->ready_gen == lg->directory_gen && lg->ready_card_index >= 0 && lg->ready_card_index < lg->count)
        {
            SDL_Texture *tex = SDL_CreateTexture(
                renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, lg->ready_w, lg->ready_h);
            if (tex)
            {
                SDL_UpdateTexture(tex, NULL, lg->ready_pixels, lg->ready_w * 4);
                SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);

                const char *cpath = lg->cards[lg->ready_card_index].info.full_path;
                SDL_Time mtime = get_file_mtime(cpath);
                cache_insert(lg, cpath, mtime, tex, lg->ready_w, lg->ready_h);

                lg->cards[lg->ready_card_index].thumb_tex = tex;
                lg->cards[lg->ready_card_index].thumb_w = lg->ready_w;
                lg->cards[lg->ready_card_index].thumb_h = lg->ready_h;
            }
        }
        free(lg->ready_pixels);
        lg->ready_pixels = NULL;
        lg->ready_card_index = -1;
        SDL_SignalCondition(lg->cond);
    }
    SDL_UnlockMutex(lg->mutex);

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Fondo oscuro
    SDL_SetRenderDrawColor(renderer, UI_COL_BG_OVERLAY.r, UI_COL_BG_OVERLAY.g, UI_COL_BG_OVERLAY.b, UI_COL_BG_OVERLAY.a);
    SDL_FRect bg = {0.0f, 0.0f, (float)win_w, (float)win_h};
    SDL_RenderFillRect(renderer, &bg);

    int cols = compute_columns(win_w);
    float grid_w = (float)cols * UI_GRID_CARD_W + (float)(cols - 1) * UI_GRID_CARD_GAP;
    float start_x = ((float)win_w - grid_w) * 0.5f;
    if (start_x < UI_GRID_CARD_GAP)
        start_x = UI_GRID_CARD_GAP;

    SDL_Color col_badge = UI_COL_TEXT_BADGE;
    SDL_Color col_muted = UI_COL_TEXT_MUTED;
    SDL_Color col_up = UI_COL_TEXT_UP;
    SDL_Color col_selected = UI_COL_TEXT_SELECTED;
    SDL_Color col_normal = UI_COL_TEXT_NORMAL;

    // Dibujar tarjetas visibles
    for (int i = 0; i < lg->count; i++)
    {
        int row = i / cols;
        int col = i % cols;

        float x = start_x + (float)col * (UI_GRID_CARD_W + UI_GRID_CARD_GAP);
        float y = UI_GRID_HEADER_H + UI_GRID_CARD_GAP + (float)row * (UI_GRID_CARD_H + UI_GRID_CARD_GAP) - lg->scroll_y;

        if (y + UI_GRID_CARD_H < UI_GRID_HEADER_H || y > (float)win_h)
            continue;

        const LibraryCard *card = &lg->cards[i];
        bool selected = (i == lg->selected_index);

        if (selected)
            SDL_SetRenderDrawColor(renderer, UI_COL_CARD_SELECTED.r, UI_COL_CARD_SELECTED.g, UI_COL_CARD_SELECTED.b, UI_COL_CARD_SELECTED.a);
        else
            SDL_SetRenderDrawColor(renderer, UI_COL_CARD_BG.r, UI_COL_CARD_BG.g, UI_COL_CARD_BG.b, UI_COL_CARD_BG.a);
        SDL_FRect card_rect = {x, y, UI_GRID_CARD_W, UI_GRID_CARD_H};
        SDL_RenderFillRect(renderer, &card_rect);

        SDL_FRect cover_box = {
            x + UI_GRID_CARD_PADDING,
            y + UI_GRID_CARD_PADDING,
            UI_GRID_CARD_W - (UI_GRID_CARD_PADDING * 2.0f),
            UI_GRID_CARD_H - UI_GRID_LABEL_AREA_H};
        SDL_SetRenderDrawColor(renderer, UI_COL_COVER_BOX.r, UI_COL_COVER_BOX.g, UI_COL_COVER_BOX.b, UI_COL_COVER_BOX.a);

        SDL_RenderFillRect(renderer, &cover_box);

        if (card->thumb_tex && card->thumb_w > 0 && card->thumb_h > 0)
        {
            float sx = cover_box.w / (float)card->thumb_w;
            float sy = cover_box.h / (float)card->thumb_h;
            float s = (sx < sy) ? sx : sy;
            float dw = (float)card->thumb_w * s;
            float dh = (float)card->thumb_h * s;
            SDL_FRect dst = {
                cover_box.x + (cover_box.w - dw) * 0.5f,
                cover_box.y + (cover_box.h - dh) * 0.5f,
                dw, dh};
            SDL_RenderTexture(renderer, card->thumb_tex, NULL, &dst);
        }
        else if (card->info.type == ENTRY_PARENT_DIR)
        {
            if (lg->icon_up)
            {
                draw_centered_icon(renderer, cover_box, lg->icon_up, lg->icon_up_w, lg->icon_up_h);
            }
            else
            {
                text_renderer_draw(&lg->text_ui, renderer,
                                   cover_box.x + UI_GRID_FALLBACK_UP_X,
                                   cover_box.y + cover_box.h * UI_GRID_FALLBACK_TEXT_Y,
                                   1, col_up, "Subir");
            }
        }
        else if (card->thumb_failed)
        {
            if (card->info.type == ENTRY_ARCHIVE && card->status != ARCHIVE_STATUS_OK)
            {
                const char *err_label = (card->status == ARCHIVE_STATUS_ENCRYPTED) ? "Cifrado"
                                        : (card->status == ARCHIVE_STATUS_CORRUPT) ? "Corrupto"
                                        : (card->status == ARCHIVE_STATUS_EMPTY)   ? "Vacío"
                                                                                   : "No compatible";
                int err_w = text_renderer_measure_width(&lg->text_ui, 0, err_label, strlen(err_label));
                float err_x = cover_box.x + (cover_box.w - (float)err_w) * 0.5f;
                text_renderer_draw(&lg->text_ui, renderer,
                                   err_x,
                                   cover_box.y + cover_box.h * UI_GRID_FALLBACK_TEXT_Y,
                                   0, col_badge, err_label);
            }
            else if (lg->icon_folder)
            {
                draw_centered_icon(renderer, cover_box, lg->icon_folder, lg->icon_folder_w, lg->icon_folder_h);
            }
        }
        else
        {
            text_renderer_draw(&lg->text_ui, renderer,
                               cover_box.x + UI_GRID_FALLBACK_LOAD_X,
                               cover_box.y + cover_box.h * UI_GRID_FALLBACK_TEXT_Y,
                               0, col_muted, "Cargando...");
        }

        // Etiqueta de tipo en esquina superior izquierda
        const char *tag = "UP";
        if (card->info.type == ENTRY_DIRECTORY)
            tag = "DIR";
        else if (card->info.type == ENTRY_IMAGE)
            tag = "IMG";
        else if (card->info.type == ENTRY_ARCHIVE)
        {
            if (card->status == ARCHIVE_STATUS_ENCRYPTED)
                tag = "CIFRADO";
            else if (card->status == ARCHIVE_STATUS_CORRUPT)
                tag = "DAÑADO";
            else if (card->status == ARCHIVE_STATUS_UNSUPPORTED)
                tag = "NO COMP";
            else
                tag = "TOMO";
        }

        SDL_SetRenderDrawColor(renderer, UI_COL_BADGE_BG.r, UI_COL_BADGE_BG.g, UI_COL_BADGE_BG.b, UI_COL_BADGE_BG.a);

        int tag_w = text_renderer_measure_width(&lg->text_ui, 0, tag, strlen(tag));
        float badge_w = (float)tag_w + (UI_GRID_BADGE_TEXT_PAD_X * 2.0f);
        if (badge_w < UI_GRID_BADGE_W)
            badge_w = UI_GRID_BADGE_W;

        SDL_FRect badge_bg = {
            cover_box.x + UI_GRID_BADGE_OFFSET,
            cover_box.y + UI_GRID_BADGE_OFFSET,
            badge_w,
            UI_GRID_BADGE_H};
        SDL_RenderFillRect(renderer, &badge_bg);
        text_renderer_draw(&lg->text_ui, renderer,
                           badge_bg.x + UI_GRID_BADGE_TEXT_PAD_X,
                           badge_bg.y + UI_GRID_BADGE_TEXT_PAD_Y,
                           0, col_badge, tag);

        // Nombre debajo de la portada en hasta 3 renglones (TrueType UTF-8)
        draw_card_multiline_label(
            &lg->text_ui, renderer,
            x + UI_GRID_CARD_PADDING,
            y + UI_GRID_CARD_H - UI_GRID_LABEL_TOP_OFFSET,
            UI_GRID_CARD_W - (UI_GRID_CARD_PADDING * 2.0f),
            selected ? col_selected : col_normal,
            card->info.name);

        if (selected)
        {
            SDL_SetRenderDrawColor(renderer, UI_COL_CARD_BORDER.r, UI_COL_CARD_BORDER.g, UI_COL_CARD_BORDER.b, UI_COL_CARD_BORDER.a);
            SDL_RenderRect(renderer, &card_rect);
        }
    }

    // Barra superior fija (Header)
    SDL_SetRenderDrawColor(renderer, UI_COL_HEADER_BG.r, UI_COL_HEADER_BG.g, UI_COL_HEADER_BG.b, UI_COL_HEADER_BG.a);
    SDL_FRect header = {0.0f, 0.0f, (float)win_w, UI_GRID_HEADER_H};
    SDL_RenderFillRect(renderer, &header);

    // Barra de desplazamiento vertical (si el contenido supera el alto visible)
    SDL_FRect sb_track, sb_thumb;
    if (compute_scrollbar_rects(lg, win_w, win_h, &sb_track, &sb_thumb, NULL))
    {
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 28);
        SDL_RenderFillRect(renderer, &sb_track);

        if (lg->scrollbar_dragging)
            SDL_SetRenderDrawColor(renderer, UI_COL_CARD_BORDER.r, UI_COL_CARD_BORDER.g, UI_COL_CARD_BORDER.b, 240);
        else
            SDL_SetRenderDrawColor(renderer, 190, 195, 210, 180);

        SDL_RenderFillRect(renderer, &sb_thumb);
    }

    char title[BROWSER_MAX_PATH + 32];
    SDL_snprintf(title, sizeof(title), "Biblioteca: %s", lg->current_dir);
    text_renderer_draw(&lg->text_ui, renderer, UI_GRID_HEADER_PAD_X, UI_GRID_HEADER_TITLE_Y, 2, UI_COL_TEXT_TITLE, title);

    text_renderer_draw(
        &lg->text_ui, renderer, UI_GRID_HEADER_PAD_X, UI_GRID_HEADER_HINT_Y, 0, UI_COL_TEXT_HINT,
        "[Clic / Enter] Abrir   [Backspace] Subir carpeta   [Tab / Esc] Volver al lector");
}

//
static SDL_Time get_file_mtime(const char *path)
{
    SDL_PathInfo info;
    if (SDL_GetPathInfo(path, &info))
    {
        return info.modify_time;
    }
    return 0;
}

static ThumbCacheEntry *cache_lookup(LibraryGrid *lg, const char *path, SDL_Time mtime)
{
    for (int i = 0; i < lg->cache_count; i++)
    {
        if (lg->cache[i].modify_time == mtime && strcmp(lg->cache[i].path, path) == 0)
        {
            lg->cache[i].last_used = ++lg->cache_clock;
            return &lg->cache[i];
        }
    }
    return NULL;
}

static void cache_insert(LibraryGrid *lg, const char *path, SDL_Time mtime, SDL_Texture *tex, int w, int h)
{
    // 1. Si ya existía la ruta con otra fecha, reemplazarla
    int slot = -1;
    for (int i = 0; i < lg->cache_count; i++)
    {
        if (strcmp(lg->cache[i].path, path) == 0)
        {
            slot = i;
            break;
        }
    }

    // 2. Si hay espacio libre, usar el siguiente hueco
    if (slot == -1 && lg->cache_count < THUMB_CACHE_MAX)
    {
        slot = lg->cache_count++;
    }

    // 3. Si el caché está lleno (256 portadas), reciclar la menos usada recientemente (LRU)
    if (slot == -1)
    {
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < lg->cache_count; i++)
        {
            if (lg->cache[i].last_used < oldest)
            {
                oldest = lg->cache[i].last_used;
                slot = i;
            }
        }
    }

    if (lg->cache[slot].tex)
    {
        SDL_DestroyTexture(lg->cache[slot].tex);
    }

    SDL_strlcpy(lg->cache[slot].path, path, sizeof(lg->cache[slot].path));
    lg->cache[slot].modify_time = mtime;
    lg->cache[slot].tex = tex;
    lg->cache[slot].w = w;
    lg->cache[slot].h = h;
    lg->cache[slot].last_used = ++lg->cache_clock;
}

static void cache_destroy_all(LibraryGrid *lg)
{
    for (int i = 0; i < lg->cache_count; i++)
    {
        if (lg->cache[i].tex)
        {
            SDL_DestroyTexture(lg->cache[i].tex);
            lg->cache[i].tex = NULL;
        }
    }
    lg->cache_count = 0;
}

static bool compute_scrollbar_rects(
    const LibraryGrid *lg,
    int win_w,
    int win_h,
    SDL_FRect *out_track,
    SDL_FRect *out_thumb,
    float *out_max_scroll)
{
    int cols = compute_columns(win_w);
    int total_rows = (lg->count + cols - 1) / cols;
    float view_h = (float)win_h - UI_GRID_HEADER_H;
    float content_h = (float)total_rows * (UI_GRID_CARD_H + UI_GRID_CARD_GAP) + UI_GRID_CARD_GAP;

    if (view_h <= 0.0f || content_h <= view_h)
    {
        if (out_max_scroll) *out_max_scroll = 0.0f;
        return false;
    }

    float max_scroll = content_h - view_h;
    if (out_max_scroll) *out_max_scroll = max_scroll;

    float bar_w = 10.0f;
    float margin = 4.0f;
    SDL_FRect track = {
        (float)win_w - bar_w - margin,
        UI_GRID_HEADER_H + margin,
        bar_w,
        view_h - (margin * 2.0f)
    };

    float thumb_h = track.h * (view_h / content_h);
    if (thumb_h < 32.0f) thumb_h = 32.0f;
    if (thumb_h > track.h) thumb_h = track.h;

    float ratio = (max_scroll > 0.0f) ? (lg->scroll_y / max_scroll) : 0.0f;
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;

    SDL_FRect thumb = {
        track.x,
        track.y + ratio * (track.h - thumb_h),
        track.w,
        thumb_h
    };

    if (out_track) *out_track = track;
    if (out_thumb) *out_thumb = thumb;
    return true;
}
