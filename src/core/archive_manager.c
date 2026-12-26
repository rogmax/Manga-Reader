#include "archive_manager.h"
#include "plugin_manager.h"
#include <string.h>
#include <ctype.h>

#if defined(_WIN32)
    #include <windows.h>
    #define PLUGIN_EXT ".dll"
#elif defined(__APPLE__)
    #define PLUGIN_EXT ".dylib"
#else
    #define PLUGIN_EXT ".so"
#endif


#define PATH_BUF_SIZE 1024
#define EXT_SINGLE_SIZE 32

static bool extract_ext(const char *filepath, char *out_ext, size_t max_len) {
    const char *filename = path_get_filename(filepath);
    const char *dot = strrchr(filename, '.');
    if (!dot || *(dot + 1) == '\0') return false;

    size_t len = strlen(dot + 1);
    if (len >= max_len) return false;

    for (size_t i = 0; i <= len; i++) {
        out_ext[i] = (char)tolower((unsigned char)dot[1 + i]);
    }
    return true;
}

static const LoadedArchivePlugin* find_archive_plugin(const ArchiveManager *am, const char *filepath) {
    if (!am || !filepath) return NULL;
    char ext[EXT_SINGLE_SIZE];
    if (!extract_ext(filepath, ext, sizeof(ext))) return NULL;

    for (int i = 0; i < am->count; i++) {
        char copy[ARCHIVE_EXT_BUF_SIZE];
        SDL_strlcpy(copy, am->items[i].extensions, sizeof(copy));

        char *token = strtok(copy, ",");
        while (token) {
            if (strcmp(token, ext) == 0) {
                return &am->items[i];
            }
            token = strtok(NULL, ",");
        }
    }
    return NULL;
}

bool archive_manager_supports_file(const ArchiveManager *am, const char *filepath) {
    return find_archive_plugin(am, filepath) != NULL;
}

void archive_manager_init(ArchiveManager *am) {
    if (!am) return;
    am->count = 0;

    const char *base_path = SDL_GetBasePath();
    if (!base_path) return;

    char plugins_dir[PATH_BUF_SIZE];
    SDL_snprintf(plugins_dir, sizeof(plugins_dir), "%splugins", base_path);

#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    const char *pattern = "archive_*.dll";
#else
    const char *pattern = "archive_*.so";
#endif

    int file_count = 0;
    char **files = SDL_GlobDirectory(plugins_dir, pattern, 0, &file_count);
    if (!files) return;

    for (int i = 0; i < file_count && am->count < MAX_ARCHIVE_PLUGINS; i++) {
        char full_path[PATH_BUF_SIZE];
        SDL_snprintf(full_path, sizeof(full_path), "%s/%s", plugins_dir, files[i]);

        SDL_SharedObject *obj = SDL_LoadObject(full_path);
        if (!obj) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "No se pudo cargar %s: %s", files[i], SDL_GetError());
            continue;
        }

        ArchiveGetExtsFn get_exts     = (ArchiveGetExtsFn)SDL_LoadFunction(obj, "archive_plugin_get_extensions");
        ArchiveListEntriesFn list_fn  = (ArchiveListEntriesFn)SDL_LoadFunction(obj, "archive_plugin_list_entries");
        ArchiveFreeListFn free_l_fn   = (ArchiveFreeListFn)SDL_LoadFunction(obj, "archive_plugin_free_list");
        ArchiveExtractMemFn ext_fn    = (ArchiveExtractMemFn)SDL_LoadFunction(obj, "archive_plugin_extract_memory");
        ArchiveFreeMemFn free_m_fn    = (ArchiveFreeMemFn)SDL_LoadFunction(obj, "archive_plugin_free_memory");
        ArchiveProbeFn prove_arch_fn  = (ArchiveProbeFn)SDL_LoadFunction(obj, "archive_plugin_probe");
        
        if (get_exts && list_fn && free_l_fn && ext_fn && free_m_fn) {
            LoadedArchivePlugin *slot = &am->items[am->count];
            slot->handle         = obj;
            slot->list_entries   = list_fn;
            slot->free_list      = free_l_fn;
            slot->extract_memory = ext_fn;
            slot->free_memory    = free_m_fn;
            slot->probe          =  prove_arch_fn;

            SDL_strlcpy(slot->extensions, get_exts(), sizeof(slot->extensions));

            SDL_Log("[OK] Plugin de contenedores cargado: %s -> (%s)", files[i], slot->extensions);
            am->count++;
        } else {
            SDL_UnloadObject(obj);
        }
    }

    SDL_free(files);
}

void archive_manager_destroy(ArchiveManager *am) {
    if (!am) return;
    for (int i = 0; i < am->count; i++) {
        if (am->items[i].handle) {
            SDL_UnloadObject(am->items[i].handle);
            am->items[i].handle = NULL;
        }
    }
    am->count = 0;
}

char** archive_manager_list_entries(const ArchiveManager *am, const char *archive_path, int *out_count) {
    const LoadedArchivePlugin *p = find_archive_plugin(am, archive_path);
    if (!p) return NULL;
    return p->list_entries(archive_path, out_count);
}

void archive_manager_free_list(const ArchiveManager *am, const char *archive_path, char **list, int count) {
    const LoadedArchivePlugin *p = find_archive_plugin(am, archive_path);
    if (p) p->free_list(list, count);
}

uint8_t* archive_manager_extract_to_memory(
    const ArchiveManager *am,
    const char *archive_path,
    const char *entry_name,
    size_t *out_size
) {
    const LoadedArchivePlugin *p = find_archive_plugin(am, archive_path);
    if (!p) return NULL;
    return p->extract_memory(archive_path, entry_name, out_size);
}

void archive_manager_free_memory(const ArchiveManager *am, const char *archive_path, uint8_t *buffer) {
    const LoadedArchivePlugin *p = find_archive_plugin(am, archive_path);
    if (p) p->free_memory(buffer);
}

ArchiveStatus archive_manager_probe_file(const ArchiveManager *am, const char *archive_path) {
    const LoadedArchivePlugin *p = find_archive_plugin(am, archive_path);
    if (!p) return ARCHIVE_STATUS_UNSUPPORTED;

    if (p->probe) {
        return p->probe(archive_path);
    }

    // Respaldo para plugins sin probe (ej. archive_pdf)
    int count = 0;
    char **entries = p->list_entries(archive_path, &count);
    if (!entries) return ARCHIVE_STATUS_CORRUPT;
    p->free_list(entries, count);
    return (count > 0) ? ARCHIVE_STATUS_OK : ARCHIVE_STATUS_EMPTY;
}
