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

void app_show_welcome_screen(AppController *app)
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

    int win_w = 800;
    int win_h = 800;

    SDL_DisplayID primary_display = SDL_GetPrimaryDisplay();
    if (primary_display != 0)
    {
        SDL_Rect usable = {0};
        if (SDL_GetDisplayUsableBounds(primary_display, &usable) && usable.h > 0)
        {
            win_h = usable.h - (usable.h / 5);
            if (win_h < 400)
                win_h = 400; // Mínimo de seguridad en pantallas muy pequeñas
            win_w = win_h;
        }
    }

    app->window = SDL_CreateWindow(
        DEFUALT_APP_LEGEND,
        win_w, win_h,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!app->window)
    {
        app_destroy(app);
        return false;
    }

    // Centrar la ventana en el área utilizable del monitor
    SDL_SetWindowPosition(app->window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    if (!app->window)
    {
        app_destroy(app);
        return false;
    }

#ifdef LINUX_OS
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

    SDL_ShowCursor(); // Salida inesperada o alt+F4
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
    if (!SDL_GetPathInfo(target_path, &info))
    {
        SDL_SetWindowTitle(app->window, "Manga Reader - No se encontro el archivo");
        return false;
    }

    bool is_dir = (info.type == SDL_PATHTYPE_DIRECTORY);

    // 1. Si es una carpeta que contiene subcarpetas, abrir la estantería visual
    if (is_dir && dir_has_subdirectories(target_path))
    {
        SDL_strlcpy(app->current_source_path, target_path, sizeof(app->current_source_path));
        library_grid_open_dir(&app->library, target_path, NULL);
        return true;
    }

    // 2. Si es un archivo contenedor (.rar, .cbz, .pdf, etc.), verificar integridad antes de cerrar lo actual
    if (!is_dir && archive_manager_supports_file(&app->archives, target_path))
    {
        ArchiveStatus st = archive_manager_probe_file(&app->archives, target_path);
        if (st != ARCHIVE_STATUS_OK)
        {
            const char *reason = (st == ARCHIVE_STATUS_ENCRYPTED) ? "Archivo cifrado (con contraseña)"
                               : (st == ARCHIVE_STATUS_CORRUPT)   ? "Archivo corrupto o dañado"
                               : (st == ARCHIVE_STATUS_EMPTY)     ? "Archivo vacío (sin imágenes)"
                                                                  : "Formato o plugin no disponible";

            char err_title[512];
            SDL_snprintf(err_title, sizeof(err_title), "Manga Reader - %s: %s",
                         reason, path_get_filename(target_path));
            SDL_SetWindowTitle(app->window, err_title);

            // Si no había nada abierto aún, abrir la carpeta en la biblioteca señalando el archivo
            if (app->gallery.count <= 0)
            {
                char parent[BROWSER_MAX_PATH];
                extract_parent_path(target_path, parent, sizeof(parent));
                library_grid_open_dir(&app->library, parent, path_get_filename(target_path));
            }
            return false;
        }
    }

    // 3. Cargar tomo, imagen suelta o carpeta de imágenes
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

    // 4. Si es una carpeta vacía o solo con tomos sin subcarpetas
    if (is_dir)
    {
        SDL_strlcpy(app->current_source_path, target_path, sizeof(app->current_source_path));
        library_grid_open_dir(&app->library, target_path, NULL);
        return true;
    }

    char err_title[512];
    SDL_snprintf(err_title, sizeof(err_title), "Manga Reader - Archivo no compatible o dañado: %s",
                 path_get_filename(target_path));
    SDL_SetWindowTitle(app->window, err_title);
    return false;
}


void app_toggle_library_view(AppController *app)
{
    app->esc_press_count = 0;

    if (app->library.is_open)
    {
        library_grid_close(&app->library);
        // Reanudar animación si volvemos a la página que estábamos leyendo
        if (!app->cascade.active && app->gallery.count > 0)
        {
            page_renderer_reload(
                &app->page_view, app->window, app->renderer,
                &app->prefetch, &app->gallery, &app->viewport);
        }
        return;
    }

    // Al entrar en la navegación de biblioteca, detener cualquier animación activa
    page_renderer_stop_anim(&app->page_view);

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
        static uint64_t last_anim_ticks = 0;
        uint64_t now_ticks = SDL_GetTicks();
        uint32_t delta_ms = (last_anim_ticks == 0) ? 0 : (uint32_t)(now_ticks - last_anim_ticks);
        last_anim_ticks = now_ticks;

        if (!app->library.is_open && !app->cascade.active)
        {
            page_renderer_update_anim(&app->page_view, delta_ms);
        }

        page_renderer_draw(&app->page_view, app->renderer, &app->viewport, &app->gallery, win_w, win_h);
    }
    library_grid_render(&app->library, app->renderer, win_w, win_h);

    bool should_hide_cursor = (!app->library.is_open && app->viewport.is_fullscreen);
    static Uint64 last_activity_ms = 0;
    static bool was_hiding_enabled = false;
    Uint64 now_ms = SDL_GetTicks();

    if (should_hide_cursor)
    {
        if (!was_hiding_enabled || app->cursor_moved)
        {
            last_activity_ms = now_ms;
            app->cursor_moved = false;
            was_hiding_enabled = true;

            if (app->cursor_hidden)
            {
                SDL_ShowCursor();
                app->cursor_hidden = false;
            }
        }
        else if (!app->cursor_hidden && (now_ms - last_activity_ms) >= 2000)
        {
            SDL_HideCursor();
            app->cursor_hidden = true;
        }
    }
    else
    {
        was_hiding_enabled = false;
        app->cursor_moved = false;
        if (app->cursor_hidden)
        {
            SDL_ShowCursor();
            app->cursor_hidden = false;
        }
    }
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