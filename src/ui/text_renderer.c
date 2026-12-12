#include "ui/text_renderer.h"
#include "ui/ui_theme.h"
#include "platform.h"
#include <string.h>

#if defined LINUX_OS
#include "app/linux_integration.h"
#endif
#define FONT_PATH_MAX 1024

static uint64_t fnv1a_hash(const char *str)
{
    uint64_t h = 14695981039346656037ULL;
    while (*str)
    {
        h ^= (unsigned char)(*str++);
        h *= 1099511628211ULL;
    }
    return h;
}

// Busca dinámicamente cualquier archivo .ttf u .otf dentro de la carpeta assets/
static bool find_asset_font(char *out_path, size_t max_len)
{
    const char *base = SDL_GetBasePath();
    if (!base)
        return false;

    char assets_dir[FONT_PATH_MAX];
    SDL_snprintf(assets_dir, sizeof(assets_dir), "%sassets", base);

    const char *patterns[] = {"*.ttf", "*.otf", NULL};
    for (int p = 0; patterns[p] != NULL; p++)
    {
        int count = 0;
        char **files = SDL_GlobDirectory(assets_dir, patterns[p], SDL_GLOB_CASEINSENSITIVE, &count);
        if (files && count > 0)
        {
            SDL_snprintf(out_path, max_len, "%s/%s", assets_dir, files[0]);
            SDL_free(files);
            return true;
        }
        if (files)
            SDL_free(files);
    }
    return false;
}

static TTF_Font *open_system_font(float ptsize, char *out_loaded_name, size_t name_len)
{
    const char *candidates[] = {
#if defined(_WIN32)
        "C:/Windows/Fonts/meiryo.ttc",
        "C:/Windows/Fonts/YuGothM.ttc",
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
#elif defined(__APPLE__)
        "/System/Library/Fonts/Hiragino Sans GB.ttc",
        "/System/Library/Fonts/Helvetica.ttc",
#endif
        NULL};

    TTF_Font *f=NULL;
    for (int i = 0; candidates[i] != NULL; i++)
    {
        f = TTF_OpenFont(candidates[i], ptsize);
        if (f)
        {
            TTF_SetFontHinting(f, TTF_HINTING_NORMAL);
            if (out_loaded_name && name_len > 0)
            {
                SDL_strlcpy(out_loaded_name, candidates[i], name_len);
            }
            return f;
        }
    }

#if defined LINUX_OS
    static bool queried = false;
    static char cjk_path[FONT_PATH_MAX] = {0};
    static char desktop_path[FONT_PATH_MAX] = {0};
    const char *loaded = NULL;

    // 1. Consultar rutas solo la primera vez
    if (!queried)
    {
        queried = true;
        linux_get_cjk_font_path(cjk_path, sizeof(cjk_path));
        linux_get_desktop_font_path(desktop_path, sizeof(desktop_path), NULL);
    }

    // 2. Abrir la fuente en CADA llamada (font_small, font_normal, font_title)
    if (cjk_path[0] != '\0')
    {
        f = TTF_OpenFont(cjk_path, ptsize);
        if (f)
            loaded = cjk_path;
    }
    if (!f && desktop_path[0] != '\0')
    {
        f = TTF_OpenFont(desktop_path, ptsize);
        if (f)
            loaded = desktop_path;
    }
    if (f)
    {
        TTF_SetFontHinting(f, TTF_HINTING_NORMAL);
        if (out_loaded_name && name_len > 0)
        {
            SDL_strlcpy(out_loaded_name, loaded, name_len);
        }
        return f;
    }

#endif
    return NULL;
}

static TTF_Font *open_font_with_fallback(float ptsize, TTF_Font **out_fallback, bool log_source)
{
    if (out_fallback)
        *out_fallback = NULL;

    char asset_font[FONT_PATH_MAX];
    if (find_asset_font(asset_font, sizeof(asset_font)))
    {
        TTF_Font *f = TTF_OpenFont(asset_font, ptsize);
        if (f)
        {
            if (log_source)
            {
                SDL_Log("[OK] Fuente personalizada cargada desde assets: %s", asset_font);
            }
            // Añadir fuente CJK del sistema como respaldo para kanjis/chino
            char fb_name[FONT_PATH_MAX] = {0};
            TTF_Font *fb = open_system_font(ptsize, fb_name, sizeof(fb_name));
            if (fb)
            {
                TTF_AddFallbackFont(f, fb);
                if (out_fallback)
                    *out_fallback = fb;
            }
            return f;
        }
    }

    char sys_name[FONT_PATH_MAX] = {0};
    TTF_Font *sys_font = open_system_font(ptsize, sys_name, sizeof(sys_name));
    if (sys_font && log_source)
    {
        SDL_Log("[INFO] Sin fuente en assets/; usando fuente del sistema: %s", sys_name);
    }
    return sys_font;
}

