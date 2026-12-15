#ifndef APP_CONTROLLER_H
#define APP_CONTROLLER_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include "core/plugin_manager.h"
#include "core/archive_manager.h"
#include "core/gallery_manager.h"
#include "core/prefetch_manager.h"
#include "ui/viewport.h"
#include "ui/page_renderer.h"
#include "ui/library_grid.h"
#include "ui/cascade_view.h"

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    bool running;

    // Servicios (Core)
    PluginManager plugins;
    ArchiveManager archives;
    GalleryManager gallery;
    PrefetchManager prefetch;

    // Vistas (UI)
    Viewport viewport;
    PageRenderer page_view;
    LibraryGrid library;

    // Modos de lectura
    bool manga_mode;
    bool dual_page_mode;
    bool night_mode;        // Modo lectura nocturna (invierte páginas para lectura cómoda)

    int esc_press_count;
    CascadeView cascade;
    bool cursor_hidden;     // Estado del cursor hidden en modo lectura
    bool cursor_moved;
    char current_source_path[BROWSER_MAX_PATH];
} AppController;

bool app_init(AppController *app);
void app_destroy(AppController *app);
void app_restore_last_session(AppController *app);

bool app_open_path(AppController *app, const char *target_path);
void app_handle_event(AppController *app, const SDL_Event *event);
void app_render(AppController *app);

void app_show_welcome_screen(AppController *app);
void app_toggle_library_view(AppController *app);

#endif
