#ifndef LIBRARY_GRID_H
#define LIBRARY_GRID_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include "core/plugin_manager.h"
#include "core/archive_manager.h"
#include "ui/browser_overlay.h"
#include "ui/text_renderer.h"
#include "ui/ui_theme.h"

#define THUMB_CACHE_MAX 256

typedef struct {
    char path[BROWSER_MAX_PATH];
    SDL_Time modify_time;
    SDL_Texture *tex;
    int w;
    int h;
    uint64_t last_used;
} ThumbCacheEntry;

typedef struct {
    BrowserEntry info;
    SDL_Texture *thumb_tex;
    int thumb_w;
    int thumb_h;
    bool thumb_requested;
    bool thumb_failed;
    ArchiveStatus status; // Estado de diagnóstico (OK, ENCRYPTED, CORRUPT, etc.)
} LibraryCard;

typedef struct {
    bool is_open;
    char current_dir[BROWSER_MAX_PATH];

    LibraryCard *cards;
    int count;
    int selected_index;
    float scroll_y;
    bool scrollbar_dragging;
    float scrollbar_drag_offset;


    // Caché persistente de miniaturas
    ThumbCacheEntry cache[THUMB_CACHE_MAX];
    int cache_count;
    uint64_t cache_clock;
    bool needs_scroll_to_selected;

    // Íconos PNG personalizados (assets/folder.png y assets/up.png)
    bool icons_loaded;
    SDL_Texture *icon_folder;
    int icon_folder_w;
    int icon_folder_h;
    SDL_Texture *icon_up;
    int icon_up_w;
    int icon_up_h;

    // Worker de miniaturas en segundo plano
    SDL_Thread *thumb_thread;
    SDL_Mutex *mutex;
    SDL_Condition *cond;
    bool worker_running;
    uint64_t directory_gen;

    int ready_card_index;
    uint64_t ready_gen;
    uint8_t *ready_pixels;
    int ready_w;
    int ready_h;

    PluginManager *pm;
    const ArchiveManager *am;
    TextRenderer text_ui;
} LibraryGrid;

void library_grid_init(LibraryGrid *lg, PluginManager *pm, const ArchiveManager *am);
void library_grid_destroy(LibraryGrid *lg);

void library_grid_open_dir(LibraryGrid *lg, const char *dir_path, const char *highlight_name);
void library_grid_close(LibraryGrid *lg);

bool library_grid_handle_event(
    LibraryGrid *lg,
    const SDL_Event *event,
    SDL_Window *window,
    char *out_selected_path,
    size_t max_len
);

void library_grid_render(LibraryGrid *lg, SDL_Renderer *renderer, int win_w, int win_h);

#endif
