#ifndef LINUX_INTEGRATION_H
#define LINUX_INTEGRATION_H

#include <SDL3/SDL.h>
#include "core/plugin_manager.h"

#ifdef __linux__
void linux_integration_init(SDL_Window *window, PluginManager *pm);
#else
static inline void linux_integration_init(SDL_Window *window, PluginManager *pm) {
    (void)window;
    (void)pm;
}
#endif

#endif /* LINUX_INTEGRATION_H */
