#include "app/app_controller.h"
#include "app/linux_integration.h"
#include "ui/cascade_view.h"
#include "ui/text.h"
#include "core/app_config.h"
#include <string.h>

static void extract_parent_path(const char *path, char *out_parent, size_t max_len)
{
    char tmp[BROWSER_MAX_PATH];
    SDL_strlcpy(tmp, path, sizeof(tmp));
    size_t len = strlen(tmp);
    while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\'))
    {
        if (len == 3 && tmp[1] == ':')
            break;
        tmp[len - 1] = '\0';
        len--;
    }

    const char *s1 = strrchr(tmp, '/');
    const char *s2 = strrchr(tmp, '\\');
    const char *slash = (s1 > s2) ? s1 : s2;
    if (!slash)
    {
        SDL_strlcpy(out_parent, ".", max_len);
        return;
    }

    size_t plen = (size_t)(slash - tmp);
    if (plen == 2 && tmp[1] == ':')
        plen = 3;
    else if (plen == 0)
        plen = 1;
    if (plen >= max_len)
        plen = max_len - 1;
    memcpy(out_parent, tmp, plen);
    out_parent[plen] = '\0';
}

static void sync_reference_path(AppController *app)
{
    const GalleryManager *gm = &app->gallery;
    if (gm->count <= 0)
        return;

    if (gm->is_archive)
    {
        SDL_strlcpy(app->current_source_path, gm->archive_path, sizeof(app->current_source_path));
    }
    else if (gm->paths && gm->paths[0])
    {
        extract_parent_path(gm->paths[0], app->current_source_path, sizeof(app->current_source_path));
    }
}

static void app_show_welcome_screen(AppController *app)
{
    app->current_source_path[0] = '\0';
    app->esc_press_count = 0;

    prefetch_manager_reset(&app->prefetch);
    cascade_view_reset(&app->cascade);
    library_grid_close(&app->library);

    bool saved_manga = app->gallery.manga_mode;
    bool saved_double = app->gallery.double_page;
    gallery_destroy(&app->gallery);
    gallery_init(&app->gallery);
    app->gallery.manga_mode = saved_manga;
    app->gallery.double_page = saved_double;

    char fallback_img[BROWSER_MAX_PATH];
    if (app_config_find_fallback_asset(fallback_img, sizeof(fallback_img)))
    {
        if (gallery_load_from_file(&app->gallery, &app->plugins, &app->archives, fallback_img))
        {
            page_renderer_reload(
                &app->page_view, app->window, app->renderer,
                &app->prefetch, &app->gallery, &app->viewport);
            SDL_SetWindowTitle(app->window, DEFUALT_APP_LEGEND);
            return;
        }
    }

    library_grid_open_dir(&app->library, NULL, NULL);
}

bool app_init(AppController *app)
{
    if (!app)
        return false;
    memset(app, 0, sizeof(AppController));

    cascade_view_init(&app->cascade);
    plugin_manager_init(&app->plugins);
    archive_manager_init(&app->archives);
    gallery_init(&app->gallery);

    prefetch_manager_init(&app->prefetch, &app->plugins, &app->gallery);
    viewport_init(&app->viewport);
    page_renderer_init(&app->page_view);
    library_grid_init(&app->library, &app->plugins, &app->archives);

    // Restaurar preferencias guardadas desde config.json
    AppConfig cfg;
    app_config_load(&cfg);
    app->gallery.manga_mode = cfg.manga_mode;
    app->gallery.double_page = cfg.double_page;
    app->cascade.active = cfg.cascade_mode;
    app->page_view.cascade_mode = cfg.cascade_mode;
    app->night_mode = cfg.night_mode;
    app->page_view.night_mode = cfg.night_mode;

    app->window = SDL_CreateWindow(
        DEFUALT_APP_LEGEND,
        1024, 768,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!app->window)
    {
        app_destroy(app);
        return false;
    }

    #ifdef __linux__
        linux_integration_init(app->window, &app->plugins);
    #endif

    app->renderer = SDL_CreateRenderer(app->window, NULL);
    if (!app->renderer)
    {
        app_destroy(app);
        return false;
    }

    app->running = true;
    return true;
}

