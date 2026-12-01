#ifndef PREFETCH_MANAGER_H
#define PREFETCH_MANAGER_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include "image_plugin.h"
#include "plugin_manager.h"
#include "gallery_manager.h"

#define PREFETCH_SLOTS 3

typedef struct {
    int page_index;             // -1 si está libre
    uint64_t generation;        // Para identificar antigüedad y descartar lejanas
    ImageBuffer buffer;         // Píxeles RGBA8888 listos en RAM
    LoadedPlugin *owner_plugin; // Plugin que decodificó el buffer (para llamar a free_buffer)
} PrefetchSlot;

typedef struct {
    PluginManager *pm;
    const GalleryManager *gm;

    SDL_Thread *worker_thread;
    SDL_Mutex *mutex;
    SDL_Condition *cond;

    bool running;
    int target_index;           // Página actual que está viendo el usuario
    uint64_t generation;        // Se incrementa cada vez que cambia de página o de tomo

    PrefetchSlot slots[PREFETCH_SLOTS];
} PrefetchManager;

void prefetch_manager_init(PrefetchManager *pf, PluginManager *pm, const GalleryManager *gm);
void prefetch_manager_destroy(PrefetchManager *pf);

// Limpia toda la caché (llamar al abrir una nueva carpeta o tomo comprimido)
void prefetch_manager_reset(PrefetchManager *pf);

// Notifica al hilo en segundo plano cuál es la página actual para que precargue index+1 e index-1
void prefetch_manager_notify_page(PrefetchManager *pf, int current_index);

// Obtiene la textura SDL3 de la página solicitada (usa la caché RAM si ya está lista, o decodifica al momento)
SDL_Texture* prefetch_manager_get_texture(
    PrefetchManager *pf,
    SDL_Renderer *renderer,
    int page_index,
    bool night_mode,
    int *out_w,
    int *out_h
);

#endif
