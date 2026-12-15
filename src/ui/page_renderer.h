#ifndef PAGE_RENDERER_H
#define PAGE_RENDERER_H

#include <SDL3/SDL.h>
#include "anim_stream.h"
#include "core/plugin_manager.h"
#include "core/gallery_manager.h"
#include "core/prefetch_manager.h"
#include "ui/viewport.h"

typedef struct {
    SDL_Texture *tex1;
    int w1, h1;
    SDL_Texture *tex2;      // NULL si es 1 página o spread panorámico
    int w2, h2;
    int combined_w;
    int combined_h;
    int pages_shown;        // 1 o 2
    bool night_mode;        // Modo lectura nocturna
    bool cascade_mode;      // Modo cascada
    
     // Streaming animado (exclusivo de lectura 1P/2P)
    AnimStreamPlayer *active_stream;
    const AnimStreamAPI *anim_api;
} PageRenderer;

void page_renderer_init(PageRenderer *pr);
void page_renderer_destroy(PageRenderer *pr);
void page_renderer_stop_anim(PageRenderer *pr);

// Avanza el reloj de la animación activa y sube el nuevo fotograma a tex1 si corresponde
void page_renderer_update_anim(PageRenderer *pr, uint32_t delta_ms);

// Carga las texturas de la página actual (1P o 2P), reinicia el viewport y actualiza el título
void page_renderer_reload(
    PageRenderer *pr,
    SDL_Window *window,
    SDL_Renderer *renderer,
    PrefetchManager *pf,
    const GalleryManager *gm,
    Viewport *vp
);

void page_renderer_update_title(
    const PageRenderer *pr,
    SDL_Window *window,
    const GalleryManager *gm
);

void page_renderer_draw(
    const PageRenderer *pr,
    SDL_Renderer *renderer,
    const Viewport *vp,
    const GalleryManager *gm,
    int win_w,
    int win_h
);

#endif