void app_destroy(AppController *app)
{
    if (!app)
        return;

    // Guardar configuración y última sesión únicamente al cerrar el programa
    AppConfig cfg;
    app_config_set_defaults(&cfg);
    cfg.manga_mode = app->gallery.manga_mode;
    cfg.double_page = app->gallery.double_page;
    cfg.cascade_mode = app->cascade.active;
    cfg.night_mode = app->night_mode;

    if (!app->library.is_open &&
        app->gallery.count > 0 &&
        app->gallery.current_index >= 0 &&
        app->current_source_path[0] != '\0')
    {
        cfg.was_in_library = false;
        SDL_strlcpy(cfg.last_path, app->current_source_path, sizeof(cfg.last_path));
        cfg.last_page = app->gallery.current_index;
    }
    else
    {
        cfg.was_in_library = true;
        const char *dir = (app->library.current_dir[0] != '\0')
                              ? app->library.current_dir
                              : app->current_source_path;
        SDL_strlcpy(cfg.last_path, dir, sizeof(cfg.last_path));
        cfg.last_page = 0;
    }
    app_config_save(&cfg);

    page_renderer_destroy(&app->page_view);
    if (app->renderer)
        SDL_DestroyRenderer(app->renderer);
    if (app->window)
        SDL_DestroyWindow(app->window);

    library_grid_destroy(&app->library);
    prefetch_manager_destroy(&app->prefetch);
    cascade_view_destroy(&app->cascade);
    gallery_destroy(&app->gallery);
    archive_manager_destroy(&app->archives);
    plugin_manager_destroy(&app->plugins);
}

