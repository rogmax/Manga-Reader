#include "app/input_handler.h"
#include "ui/cascade_view.h"
#include "ui/text.h"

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
        app_toggle_library_view(app);
        break;

    case SDLK_ESCAPE:
        if (app->viewport.is_fullscreen)
        {
            viewport_exit_fullscreen(&app->viewport, app->window);
            if (app->cascade.active)
            {
                app->cascade.zoom = 0.85f;
            }
            app->esc_press_count = 0;
        }
        else if (app->esc_press_count == 0 && app->current_source_path[0] != '\0')
        {
            app_toggle_library_view(app);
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
                    TITLE_APP " [Pulsa ESC %d veces mas para resetear rutas]",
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
            app->cascade.zoom = (app->viewport.is_fullscreen && app->viewport.mode == FIT_WIDTH)
                                    ? 1.0f
                                    : 0.85f;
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
            page_renderer_stop_anim(&app->page_view);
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

void input_handle_event(AppController *app, const SDL_Event *event)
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

    // 1. Eventos mientras la cuadrícula de biblioteca está abierta
    if (app->library.is_open)
    {
        char selected_path[BROWSER_MAX_PATH] = {0};
        if (library_grid_handle_event(&app->library, event, app->window, selected_path, sizeof(selected_path)))
        {
            app_open_path(app, selected_path);
        }
        else if (event->type == SDL_EVENT_KEY_DOWN && event->key.key == SDLK_ESCAPE && !app->library.is_open)
        {
            app->esc_press_count = 3;
            char warn_title[128];
            SDL_snprintf(
                warn_title, sizeof(warn_title),
                TITLE_APP " [Pulsa ESC %d veces mas para resetear rutas]",
                4 - app->esc_press_count);
            SDL_SetWindowTitle(app->window, warn_title);
        }
        return;
    }

    // 2. Eventos de ratón / scroll en modo lectura (Cascada o Viewport)
    bool is_esc_key = (event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP) &&
                      event->key.key == SDLK_ESCAPE;
    if (!is_esc_key)
    {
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
    }


    // 3. Atajos de teclado en modo lectura
    if (event->type == SDL_EVENT_KEY_DOWN)
    {
        if (event->key.repeat && (event->key.key == SDLK_ESCAPE || event->key.key == SDLK_RETURN || event->key.key == SDLK_KP_ENTER))
        {
            return;
        }
        handle_viewer_keydown(app, event->key.key);
    }


    // 4. Detectamos moviento de raton para
    if (event->type == SDL_EVENT_MOUSE_MOTION)
    {
        app->cursor_moved = true;
    }
}
