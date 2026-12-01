#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdbool.h>
#include "ui/browser_overlay.h"

typedef struct {
    bool manga_mode;
    bool double_page;
    bool cascade_mode;
    bool night_mode;
    char last_path[BROWSER_MAX_PATH];
    int last_page;
    bool was_in_library;
} AppConfig;

void app_config_set_defaults(AppConfig *cfg);
bool app_config_load(AppConfig *cfg);
bool app_config_save(const AppConfig *cfg);

// Busca una imagen de respaldo en assets/ (ignorando folder.png y up.png)
bool app_config_find_fallback_asset(char *out_path, size_t max_len);

#endif
