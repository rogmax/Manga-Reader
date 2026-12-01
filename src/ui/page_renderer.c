#include "ui/page_renderer.h"
#include "core/plugin_manager.h"
#include <string.h>

#define TITLE_BUFFER_SIZE 512

void page_renderer_init(PageRenderer *pr) {
    if (!pr) return;
    memset(pr, 0, sizeof(PageRenderer));
}

void page_renderer_destroy(PageRenderer *pr) {
    if (!pr) return;
    if (pr->tex1) {
        SDL_DestroyTexture(pr->tex1);
        pr->tex1 = NULL;
    }
    if (pr->tex2) {
        SDL_DestroyTexture(pr->tex2);
        pr->tex2 = NULL;
    }
    pr->w1 = pr->h1 = 0;
    pr->w2 = pr->h2 = 0;
    pr->combined_w = 0;
    pr->combined_h = 0;
    pr->pages_shown = 0;
}

void page_renderer_update_title(
    const PageRenderer *pr,
    SDL_Window *window,
    const GalleryManager *gm
) {
    if (!pr || !window || !gm) return;

    char title[TITLE_BUFFER_SIZE];
    char page_str[64];

        if (!pr->cascade_mode && pr->pages_shown == 2 && gm->current_index + 1 < gm->count) {
        SDL_snprintf(page_str, sizeof(page_str), "%d-%d/%d",
                     gm->current_index + 1, gm->current_index + 2, gm->count);
    } else {
        SDL_snprintf(page_str, sizeof(page_str), "%d/%d",
                     gm->current_index + 1, gm->count);
    }

    const char *mode_tag = pr->cascade_mode
        ? "CASCADA"
        : (gm->double_page
            ? (gm->manga_mode ? "2P | MANGA <-" : "2P | OCC ->")
            : (gm->manga_mode ? "1P | MANGA <-" : "1P | OCC ->"));


    if (gm->is_archive) {
        SDL_snprintf(title, sizeof(title), "Visor Manga SDL3 [%s] [%s] %s - %s",
                     page_str, mode_tag,
                     path_get_filename(gm->archive_path),
                     gallery_current_display_name(gm));
    } else {
        SDL_snprintf(title, sizeof(title), "Visor Manga SDL3 [%s] [%s] - %s",
                     page_str, mode_tag,
                     gallery_current_display_name(gm));
    }

    SDL_strlcat(title,pr->night_mode ? " [NOCHE]" : "",sizeof(title));
    
    SDL_SetWindowTitle(window, title);
}

void page_renderer_reload(
    PageRenderer *pr,
    SDL_Window *window,
    SDL_Renderer *renderer,
    PrefetchManager *pf,
    const GalleryManager *gm,
    Viewport *vp
) {
    if (!pr || !renderer || !pf || !gm) return;

    int w1 = 0, h1 = 0;
    SDL_Texture *t1 = prefetch_manager_get_texture(pf, renderer, gm->current_index,pr->night_mode, &w1, &h1);
    if (!t1 || w1 <= 0 || h1 <= 0) return;

    SDL_Texture *t2 = NULL;
    int w2 = 0, h2 = 0;

    bool first_is_spread = (w1 > h1);
    if (gm->double_page && !first_is_spread && (gm->current_index + 1 < gm->count)) {
        t2 = prefetch_manager_get_texture(pf, renderer, gm->current_index + 1,pr->night_mode, &w2, &h2);
        if (t2 && w2 > h2) {
            SDL_DestroyTexture(t2);
            t2 = NULL;
            w2 = h2 = 0;
        }
    }

    page_renderer_destroy(pr);
    pr->tex1 = t1;
    pr->w1 = w1;
    pr->h1 = h1;

    if (t2 && w2 > 0 && h2 > 0) {
        pr->tex2 = t2;
        pr->w2 = w2;
        pr->h2 = h2;
        float scaled_w2 = (float)w2 * ((float)h1 / (float)h2);
        pr->combined_w = w1 + (int)(scaled_w2 + 0.5f);
        pr->combined_h = h1;
        pr->pages_shown = 2;

        prefetch_manager_notify_page(pf, gm->current_index + 1);
    } else {
        pr->combined_w = w1;
        pr->combined_h = h1;
        pr->pages_shown = 1;
    }

    viewport_reset(vp);
    page_renderer_update_title(pr, window, gm);
}

void page_renderer_draw(
    const PageRenderer *pr,
    SDL_Renderer *renderer,
    const Viewport *vp,
    const GalleryManager *gm,
    int win_w,
    int win_h
) {
    if (!pr || !pr->tex1 || pr->combined_w <= 0 || pr->combined_h <= 0) return;

    SDL_FRect dst = viewport_compute_dest_rect(vp, win_w, win_h, pr->combined_w, pr->combined_h);

    if (pr->pages_shown == 1 || !pr->tex2) {
        SDL_RenderTexture(renderer, pr->tex1, NULL, &dst);
    } else {
        float ratio1 = (float)pr->w1 / (float)pr->combined_w;
        float dst_w1 = dst.w * ratio1;
        float dst_w2 = dst.w - dst_w1;

        SDL_FRect rect1, rect2;
        if (gm->manga_mode) {
            rect2 = (SDL_FRect){ .x = dst.x,          .y = dst.y, .w = dst_w2, .h = dst.h };
            rect1 = (SDL_FRect){ .x = dst.x + dst_w2, .y = dst.y, .w = dst_w1, .h = dst.h };
        } else {
            rect1 = (SDL_FRect){ .x = dst.x,          .y = dst.y, .w = dst_w1, .h = dst.h };
            rect2 = (SDL_FRect){ .x = dst.x + dst_w1, .y = dst.y, .w = dst_w2, .h = dst.h };
        }

        SDL_RenderTexture(renderer, pr->tex1, NULL, &rect1);
        SDL_RenderTexture(renderer, pr->tex2, NULL, &rect2);
    }
}
