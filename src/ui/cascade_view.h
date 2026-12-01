#ifndef CASCADE_VIEW_H
#define CASCADE_VIEW_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include "core/gallery_manager.h"
#include "core/prefetch_manager.h"
#include "ui/ui_theme.h"

typedef struct {
    int page_index;
    bool night_mode;
    SDL_Texture *tex;
    int w;
    int h;
    uint64_t last_used;
} CascadeTexSlot;

typedef struct {
    bool active;
    float scroll_y;         // Desplazamiento acumulado dentro de la página actual
    float zoom;             // Factor de ancho (1.0 = ancho completo o 75% si es muy ancho)
    bool is_dragging;

    CascadeTexSlot slots[UI_CASCADE_CACHE_SLOTS];
    uint64_t clock;
} CascadeView;

void cascade_view_init(CascadeView *cv);
void cascade_view_destroy(CascadeView *cv);
void cascade_view_reset(CascadeView *cv);

// Devuelve true si cambió la página actual (para actualizar el título de la ventana)
bool cascade_view_handle_event(
    CascadeView *cv,
    const SDL_Event *event,
    SDL_Window *window,
    GalleryManager *gm,
    PrefetchManager *pf
);

// Renderiza la cascada continua desde gm->current_index hacia abajo y arriba
void cascade_view_render(
    CascadeView *cv,
    SDL_Renderer *renderer,
    GalleryManager *gm,
    PrefetchManager *pf,
    bool night_mode,
    int win_w,
    int win_h,
    bool *out_page_changed
);

#endif