static bool dir_has_subdirectories(const char *dir_path)
{
    int count = 0;
    char **items = SDL_GlobDirectory(dir_path, "*", 0, &count);
    if (!items)
        return false;

    bool has_subdir = false;
    bool is_root = (strlen(dir_path) == 3 && dir_path[1] == ':');

    for (int i = 0; i < count; i++)
    {
        if (items[i][0] == '.')
            continue;
        char full[BROWSER_MAX_PATH];
        if (is_root)
            SDL_snprintf(full, sizeof(full), "%s%s", dir_path, items[i]);
        else
            SDL_snprintf(full, sizeof(full), "%s/%s", dir_path, items[i]);
        SDL_PathInfo info;
        if (SDL_GetPathInfo(full, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
        {
            has_subdir = true;
            break;
        }
    }
    SDL_free(items);
    return has_subdir;
}

bool app_open_path(AppController *app, const char *target_path)
{
    if (!app || !target_path || target_path[0] == '\0')
        return false;

    app->esc_press_count = 0;

    SDL_PathInfo info;
    bool is_dir = (SDL_GetPathInfo(target_path, &info) && info.type == SDL_PATHTYPE_DIRECTORY);

    // 1. Si es una carpeta que contiene subcarpetas (ej. carpeta de serie con cover.jpg + capítulos),
    // abrir la cuadrícula visual para navegar sus directorios
    if (is_dir && dir_has_subdirectories(target_path))
    {
        SDL_strlcpy(app->current_source_path, target_path, sizeof(app->current_source_path));
        library_grid_open_dir(&app->library, target_path, NULL);
        return true;
    }

    // 2. Si es un tomo (.cbz/.pdf), una imagen suelta, o una carpeta solo con imágenes (capítulo)
    prefetch_manager_reset(&app->prefetch);
    cascade_view_reset(&app->cascade);
    if (gallery_load_from_file(&app->gallery, &app->plugins, &app->archives, target_path))
    {
        library_grid_close(&app->library);
        sync_reference_path(app);
        page_renderer_reload(
            &app->page_view, app->window, app->renderer,
            &app->prefetch, &app->gallery, &app->viewport);
        return true;
    }

    // 3. Si es una carpeta vacía o solo con tomos sin subcarpetas
    if (is_dir)
    {
        SDL_strlcpy(app->current_source_path, target_path, sizeof(app->current_source_path));
        library_grid_open_dir(&app->library, target_path, NULL);
        return true;
    }

    return false;
}

static void toggle_library_view(AppController *app)
{
    app->esc_press_count = 0;

    if (app->library.is_open)
    {
        library_grid_close(&app->library);
        return;
    }

    if (app->current_source_path[0] != '\0')
    {
        if (!app->gallery.is_archive &&
            app->gallery.count > 0 &&
            app->gallery.current_index >= 0 &&
            app->gallery.paths &&
            app->gallery.paths[app->gallery.current_index])
        {
            // Viendo imágenes sueltas: abrir la misma carpeta resaltando la imagen actual
            const char *cur_img = app->gallery.paths[app->gallery.current_index];
            library_grid_open_dir(&app->library, app->current_source_path, path_get_filename(cur_img));
        }
        else
        {
            // Leyendo un tomo (.cbz/.pdf): abrir su carpeta contenedora resaltando ese tomo
            char parent[BROWSER_MAX_PATH];
            extract_parent_path(app->current_source_path, parent, sizeof(parent));
            library_grid_open_dir(&app->library, parent, path_get_filename(app->current_source_path));
        }
    }
    else
    {
        library_grid_open_dir(&app->library, NULL, NULL);
    }
}


static void handle_viewer_keydown(AppController *app, SDL_Keycode key)
{
    bool page_changed = false;
    int step = (app->page_view.pages_shown == 2) ? 2 : 1;

    if (key != SDLK_ESCAPE)
    {
        app->esc_press_count = 0;
    }

    switch (key)
    {
    case SDLK_TAB:
        toggle_library_view(app);
        break;

    case SDLK_ESCAPE:
        if (app->viewport.is_fullscreen)
        {
            viewport_toggle_fullscreen(&app->viewport, app->window);
            app->esc_press_count = 0;
        }
        else if (app->esc_press_count == 0 && app->current_source_path[0] != '\0')
        {
            // Si estamos leyendo un tomo o viendo una imagen, ESC vuelve a su carpeta en la biblioteca
            toggle_library_view(app);
        }
        else
        {
            app->esc_press_count++;
            if (app->esc_press_count >= 4)
            {
                SDL_Log("[INFO] 4x ESC: Reseteando rutas y mostrando pantalla de bienvenida.");
                app_show_welcome_screen(app);
            }
            else
            {
                char warn_title[128];
                SDL_snprintf(
                    warn_title, sizeof(warn_title),
                    TITLE_APP" [Pulsa ESC %d veces mas para resetear rutas]",
                    4 - app->esc_press_count);
                SDL_SetWindowTitle(app->window, warn_title);
            }
        }
        break;

    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        viewport_toggle_fullscreen(&app->viewport, app->window);
        if (app->cascade.active)
        {
            if (app->viewport.is_fullscreen && app->viewport.mode == FIT_WIDTH)
            {
                app->cascade.zoom = 1.0f;
            }
            else
            {
                app->cascade.zoom = 0.85f;
            }
        }
        break;

    case SDLK_D:
        app->gallery.double_page = !app->gallery.double_page;
        page_changed = true;
        break;

    case SDLK_M:
        app->gallery.manga_mode = !app->gallery.manga_mode;
        page_renderer_update_title(&app->page_view, app->window, &app->gallery);
        break;

    case SDLK_S:
        if (app->gallery.double_page)
        {
            page_changed = gallery_shift_page(&app->gallery, 1);
        }
        break;

    case SDLK_SPACE:
        page_changed = gallery_step_forward(&app->gallery, step);
        break;

    case SDLK_RIGHT:
        page_changed = app->gallery.manga_mode
                           ? gallery_step_backward(&app->gallery, step)
                           : gallery_step_forward(&app->gallery, step);
        break;

    case SDLK_LEFT:
        page_changed = app->gallery.manga_mode
                           ? gallery_step_forward(&app->gallery, step)
                           : gallery_step_backward(&app->gallery, step);
        break;

    case SDLK_HOME:
        page_changed = gallery_first(&app->gallery);
        break;

    case SDLK_END:
        page_changed = gallery_last(&app->gallery);
        break;

    case SDLK_I:
        app->night_mode = !app->night_mode;
        app->page_view.night_mode = app->night_mode;
        page_changed = true;
        break;

    case SDLK_C:
        app->cascade.active = !app->cascade.active;
        app->page_view.cascade_mode = app->cascade.active;
        cascade_view_reset(&app->cascade);
        if (!app->cascade.active)
        {
            page_changed = true;
        }
        else
        {
            page_renderer_update_title(&app->page_view, app->window, &app->gallery);
        }
        break;
    }
    if (page_changed)
    {
        page_renderer_reload(
            &app->page_view, app->window, app->renderer,
            &app->prefetch, &app->gallery, &app->viewport);
    }
}
void app_handle_event(AppController *app, const SDL_Event *event)
{
    if (!app || !event)
        return;
    if (event->type == SDL_EVENT_QUIT)
    {
        app->running = false;
        return;
    }
    if (event->type == SDL_EVENT_DROP_FILE && event->drop.data)
    {
        app_open_path(app, event->drop.data);
        return;
    }
    if (app->library.is_open)
    {
        char selected_path[BROWSER_MAX_PATH] = {0};
        if (library_grid_handle_event(&app->library, event, app->window, selected_path, sizeof(selected_path)))
        {
            app_open_path(app, selected_path);
        }
        else if (event->type == SDL_EVENT_KEY_DOWN && event->key.key == SDLK_ESCAPE && !app->library.is_open)
        {
            // Al cerrar la biblioteca con ESC, esta pulsación ya cuenta como 1/4 (quedan 3 más)
            app->esc_press_count = 3;
            char warn_title[128];
            SDL_snprintf(
                warn_title, sizeof(warn_title),
                TITLE_APP" [Pulsa ESC %d veces mas para resetear rutas]",
                4 - app->esc_press_count);
            SDL_SetWindowTitle(app->window, warn_title);
        }
        return;
    }

    if (app->cascade.active)
    {
        if (cascade_view_handle_event(&app->cascade, event, app->window, &app->gallery, &app->prefetch))
        {
            page_renderer_update_title(&app->page_view, app->window, &app->gallery);
        }
    }
    else
    {
        viewport_handle_event(
            &app->viewport, event, app->window,
            app->page_view.combined_w, app->page_view.combined_h);
    }
    if (event->type == SDL_EVENT_KEY_DOWN)
    {
        handle_viewer_keydown(app, event->key.key);
    }
}
void app_render(AppController *app)
{
    if (!app)
        return;
    int win_w = 0, win_h = 0;
    SDL_GetWindowSizeInPixels(app->window, &win_w, &win_h);
    SDL_SetRenderDrawColor(app->renderer, 30, 30, 35, 255);
    SDL_RenderClear(app->renderer);
    if (app->cascade.active)
    {
        bool changed = false;
        cascade_view_render(&app->cascade, app->renderer, &app->gallery, &app->prefetch, app->night_mode, win_w, win_h, &changed);
        if (changed)
        {
            page_renderer_update_title(&app->page_view, app->window, &app->gallery);
        }
    }
    else
    {
        page_renderer_draw(&app->page_view, app->renderer, &app->viewport, &app->gallery, win_w, win_h);
    }
    library_grid_render(&app->library, app->renderer, win_w, win_h);
    SDL_RenderPresent(app->renderer);
}
void app_restore_last_session(AppController *app)
{
    AppConfig cfg;
    app_config_load(&cfg);
    if (cfg.last_path[0] != '\0')
    {
        SDL_PathInfo info;
        if (SDL_GetPathInfo(cfg.last_path, &info))
        {
            if (cfg.was_in_library && info.type == SDL_PATHTYPE_DIRECTORY)
            {
                SDL_strlcpy(app->current_source_path, cfg.last_path, sizeof(app->current_source_path));
                library_grid_open_dir(&app->library, cfg.last_path, NULL);
                return;
            }
            else if (app_open_path(app, cfg.last_path))
            {
                if (app->gallery.count > 0 && cfg.last_page > 0 && cfg.last_page < app->gallery.count)
                {
                    app->gallery.current_index = cfg.last_page;
                    prefetch_manager_notify_page(&app->prefetch, app->gallery.current_index);
                    page_renderer_reload(
                        &app->page_view, app->window, app->renderer,
                        &app->prefetch, &app->gallery, &app->viewport);
                }
                return;
            }
        }
    }
    app_show_welcome_screen(app);
}