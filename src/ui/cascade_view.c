#include "ui/cascade_view.h"
#include <string.h>

void cascade_view_init(CascadeView *cv) {
    if (!cv) return;
    memset(cv, 0, sizeof(CascadeView));
    cv->zoom = 0.85f; // 85% del ancho de ventana por defecto (muy cómodo para lectura)
    for (int i = 0; i < UI_CASCADE_CACHE_SLOTS; i++) {
        cv->slots[i].page_index = -1;
    }
}

void cascade_view_reset(CascadeView *cv) {
    if (!cv) return;
    cv->scroll_y = 0.0f;
    cv->is_dragging = false;
    for (int i = 0; i < UI_CASCADE_CACHE_SLOTS; i++) {
        if (cv->slots[i].tex) {
            SDL_DestroyTexture(cv->slots[i].tex);
            cv->slots[i].tex = NULL;
        }
        cv->slots[i].page_index = -1;
    }
}

void cascade_view_destroy(CascadeView *cv) {
    if (!cv) return;
    cascade_view_reset(cv);
}

static SDL_Texture* get_cascade_page_tex(
    CascadeView *cv,
    SDL_Renderer *renderer,
    PrefetchManager *pf,
    int page_idx,
    bool night_mode,
    int *out_w,
    int *out_h
) {
    // 1. Buscar en caché local de la cascada
    for (int i = 0; i < UI_CASCADE_CACHE_SLOTS; i++) {
        if (cv->slots[i].page_index == page_idx &&
            cv->slots[i].night_mode == night_mode &&
            cv->slots[i].tex != NULL) {
            cv->slots[i].last_used = ++cv->clock;
            if (out_w) *out_w = cv->slots[i].w;
            if (out_h) *out_h = cv->slots[i].h;
            return cv->slots[i].tex;
        }
    }

    // 2. Obtener desde PrefetchManager
    int w = 0, h = 0;
    SDL_Texture *tex = prefetch_manager_get_texture(pf, renderer, page_idx, night_mode, &w, &h);
    if (!tex || w <= 0 || h <= 0) return NULL;

    // 3. Guardar en ranura libre o reciclar la más antigua (LRU)
    int slot = -1;
    for (int i = 0; i < UI_CASCADE_CACHE_SLOTS; i++) {
        if (cv->slots[i].page_index == -1) {
            slot = i;
            break;
        }
    }
    if (slot == -1) {
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < UI_CASCADE_CACHE_SLOTS; i++) {
            if (cv->slots[i].last_used < oldest) {
                oldest = cv->slots[i].last_used;
                slot = i;
            }
        }
        if (cv->slots[slot].tex) {
            SDL_DestroyTexture(cv->slots[slot].tex);
        }
    }

    cv->slots[slot].page_index = page_idx;
    cv->slots[slot].night_mode = night_mode;
    cv->slots[slot].tex = tex;
    cv->slots[slot].w = w;
    cv->slots[slot].h = h;
    cv->slots[slot].last_used = ++cv->clock;

    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return tex;
}

bool cascade_view_handle_event(
    CascadeView *cv,
    const SDL_Event *event,
    SDL_Window *window,
    GalleryManager *gm,
    PrefetchManager *pf
) {
    if (!cv || !cv->active || !event || !gm || gm->count <= 0) return false;
    (void)window;

    switch (event->type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            const bool *keys = SDL_GetKeyboardState(NULL);
            bool ctrl = keys && (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]);
            if (ctrl) {
                cv->zoom += (event->wheel.y > 0) ? 0.1f : -0.1f;
                if (cv->zoom < 0.3f) cv->zoom = 0.3f;
                if (cv->zoom > 2.0f) cv->zoom = 2.0f;
            } else {
                cv->scroll_y -= event->wheel.y * UI_CASCADE_SCROLL_STEP;
            }
            return false;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event->button.button == SDL_BUTTON_LEFT) cv->is_dragging = true;
            else if (event->button.button == SDL_BUTTON_MIDDLE) cv->zoom = 0.85f;
            return false;

        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event->button.button == SDL_BUTTON_LEFT) cv->is_dragging = false;
            return false;

        case SDL_EVENT_MOUSE_MOTION:
            if (cv->is_dragging) {
                cv->scroll_y -= event->motion.yrel;
            }
            return false;

        case SDL_EVENT_KEY_DOWN:
            switch (event->key.key) {
                case SDLK_DOWN:
                case SDLK_SPACE:
                    cv->scroll_y += UI_CASCADE_KEY_STEP;
                    return false;
                case SDLK_UP:
                    cv->scroll_y -= UI_CASCADE_KEY_STEP;
                    return false;
                case SDLK_RIGHT:
                    if (gallery_step_forward(gm, 1)) {
                        cv->scroll_y = 0.0f;
                        prefetch_manager_notify_page(pf, gm->current_index);
                        return true;
                    }
                    return false;
                case SDLK_LEFT:
                    if (gallery_step_backward(gm, 1)) {
                        cv->scroll_y = 0.0f;
                        prefetch_manager_notify_page(pf, gm->current_index);
                        return true;
                    }
                    return false;
                case SDLK_HOME:
                    if (gallery_first(gm)) {
                        cv->scroll_y = 0.0f;
                        prefetch_manager_notify_page(pf, gm->current_index);
                        return true;
                    }
                    return false;
                case SDLK_END:
                    if (gallery_last(gm)) {
                        cv->scroll_y = 0.0f;
                        prefetch_manager_notify_page(pf, gm->current_index);
                        return true;
                    }
                    return false;
            }
            break;
    }
    return false;
}

