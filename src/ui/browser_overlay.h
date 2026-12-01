#ifndef BROWSER_OVERLAY_H
#define BROWSER_OVERLAY_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include "core/plugin_manager.h"
#include "core/archive_manager.h"

#define BROWSER_MAX_PATH 2048

typedef enum {
    ENTRY_PARENT_DIR,   // ".."
    ENTRY_DIRECTORY,    // Subcarpeta
    ENTRY_ARCHIVE,      // .cbz, .cbr, .cb7, .zip, .rar, .7z
    ENTRY_IMAGE         // .jpg, .png, .webp, .jxl, .avif, etc.
} BrowserEntryType;

typedef struct {
    char name[256];
    char full_path[BROWSER_MAX_PATH];
    BrowserEntryType type;
} BrowserEntry;

typedef struct {
    bool is_open;
    char current_dir[BROWSER_MAX_PATH];
    BrowserEntry *entries;
    int count;
    int selected_index;
    int scroll_offset;

    const PluginManager *pm;
    const ArchiveManager *am;
} BrowserOverlay;

void browser_init(BrowserOverlay *bo, const PluginManager *pm, const ArchiveManager *am);
void browser_destroy(BrowserOverlay *bo);

// Abre o cierra el explorador; si se abre, sincroniza la carpeta con el archivo/carpeta actual
void browser_toggle(BrowserOverlay *bo, const char *reference_path);
void browser_set_directory(BrowserOverlay *bo, const char *dir_path);

// Procesa teclado y ratón cuando el overlay está abierto.
// Devuelve true y rellena out_selected_path si el usuario eligió un tomo, imagen o carpeta para leer.
bool browser_handle_event(
    BrowserOverlay *bo,
    const SDL_Event *event,
    SDL_Window *window,
    char *out_selected_path,
    size_t max_len
);

// Dibuja la interfaz del mini explorador sobre el renderer de SDL3
void browser_render(const BrowserOverlay *bo, SDL_Renderer *renderer, int win_w, int win_h);

// Permite saltar al capítulo/tomo siguiente (+1) o anterior (-1) sin abrir el overlay
bool browser_step_sibling(
    BrowserOverlay *bo,
    const char *current_item_path,
    int delta,
    char *out_next_path,
    size_t max_len
);

#endif
