#ifndef TEXT_RENDERER_H
#define TEXT_RENDERER_H

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <stdbool.h>

#define TEXT_CACHE_MAX 256

typedef struct {
    uint64_t hash;
    int font_size;
    SDL_Texture *tex;
    int w;
    int h;
    uint64_t last_used;
} TextCacheItem;

typedef struct {
    TTF_Font *font_small;
    TTF_Font *font_normal;
    TTF_Font *font_title;

    // Fuentes CJK de respaldo del sistema (para que Roboto Condensed muestre kanjis/chino)
    TTF_Font *fallback_small;
    TTF_Font *fallback_normal;
    TTF_Font *fallback_title;

    TextCacheItem cache[TEXT_CACHE_MAX];
    int cache_count;
    uint64_t clock;
} TextRenderer;

bool text_renderer_init(TextRenderer *tr);
void text_renderer_destroy(TextRenderer *tr);

void text_renderer_draw(
    TextRenderer *tr,
    SDL_Renderer *renderer,
    float x,
    float y,
    int size_level,
    SDL_Color color,
    const char *text
);

int text_renderer_measure_width(const TextRenderer *tr, int size_level, const char *text, size_t byte_len);

#endif
