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

typedef const char* (*ArchiveGetExtsFn)(void);
typedef char** (*ArchiveListEntriesFn)(const char *archive_path, int *out_count);
typedef void (*ArchiveFreeListFn)(char **list, int count);
typedef uint8_t* (*ArchiveExtractMemFn)(const char *archive_path, const char *entry_name, size_t *out_size);
typedef void (*ArchiveFreeMemFn)(uint8_t *buffer);

#endif
