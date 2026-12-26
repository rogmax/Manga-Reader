#ifndef ARCHIVE_MANAGER_H
#define ARCHIVE_MANAGER_H

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "archive_plugin.h"

#define MAX_ARCHIVE_PLUGINS 16
#define ARCHIVE_EXT_BUF_SIZE 128

typedef struct {
    SDL_SharedObject *handle;
    char extensions[ARCHIVE_EXT_BUF_SIZE];
    ArchiveListEntriesFn list_entries;
    ArchiveFreeListFn free_list;
    ArchiveExtractMemFn extract_memory;
    ArchiveFreeMemFn free_memory;
    ArchiveProbeFn probe; // Opcional: detecta cifrado, corrupción o vacío
} LoadedArchivePlugin;

typedef struct {
    LoadedArchivePlugin items[MAX_ARCHIVE_PLUGINS];
    int count;
} ArchiveManager;

void archive_manager_init(ArchiveManager *am);
void archive_manager_destroy(ArchiveManager *am);

// Verifica si la extensión corresponde a un contenedor soportado (.cbz, .cbr, .cb7, .zip, .rar, .7z)
bool archive_manager_supports_file(const ArchiveManager *am, const char *filepath);

// Inspecciona el estado real del contenedor (OK, cifrado, corrupto, vacío o sin plugin)
ArchiveStatus archive_manager_probe_file(const ArchiveManager *am, const char *archive_path);

// Lista todos los nombres de archivos internos dentro del tomo comprimido
// Devuelve un arreglo terminado en NULL que debe liberarse con archive_free_list()
char** archive_manager_list_entries(const ArchiveManager *am, const char *archive_path, int *out_count);
void archive_manager_free_list(const ArchiveManager *am, const char *archive_path, char **list, int count);

// Extrae una entrada específica del archivo comprimido directamente a memoria RAM
uint8_t* archive_manager_extract_to_memory(
    const ArchiveManager *am,
    const char *archive_path,
    const char *entry_name,
    size_t *out_size
);
void archive_manager_free_memory(const ArchiveManager *am, const char *archive_path, uint8_t *buffer);

#endif
