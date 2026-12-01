#ifndef PLUGIN_MANAGER_H
#define PLUGIN_MANAGER_H

#include <SDL3/SDL.h>
#include "image_plugin.h"

#define MAX_PLUGINS 32
#define EXT_BUFFER_SIZE 128

typedef struct {
    SDL_SharedObject *handle;
    char extensions[EXT_BUFFER_SIZE];
    DecodeImageFn decode;
    FreeImageFn free_buffer;
} LoadedPlugin;

typedef struct {
    LoadedPlugin items[MAX_PLUGINS];
    int count;
} PluginManager;

void plugin_manager_init(PluginManager *pm);
void plugin_manager_destroy(PluginManager *pm);
const char* path_get_filename(const char *filepath);

SDL_Texture* plugin_manager_load_texture(
    PluginManager *pm,
    SDL_Renderer *renderer,
    const char *filepath,
    int *out_w,
    int *out_h
);

// Verifica si la extensión del archivo coincide con algún plugin cargado
bool plugin_manager_supports_file(PluginManager *pm, const char *filepath);

// Verifica si el archivo no es corrupto o malicioso
const char *plugin_manager_detect_magic_ext(const uint8_t *data, size_t size);

// Decodifica una imagen desde un buffer en memoria RAM (usado para tomos .cbz/.cbr)
SDL_Texture* plugin_manager_load_texture_from_memory(
    PluginManager *pm,
    SDL_Renderer *renderer,
    const char *virtual_filename,
    const uint8_t *data,
    size_t size,
    int *out_w,
    int *out_h
);

#endif
