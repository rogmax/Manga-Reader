#ifndef LINUX_INTEGRATION_H
#define LINUX_INTEGRATION_H

#include <SDL3/SDL.h>
#include "core/plugin_manager.h"
#include "platform.h"


#ifdef LINUX_OS

void linux_integration_init(SDL_Window *window, PluginManager *pm);
bool linux_get_desktop_font_path(char *out_path, size_t out_size, float *out_pt_size);
bool linux_get_cjk_font_path(char *out_path, size_t out_size);

#else
static inline void linux_integration_init(SDL_Window *window, PluginManager *pm) {
    (void)window;
    (void)pm;
}
static inline bool linux_get_desktop_font_path(char *out_path, size_t out_size, float *out_pt_size) {
    (void)out_path; (void)out_size; (void)out_pt_size;
    return false;
}
static inline bool linux_get_cjk_font_path(char *out_path, size_t out_size) {
    (void)out_path; (void)out_size;
    return false;
}
#endif

#endif /* LINUX_INTEGRATION_H */
