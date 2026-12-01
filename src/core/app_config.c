#include "core/app_config.h"
#include "core/app_paths.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void app_config_set_defaults(AppConfig *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(AppConfig));
    cfg->manga_mode = true;
    cfg->double_page = false;
    cfg->cascade_mode = false;
    cfg->night_mode = false;
    cfg->last_path[0] = '\0';
    cfg->last_page = 0;
}

static bool get_config_filepath(char *out_path, size_t max_len) {
    const char *base = app_get_data_path();
    if (!base) return false;
    SDL_snprintf(out_path, max_len, "%sconfig.json", base);
    return true;
}

// Escapa barras invertidas '\' y comillas '"' para JSON válido en Windows
static void json_write_escaped_string(FILE *f, const char *str) {
    fputc('"', f);
    for (const char *p = str; *p; p++) {
        if (*p == '\\') fputs("\\\\", f);
        else if (*p == '"') fputs("\\\"", f);
        else if (*p == '\n') fputs("\\n", f);
        else if (*p == '\r') fputs("\\r", f);
        else if (*p == '\t') fputs("\\t", f);
        else fputc(*p, f);
    }
    fputc('"', f);
}

static bool json_parse_bool(const char *json, const char *key, bool fallback) {
    char pattern[64];
    SDL_snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(json, pattern);
    if (!pos) return fallback;

    const char *colon = strchr(pos + strlen(pattern), ':');
    if (!colon) return fallback;

    while (*colon == ':' || *colon == ' ' || *colon == '\t' || *colon == '\r' || *colon == '\n') {
        colon++;
    }
    if (strncmp(colon, "true", 4) == 0) return true;
    if (strncmp(colon, "false", 5) == 0) return false;
    return fallback;
}

static int json_parse_int(const char *json, const char *key, int fallback) {
    char pattern[64];
    SDL_snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(json, pattern);
    if (!pos) return fallback;

    const char *colon = strchr(pos + strlen(pattern), ':');
    if (!colon) return fallback;

    while (*colon == ':' || *colon == ' ' || *colon == '\t') colon++;
    return atoi(colon);
}

static void json_parse_string(const char *json, const char *key, char *out_buf, size_t max_len) {
    if (!out_buf || max_len == 0) return;
    memset(out_buf, 0, max_len);

    char pattern[64];
    SDL_snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char *pos = strstr(json, pattern);
    if (!pos) return;

    const char *colon = strchr(pos + strlen(pattern), ':');
    if (!colon) return;

    const char *start = strchr(colon, '"');
    if (!start) return;
    start++;

    size_t w = 0;
    while (*start && *start != '"' && w + 1 < max_len) {
        if (*start == '\\' && *(start + 1) != '\0') {
            start++;
        }
        out_buf[w++] = *start++;
    }
    out_buf[w] = '\0';
}

bool app_config_load(AppConfig *cfg) {
    if (!cfg) return false;
    app_config_set_defaults(cfg);

    char path[BROWSER_MAX_PATH];
    if (!get_config_filepath(path, sizeof(path))) return false;

    size_t size = 0;
    char *data = (char *)SDL_LoadFile(path, &size);
    if (!data || size == 0) {
        if (data) SDL_free(data);
        return false;
    }

    cfg->manga_mode     = json_parse_bool(data, "manga_mode", true);
    cfg->double_page    = json_parse_bool(data, "double_page", false);
    cfg->cascade_mode   = json_parse_bool(data, "cascade_mode", false);
    cfg->night_mode     = json_parse_bool(data, "night_mode", false);
    cfg->was_in_library = json_parse_bool(data, "was_in_library", false);
    cfg->last_page      = json_parse_int(data, "last_page", 0);
    json_parse_string(data, "last_path", cfg->last_path, sizeof(cfg->last_path));

    SDL_free(data);
    SDL_Log("[OK] Configuracion cargada desde: %s", path);
    return true;
}

bool app_config_save(const AppConfig *cfg) {
    if (!cfg) return false;

    char path[BROWSER_MAX_PATH];
    if (!get_config_filepath(path, sizeof(path))) return false;

    FILE *f = fopen(path, "wb");
    if (!f) return false;

    fprintf(f, "{\n");
    fprintf(f, "  \"manga_mode\": %s,\n", cfg->manga_mode ? "true" : "false");
    fprintf(f, "  \"double_page\": %s,\n", cfg->double_page ? "true" : "false");
    fprintf(f, "  \"cascade_mode\": %s,\n", cfg->cascade_mode ? "true" : "false");
    fprintf(f, "  \"night_mode\": %s,\n", cfg->night_mode ? "true" : "false");
    fprintf(f, "  \"was_in_library\": %s,\n", cfg->was_in_library ? "true" : "false");
    fprintf(f, "  \"last_path\": ");
    json_write_escaped_string(f, cfg->last_path);
    fprintf(f, ",\n");
    fprintf(f, "  \"last_page\": %d\n", cfg->last_page);
    fprintf(f, "}\n");

    fclose(f);
    SDL_Log("[OK] Configuracion guardada en: %s", path);
    return true;
}


bool app_config_find_fallback_asset(char *out_path, size_t max_len) {
    const char *base = SDL_GetBasePath();
    if (!base) return false;

    char assets_dir[BROWSER_MAX_PATH];
    SDL_snprintf(assets_dir, sizeof(assets_dir), "%sassets", base);

    // 1. Buscar primero welcome.png / cover.png / default.png
    const char *preferred[] = { "welcome.png", "welcome.jpg", "cover.png", "cover.jpg", NULL };
    for (int i = 0; preferred[i] != NULL; i++) {
        SDL_snprintf(out_path, max_len, "%s/%s", assets_dir, preferred[i]);
        SDL_PathInfo info;
        if (SDL_GetPathInfo(out_path, &info) && info.type == SDL_PATHTYPE_FILE) {
            return true;
        }
    }

    // 2. Si no existe ninguno con ese nombre, buscar cualquier otra imagen en assets/ (excluyendo folder.png y up.png)
    const char *patterns[] = { "*.png", "*.jpg", "*.webp", NULL };
    for (int p = 0; patterns[p] != NULL; p++) {
        int count = 0;
        char **files = SDL_GlobDirectory(assets_dir, patterns[p], SDL_GLOB_CASEINSENSITIVE, &count);
        if (files) {
            for (int i = 0; i < count; i++) {
                if (SDL_strcasecmp(files[i], "folder.png") != 0 &&
                    SDL_strcasecmp(files[i], "up.png") != 0 &&
                    SDL_strcasecmp(files[i], "icon.png") != 0)
                {
                    SDL_snprintf(out_path, max_len, "%s/%s", assets_dir, files[i]);
                    SDL_free(files);
                    return true;
                }
            }
            SDL_free(files);
        }
    }
    return false;
}
