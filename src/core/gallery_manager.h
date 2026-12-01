#ifndef GALLERY_MANAGER_H
#define GALLERY_MANAGER_H

#include <stdbool.h>
#include "plugin_manager.h"
#include "archive_manager.h"

typedef struct {
    bool is_archive;                // true si es un .cbz/.cbr/.cb7, false si es una carpeta normal
    char archive_path[1024];        // Ruta del archivo comprimido (si is_archive == true)
    const ArchiveManager *am;       // Referencia al gestor de plugins de contenedores
    char **paths;                   // Rutas de archivos o nombres de entradas internas del tomo
    int count;
    int current_index;
    // Configuración de lectura
    bool double_page;       // false = 1 página, true = 2 páginas lado a lado
    bool manga_mode;        // true = Derecha -> Izquierda (Manga), false = Izquierda -> Derecha
} GalleryManager;

void gallery_init(GalleryManager *gm);
void gallery_destroy(GalleryManager *gm);

bool gallery_load_from_file(
    GalleryManager *gm,
    PluginManager *pm,
    const ArchiveManager *am,
    const char *filepath
);

const char* gallery_current_display_name(const GalleryManager *gm);

// Navegación consciente del modo doble página (step = 1 o 2) y dirección de lectura
bool gallery_step_forward(GalleryManager *gm, int step);
bool gallery_step_backward(GalleryManager *gm, int step);
bool gallery_shift_page(GalleryManager *gm, int delta); // Ajuste fino +/- 1 página para emparejar portadas
bool gallery_first(GalleryManager *gm);
bool gallery_last(GalleryManager *gm);

#endif