bool text_renderer_init(TextRenderer *tr)
{
    if (!tr)
        return false;
    memset(tr, 0, sizeof(TextRenderer));

    if (!TTF_Init())
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error iniciando SDL3_ttf: %s", SDL_GetError());
        return false;
    }

    tr->font_small = open_font_with_fallback(UI_FONT_SIZE_SMALL, &tr->fallback_small, false);
    tr->font_normal = open_font_with_fallback(UI_FONT_SIZE_NORMAL, &tr->fallback_normal, true);
    tr->font_title = open_font_with_fallback(UI_FONT_SIZE_TITLE, &tr->fallback_title, false);

    if (!tr->font_normal)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "[WARN] No se encontro ninguna fuente TTF; se usara texto debug.");
        return false;
    }
    return true;
}

void text_renderer_destroy(TextRenderer *tr)
{
    if (!tr)
        return;
    for (int i = 0; i < tr->cache_count; i++)
    {
        if (tr->cache[i].tex)
        {
            SDL_DestroyTexture(tr->cache[i].tex);
            tr->cache[i].tex = NULL;
        }
    }
    tr->cache_count = 0;

    if (tr->font_small)
        TTF_CloseFont(tr->font_small);
    if (tr->font_normal)
        TTF_CloseFont(tr->font_normal);
    if (tr->font_title)
        TTF_CloseFont(tr->font_title);
    if (tr->fallback_small)
        TTF_CloseFont(tr->fallback_small);
    if (tr->fallback_normal)
        TTF_CloseFont(tr->fallback_normal);
    if (tr->fallback_title)
        TTF_CloseFont(tr->fallback_title);

    memset(tr, 0, sizeof(TextRenderer));
    TTF_Quit();
}

static TTF_Font *get_font_level(const TextRenderer *tr, int level)
{
    if (level == 0 && tr->font_small)
        return tr->font_small;
    if (level == 2 && tr->font_title)
        return tr->font_title;
    return tr->font_normal;
}

int text_renderer_measure_width(const TextRenderer *tr, int size_level, const char *text, size_t byte_len)
{
    if (!tr || !text || byte_len == 0)
        return 0;
    TTF_Font *font = get_font_level(tr, size_level);
    if (!font)
        return (int)(byte_len * 8);

    int w = 0, h = 0;
    if (TTF_GetStringSize(font, text, byte_len, &w, &h))
    {
        return w;
    }
    return (int)(byte_len * 8);
}

void text_renderer_draw(
    TextRenderer *tr,
    SDL_Renderer *renderer,
    float x,
    float y,
    int size_level,
    SDL_Color color,
    const char *text)
{
    if (!renderer || !text || text[0] == '\0')
        return;

    SDL_SetRenderScale(renderer, 1.0f, 1.0f);

    TTF_Font *font = tr ? get_font_level(tr, size_level) : NULL;
    if (!font)
    {
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
        SDL_RenderDebugText(renderer, x, y, text);
        return;
    }

    uint64_t h = fnv1a_hash(text);
    TextCacheItem *item = NULL;

    for (int i = 0; i < tr->cache_count; i++)
    {
        if (tr->cache[i].hash == h && tr->cache[i].font_size == size_level)
        {
            item = &tr->cache[i];
            break;
        }
    }

    if (!item)
    {
        SDL_Color white = {255, 255, 255, 255};
        SDL_Surface *surf = TTF_RenderText_Blended(font, text, 0, white);
        if (!surf)
            return;

        SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer, surf);
        int w = surf->w;
        int height = surf->h;
        SDL_DestroySurface(surf);
        if (!tex)
            return;

        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

        int slot = -1;
        if (tr->cache_count < UI_TEXT_CACHE_MAX)
        {
            slot = tr->cache_count++;
        }
        else
        {
            uint64_t oldest = UINT64_MAX;
            for (int i = 0; i < tr->cache_count; i++)
            {
                if (tr->cache[i].last_used < oldest)
                {
                    oldest = tr->cache[i].last_used;
                    slot = i;
                }
            }
            if (tr->cache[slot].tex)
                SDL_DestroyTexture(tr->cache[slot].tex);
        }

        item = &tr->cache[slot];
        item->hash = h;
        item->font_size = size_level;
        item->tex = tex;
        item->w = w;
        item->h = height;
    }

    item->last_used = ++tr->clock;

    SDL_SetTextureColorMod(item->tex, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(item->tex, color.a);

    SDL_FRect dst = {x, y, (float)item->w, (float)item->h};
    SDL_RenderTexture(renderer, item->tex, NULL, &dst);
}