void cascade_view_render(
    CascadeView *cv,
    SDL_Renderer *renderer,
    GalleryManager *gm,
    PrefetchManager *pf,
    bool night_mode,
    int win_w,
    int win_h,
    bool *out_page_changed
) {
    if (out_page_changed) *out_page_changed = false;
    if (!cv || !cv->active || !renderer || !gm || gm->count <= 0) return;

    float target_w = (float)win_w * cv->zoom;
    if (target_w < 200.0f) target_w = 200.0f;

    // 1. Normalizar scroll_y para que siempre corresponda a la página que cruza el borde superior
    while (cv->scroll_y < 0.0f) {
        if (gm->current_index <= 0) {
            cv->scroll_y = 0.0f;
            break;
        }
        int prev_idx = gm->current_index - 1;
        int pw = 0, ph = 0;
        if (!get_cascade_page_tex(cv, renderer, pf, prev_idx, night_mode, &pw, &ph)) {
            cv->scroll_y = 0.0f;
            break;
        }
        float scaled_h = (float)ph * (target_w / (float)pw) + UI_CASCADE_PAGE_GAP;
        gm->current_index = prev_idx;
        cv->scroll_y += scaled_h;
        prefetch_manager_notify_page(pf, gm->current_index);
        if (out_page_changed) *out_page_changed = true;
    }

    // 2. Dibujar desde gm->current_index hacia abajo hasta llenar la altura de la ventana
    float cursor_y = -cv->scroll_y;
    int idx = gm->current_index;

    while (cursor_y < (float)win_h && idx < gm->count) {
        int pw = 0, ph = 0;
        SDL_Texture *tex = get_cascade_page_tex(cv, renderer, pf, idx, night_mode, &pw, &ph);
        if (!tex || pw <= 0 || ph <= 0) break;

        float scale = target_w / (float)pw;
        float dst_w = target_w;
        float dst_h = (float)ph * scale;

        // Si la página actual ya salió completamente por arriba, avanzar current_index
        if (idx == gm->current_index && (cursor_y + dst_h + UI_CASCADE_PAGE_GAP) <= 0.0f) {
            if (gm->current_index + 1 < gm->count) {
                gm->current_index++;
                cv->scroll_y -= (dst_h + UI_CASCADE_PAGE_GAP);
                cursor_y += (dst_h + UI_CASCADE_PAGE_GAP);
                idx++;
                prefetch_manager_notify_page(pf, gm->current_index);
                if (out_page_changed) *out_page_changed = true;
                continue;
            } else {
                // Limitar el final de la última página para no pasarse al vacío
                float max_last_scroll = dst_h - (float)win_h;
                if (max_last_scroll < 0.0f) max_last_scroll = 0.0f;
                if (cv->scroll_y > max_last_scroll) {
                    cv->scroll_y = max_last_scroll;
                    cursor_y = -cv->scroll_y;
                }
            }
        }

        SDL_FRect dst = {
            ((float)win_w - dst_w) * 0.5f,
            cursor_y,
            dst_w,
            dst_h
        };
        SDL_RenderTexture(renderer, tex, NULL, &dst);

        cursor_y += dst_h + UI_CASCADE_PAGE_GAP;
        idx++;
    }
}
