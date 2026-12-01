#include "archive_plugin.h"
#include <archive.h>
#include <archive_entry.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #include <windows.h>

    static int open_archive_utf8(struct archive *a, const char *utf8_path, size_t block_size) {
        int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, NULL, 0);
        if (wlen <= 0) return ARCHIVE_FATAL;

        wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
        if (!wpath) return ARCHIVE_FATAL;

        MultiByteToWideChar(CP_UTF8, 0, utf8_path, -1, wpath, wlen);
        int res = archive_read_open_filename_w(a, wpath, block_size);
        free(wpath);
        return res;
    }
#else
    static int open_archive_utf8(struct archive *a, const char *utf8_path, size_t block_size) {
        return archive_read_open_filename(a, utf8_path, block_size);
    }
#endif

// Obtiene siempre la ruta interna convertida a UTF-8 válido (soporta Kanjis, Chino, Shift-JIS, etc.)
static char* get_entry_utf8_name(struct archive_entry *entry) {
#if defined(_WIN32)
    const wchar_t *wname = archive_entry_pathname_w(entry);
    if (wname && wname[0] != L'\0') {
        int utf8_len = WideCharToMultiByte(CP_UTF8, 0, wname, -1, NULL, 0, NULL, NULL);
        if (utf8_len > 0) {
            char *utf8_str = (char *)malloc((size_t)utf8_len);
            if (utf8_str) {
                WideCharToMultiByte(CP_UTF8, 0, wname, -1, utf8_str, utf8_len, NULL, NULL);
                return utf8_str;
            }
        }
    }
#endif
    const char *name = archive_entry_pathname_utf8(entry);
    if (!name) name = archive_entry_pathname(entry);
    if (!name) return NULL;

    size_t len = strlen(name) + 1;
    char *copy = (char *)malloc(len);
    if (copy) memcpy(copy, name, len);
    return copy;
}

PLUGIN_EXPORT const char* archive_plugin_get_extensions(void) {
    return "cbz,zip,cbr,rar,cb7,7z";
}

PLUGIN_EXPORT char** archive_plugin_list_entries(const char *archive_path, int *out_count) {
    if (out_count) *out_count = 0;
    if (!archive_path) return NULL;

    struct archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    archive_read_set_options(a, "hdrcharset=UTF-8");

    if (open_archive_utf8(a, archive_path, 16384) != ARCHIVE_OK) {
        archive_read_free(a);
        return NULL;
    }

    int capacity = 64;
    int count = 0;
    char **list = (char **)malloc((size_t)capacity * sizeof(char *));
    if (!list) {
        archive_read_free(a);
        return NULL;
    }

    struct archive_entry *entry;
    while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        if (archive_entry_filetype(entry) == AE_IFREG) {
            char *utf8_name = get_entry_utf8_name(entry);
            if (utf8_name) {
                if (count >= capacity) {
                    capacity *= 2;
                    char **resized = (char **)realloc(list, (size_t)capacity * sizeof(char *));
                    if (!resized) {
                        free(utf8_name);
                        break;
                    }
                    list = resized;
                }
                list[count++] = utf8_name;
            }
        }
        archive_read_data_skip(a);
    }

    archive_read_free(a);
    if (out_count) *out_count = count;
    return list;
}

PLUGIN_EXPORT void archive_plugin_free_list(char **list, int count) {
    if (!list) return;
    for (int i = 0; i < count; i++) {
        free(list[i]);
    }
    free(list);
}

PLUGIN_EXPORT uint8_t* archive_plugin_extract_memory(
    const char *archive_path,
    const char *entry_name,
    size_t *out_size
) {
    if (out_size) *out_size = 0;
    if (!archive_path || !entry_name) return NULL;

    struct archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);
    archive_read_set_options(a, "hdrcharset=UTF-8");

    if (open_archive_utf8(a, archive_path, 16384) != ARCHIVE_OK) {
        archive_read_free(a);
        return NULL;
    }

    uint8_t *buffer = NULL;
    struct archive_entry *entry;

    while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        char *utf8_name = get_entry_utf8_name(entry);
        bool match = (utf8_name && strcmp(utf8_name, entry_name) == 0);
        free(utf8_name);

        if (match) {
            int64_t entry_size = archive_entry_size(entry);
            if (entry_size > 0) {
                buffer = (uint8_t *)malloc((size_t)entry_size);
                if (buffer) {
                    la_ssize_t read_bytes = archive_read_data(a, buffer, (size_t)entry_size);
                    if (read_bytes == entry_size) {
                        if (out_size) *out_size = (size_t)entry_size;
                    } else {
                        free(buffer);
                        buffer = NULL;
                    }
                }
            }
            break;
        }
        archive_read_data_skip(a);
    }

    archive_read_free(a);
    return buffer;
}

PLUGIN_EXPORT void archive_plugin_free_memory(uint8_t *buffer) {
    free(buffer);
}
