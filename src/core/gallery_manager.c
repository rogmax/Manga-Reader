#include "core/gallery_manager.h"
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_DIR_PATH 1024

static int natural_compare(const void *a, const void *b) {
    const char *s1 = *(const char *const *)a;
    const char *s2 = *(const char *const *)b;

    while (*s1 && *s2) {
        if (isdigit((unsigned char)*s1) && isdigit((unsigned char)*s2)) {
            char *end1 = NULL;
            char *end2 = NULL;
            unsigned long num1 = strtoul(s1, &end1, 10);
            unsigned long num2 = strtoul(s2, &end2, 10);
            if (num1 != num2) return (num1 < num2) ? -1 : 1;
            s1 = end1;
            s2 = end2;
        } else {
            int c1 = tolower((unsigned char)*s1);
            int c2 = tolower((unsigned char)*s2);
            if (c1 != c2) return c1 - c2;
            s1++;
            s2++;
        }
    }
    return (unsigned char)*s1 - (unsigned char)*s2;
}

static void normalize_dir_path(const char *src_dir, char *out_dir, size_t max_len) {
    SDL_strlcpy(out_dir, src_dir, max_len);
    size_t len = strlen(out_dir);
    while (len > 1 && (out_dir[len - 1] == '/' || out_dir[len - 1] == '\\')) {
        if (len == 3 && out_dir[1] == ':') break;
        out_dir[len - 1] = '\0';
        len--;
    }
}

static void extract_directory(const char *filepath, char *out_dir, size_t max_len) {
    const char *filename = path_get_filename(filepath);
    size_t dir_len = (size_t)(filename - filepath);

    if (dir_len == 0) {
        SDL_strlcpy(out_dir, ".", max_len);
        return;
    }

    if (dir_len > 1 && (filepath[dir_len - 1] == '/' || filepath[dir_len - 1] == '\\')) {
        if (!(dir_len == 3 && filepath[1] == ':')) {
            dir_len--;
        }
    }

    if (dir_len >= max_len) dir_len = max_len - 1;
    memcpy(out_dir, filepath, dir_len);
    out_dir[dir_len] = '\0';
}

void gallery_init(GalleryManager *gm) {
    if (!gm) return;
    gm->is_archive = false;
    gm->archive_path[0] = '\0';
    gm->am = NULL;
    gm->paths = NULL;
    gm->count = 0;
    gm->current_index = -1;
    gm->double_page = false;
    gm->manga_mode = false;
}

void gallery_destroy(GalleryManager *gm) {
    if (!gm) return;
    bool keep_double = gm->double_page;
    bool keep_manga  = gm->manga_mode;

    if (gm->paths) {
        for (int i = 0; i < gm->count; i++) {
            free(gm->paths[i]);
        }
        free(gm->paths);
        gm->paths = NULL;
    }
    gm->is_archive = false;
    gm->archive_path[0] = '\0';
    gm->am = NULL;
    gm->count = 0;
    gm->current_index = -1;
    gm->double_page = keep_double;
    gm->manga_mode = keep_manga;
}

static bool load_from_archive(
    GalleryManager *gm,
    PluginManager *pm,
    const ArchiveManager *am,
    const char *archive_path
) {
    int raw_count = 0;
    char **entries = archive_manager_list_entries(am, archive_path, &raw_count);
    if (!entries || raw_count == 0) {
        if (entries) archive_manager_free_list(am, archive_path, entries, raw_count);
        return false;
    }

    char **valid_entries = (char **)malloc((size_t)raw_count * sizeof(char *));
    if (!valid_entries) {
        archive_manager_free_list(am, archive_path, entries, raw_count);
        return false;
    }

    int valid_count = 0;
    for (int i = 0; i < raw_count; i++) {
        if (strstr(entries[i], "__MACOSX") != NULL) continue;

        if (plugin_manager_supports_file(pm, entries[i])) {
            size_t len = strlen(entries[i]) + 1;
            char *copy = (char *)malloc(len);
            if (copy) {
                memcpy(copy, entries[i], len);
                valid_entries[valid_count++] = copy;
            }
        }
    }
    archive_manager_free_list(am, archive_path, entries, raw_count);

    if (valid_count == 0) {
        free(valid_entries);
        return false;
    }

    qsort(valid_entries, (size_t)valid_count, sizeof(char *), natural_compare);

    gm->is_archive = true;
    gm->am = am;
    SDL_strlcpy(gm->archive_path, archive_path, sizeof(gm->archive_path));
    gm->paths = valid_entries;
    gm->count = valid_count;
    gm->current_index = 0;

    SDL_Log("Tomo cargado: %s (%d paginas)", path_get_filename(archive_path), gm->count);
    return true;
}

