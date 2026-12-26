#ifndef ARCHIVE_PLUGIN_H
#define ARCHIVE_PLUGIN_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#if defined(_WIN32)
    #define PLUGIN_EXPORT __declspec(dllexport)
#else
    #define PLUGIN_EXPORT __attribute__((visibility("default")))
#endif
typedef enum {
    ARCHIVE_STATUS_OK = 0,
    ARCHIVE_STATUS_ENCRYPTED,     // Archivo con contraseña o cabeceras cifradas
    ARCHIVE_STATUS_CORRUPT,       // Archivo dañado, truncado o formato inválido
    ARCHIVE_STATUS_EMPTY,         // Contenedor válido pero sin imágenes/páginas
    ARCHIVE_STATUS_UNSUPPORTED,   // No hay plugin disponible o falló su DLL
    ARCHIVE_STATUS_IO_ERROR       // No se pudo abrir el archivo en disco
} ArchiveStatus;

typedef ArchiveStatus (*ArchiveProbeFn)(const char *archive_path);


typedef const char* (*ArchiveGetExtsFn)(void);
typedef char** (*ArchiveListEntriesFn)(const char *archive_path, int *out_count);
typedef void (*ArchiveFreeListFn)(char **list, int count);
typedef uint8_t* (*ArchiveExtractMemFn)(const char *archive_path, const char *entry_name, size_t *out_size);
typedef void (*ArchiveFreeMemFn)(uint8_t *buffer);

#endif
