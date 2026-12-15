#include "viewport.h"
#include "ui/ui_theme.h"




static float clamp_float(float val, float min_val, float max_val) {
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

static float get_base_scale(FitMode mode, int win_w, int win_h, int img_w, int img_h) {
    if (img_w <= 0 || img_h <= 0 || win_w <= 0 || win_h <= 0) return 1.0f;

    float scale_x = (float)win_w / (float)img_w;
    float scale_y = (float)win_h / (float)img_h;

    if (mode == FIT_WIDTH) {
        return scale_x;
    }
    if (mode == FIT_HEIGHT) {
        return scale_y;
    }
    return (scale_x < scale_y) ? scale_x : scale_y;
}

// Trunca directamente vp->pan_x y vp->pan_y en los bordes reales para no acumular exceso
static void viewport_clamp_pan(Viewport *vp, int win_w, int win_h, int img_w, int img_h) {
    if (!vp || img_w <= 0 || img_h <= 0 || win_w <= 0 || win_h <= 0) return;

    float base_scale = get_base_scale(vp->mode, win_w, win_h, img_w, img_h);
    float total_scale = base_scale * vp->zoom;

    float dst_w = (float)img_w * total_scale;
    float dst_h = (float)img_h * total_scale;

    if (dst_w <= (float)win_w) {
        vp->pan_x = 0.0f;
    } else {
        float max_pan_x = (dst_w - (float)win_w) * 0.5f;
        vp->pan_x = clamp_float(vp->pan_x, -max_pan_x, max_pan_x);
    }

    if (dst_h <= (float)win_h) {
        vp->pan_y = 0.0f;
    } else {
        float max_pan_y = (dst_h - (float)win_h) * 0.5f;
        vp->pan_y = clamp_float(vp->pan_y, -max_pan_y, max_pan_y);
    }
}

void viewport_init(Viewport *vp) {
    if (!vp) return;
    vp->mode = FIT_CONTAIN;
    vp->zoom = 1.0f;
    vp->pan_x = 0.0f;
    vp->pan_y = 0.0f;
    vp->is_dragging = false;
    vp->is_fullscreen = false;
}

void viewport_reset(Viewport *vp) {
    if (!vp) return;
    vp->zoom = 1.0f;
    vp->pan_x = 0.0f;
    // En modo FIT_WIDTH, iniciar con un valor alto positivo que viewport_clamp_pan
    // ajustará exactamente al borde superior de la página

    vp->pan_y = (vp->mode == FIT_WIDTH) ? UI_VIEWPORT_TOP_ANCHOR_PAN : 0.0f;
    vp->is_dragging = false;
}

void viewport_toggle_fullscreen(Viewport *vp, SDL_Window *window) {
    if (!vp || !window) return;

    if (!vp->is_fullscreen) {
        // Paso 1: Entrar a fullscreen ajustando por alto (FIT_HEIGHT)
        if (!SDL_SetWindowFullscreen(window, true)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error cambiando fullscreen: %s", SDL_GetError());
            return;
        }
        vp->is_fullscreen = true;
        vp->mode = FIT_HEIGHT;
        viewport_reset(vp);
    } else if (vp->mode == FIT_HEIGHT) {
        // Paso 2: Seguir en fullscreen, pero cambiar a ajuste por ancho (FIT_WIDTH)
        vp->mode = FIT_WIDTH;
        viewport_reset(vp);
    } else {
        // Paso 3: Salir de fullscreen y volver a ajuste normal (FIT_CONTAIN)
        if (!SDL_SetWindowFullscreen(window, false)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error saliendo de fullscreen: %s", SDL_GetError());
            return;
        }
        vp->is_fullscreen = false;
        vp->mode = FIT_CONTAIN;
        viewport_reset(vp);
    }
}

void viewport_exit_fullscreen(Viewport *vp, SDL_Window *window) {
    if (!vp || !window || !vp->is_fullscreen) return;

    if (!SDL_SetWindowFullscreen(window, false)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error saliendo de fullscreen: %s", SDL_GetError());
        return;
    }
    vp->is_fullscreen = false;
    vp->mode = FIT_CONTAIN;
    viewport_reset(vp);
}


void viewport_handle_event(Viewport *vp, const SDL_Event *event, SDL_Window *window, int img_w, int img_h) {
    if (!vp || !event || !window || img_w <= 0 || img_h <= 0) return;

    int win_w = 0, win_h = 0;
    SDL_GetWindowSizeInPixels(window, &win_w, &win_h);

    switch (event->type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            const bool *keys = SDL_GetKeyboardState(NULL);
            bool ctrl_held = keys && (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);

            if (ctrl_held || vp->mode != FIT_WIDTH) {
                float old_zoom = vp->zoom;
                float factor = (event->wheel.y > 0) ? UI_VIEWPORT_ZOOM_STEP : (1.0f / UI_VIEWPORT_ZOOM_STEP);
                float new_zoom = clamp_float(old_zoom * factor, UI_VIEWPORT_MIN_ZOOM, UI_VIEWPORT_MAX_ZOOM);

                if (new_zoom != old_zoom) {
                    float mouse_x = event->wheel.mouse_x;
                    float mouse_y = event->wheel.mouse_y;
                    float ratio = new_zoom / old_zoom;
                    vp->pan_x = (mouse_x - (float)win_w * 0.5f) * (1.0f - ratio) + vp->pan_x * ratio;
                    vp->pan_y = (mouse_y - (float)win_h * 0.5f) * (1.0f - ratio) + vp->pan_y * ratio;
                    vp->zoom = new_zoom;
                    viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
                }
            } else {
                vp->pan_y += event->wheel.y * UI_VIEWPORT_WHEEL_PAN_STEP;                
                viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
            }
            break;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event->button.button == SDL_BUTTON_LEFT) {
                vp->is_dragging = true;
            } else if (event->button.button == SDL_BUTTON_MIDDLE) {
                viewport_reset(vp);
                viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
            }
            break;

        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event->button.button == SDL_BUTTON_LEFT) {
                vp->is_dragging = false;
            }
            break;

        case SDL_EVENT_MOUSE_MOTION:
            if (vp->is_dragging) {
                vp->pan_x += event->motion.xrel;
                vp->pan_y += event->motion.yrel;
                viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
            }
            break;

        case SDL_EVENT_KEY_DOWN:
            if (event->key.key == SDLK_UP) {                
                vp->pan_y += UI_VIEWPORT_KEY_PAN_STEP;
                viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
            } else if (event->key.key == SDLK_DOWN) {
                vp->pan_y -= UI_VIEWPORT_KEY_PAN_STEP;
                viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
            } else if (event->key.key == SDLK_W) {
                vp->mode = (vp->mode == FIT_WIDTH) ? FIT_CONTAIN : FIT_WIDTH;
                viewport_reset(vp);
                viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
            }
            break;

        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            viewport_clamp_pan(vp, win_w, win_h, img_w, img_h);
            break;
    }
}

SDL_FRect viewport_compute_dest_rect(const Viewport *vp, int win_w, int win_h, int img_w, int img_h) {
    // Asegurar truncamiento incluso si la ventana cambió de tamaño antes del evento
    viewport_clamp_pan((Viewport *)vp, win_w, win_h, img_w, img_h);

    float base_scale = get_base_scale(vp->mode, win_w, win_h, img_w, img_h);
    float total_scale = base_scale * vp->zoom;

    float dst_w = (float)img_w * total_scale;
    float dst_h = (float)img_h * total_scale;

    SDL_FRect dst = {
        .w = dst_w,
        .h = dst_h,
        .x = ((float)win_w - dst_w) * 0.5f + vp->pan_x,
        .y = ((float)win_h - dst_h) * 0.5f + vp->pan_y
    };

    return dst;
}