bool gallery_load_from_file(
    GalleryManager *gm,
    PluginManager *pm,
    const ArchiveManager *am,
    const char *filepath
) {
    if (!gm || !pm || !filepath) return false;
    gallery_destroy(gm);

    SDL_PathInfo dropped_info;
    bool is_directory = false;

    if (SDL_GetPathInfo(filepath, &dropped_info)) {
        is_directory = (dropped_info.type == SDL_PATHTYPE_DIRECTORY);
    }

    if (!is_directory && am && archive_manager_supports_file(am, filepath)) {
        return load_from_archive(gm, pm, am, filepath);
    }

    char dir_path[MAX_DIR_PATH];
    if (is_directory) {
        normalize_dir_path(filepath, dir_path, sizeof(dir_path));
    } else {
        extract_directory(filepath, dir_path, sizeof(dir_path));
    }

    int raw_count = 0;
    char **entries = SDL_GlobDirectory(dir_path, "*", 0, &raw_count);
    if (!entries || raw_count == 0) {
        if (entries) SDL_free(entries);
        return false;
    }

    char **valid_paths = (char **)malloc((size_t)raw_count * sizeof(char *));
    if (!valid_paths) {
        SDL_free(entries);
        return false;
    }

    int valid_count = 0;
    for (int i = 0; i < raw_count; i++) {
        if (!plugin_manager_supports_file(pm, entries[i])) continue;

        char full_path[MAX_DIR_PATH];
        SDL_snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, entries[i]);

        SDL_PathInfo info;
        if (SDL_GetPathInfo(full_path, &info) && info.type == SDL_PATHTYPE_FILE) {
            size_t len = strlen(full_path) + 1;
            char *copy = (char *)malloc(len);
            if (copy) {
                memcpy(copy, full_path, len);
                valid_paths[valid_count++] = copy;
            }
        }
    }
    SDL_free(entries);

    if (valid_count == 0) {
        free(valid_paths);
        return false;
    }

    qsort(valid_paths, (size_t)valid_count, sizeof(char *), natural_compare);

    gm->is_archive = false;
    gm->am = am;
    gm->paths = valid_paths;
    gm->count = valid_count;
    gm->current_index = 0;

    if (!is_directory) {
        const char *target_name = path_get_filename(filepath);
        for (int i = 0; i < valid_count; i++) {
            if (SDL_strcasecmp(path_get_filename(gm->paths[i]), target_name) == 0) {
                gm->current_index = i;
                break;
            }
        }
    }

    SDL_Log("Carpeta cargada: %s (%d paginas)", dir_path, gm->count);
    return true;
}

const char* gallery_current_display_name(const GalleryManager *gm) {
    if (!gm || gm->current_index < 0 || gm->current_index >= gm->count) return "";
    return path_get_filename(gm->paths[gm->current_index]);
}

bool gallery_step_forward(GalleryManager *gm, int step) {
    if (!gm || gm->count == 0 || gm->current_index >= gm->count - 1) return false;
    if (step < 1) step = 1;
    int next = gm->current_index + step;
    if (next >= gm->count) next = gm->count - 1;
    if (next == gm->current_index) return false;
    gm->current_index = next;
    return true;
}

bool gallery_step_backward(GalleryManager *gm, int step) {
    if (!gm || gm->count == 0 || gm->current_index <= 0) return false;
    if (step < 1) step = 1;
    int prev = gm->current_index - step;
    if (prev < 0) prev = 0;
    if (prev == gm->current_index) return false;
    gm->current_index = prev;
    return true;
}

bool gallery_shift_page(GalleryManager *gm, int delta) {
    if (!gm || gm->count == 0) return false;
    int target = gm->current_index + delta;
    if (target < 0 || target >= gm->count) return false;
    gm->current_index = target;
    return true;
}

bool gallery_first(GalleryManager *gm) {
    if (!gm || gm->count == 0 || gm->current_index == 0) return false;
    gm->current_index = 0;
    return true;
}

bool gallery_last(GalleryManager *gm) {
    if (!gm || gm->count == 0 || gm->current_index == gm->count - 1) return false;
    gm->current_index = gm->count - 1;
    return true;
}
