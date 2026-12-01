#ifndef APP_PATHS_H
#define APP_PATHS_H

#include <SDL3/SDL.h>
#include "include/app_paths.h"
#include <stddef.h>

/* Ruta de recursos de solo lectura (assets/, plugins/)
 * Funciona igual en Windows, Linux normal y dentro de un AppImage. */
static inline const char *app_get_resource_path(void) {
    const char *base =  SDL_GetBasePath();
    return base ? base : "./";
}

/* Ruta escribible para datos de usuario (config.json, TempCache/)
 * - En Windows y Linux normal: devuelve la carpeta del ejecutable.
 * - En Linux AppImage: devuelve la carpeta donde esta el .AppImage (ej. pendrive). */
static inline const char *app_get_data_path(void) {
#ifdef __linux__
    static char appimage_dir[4096] = {0};
    if (appimage_dir != '\0') {
        return appimage_dir;
    }

    const char *appimage_env = SDL_getenv("APPIMAGE");
    if (appimage_env && appimage_env != '\0') {
        SDL_strlcpy(appimage_dir, appimage_env, sizeof(appimage_dir));
        char *last_slash = SDL_strrchr(appimage_dir, '/');
        if (last_slash) {
            *(last_slash + 1) = '\0';
            return appimage_dir;
        }
    }
#endif
    return app_get_resource_path();
}

#endif /* APP_PATHS_H */
