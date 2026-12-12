#include <SDL3/SDL.h>

#if defined(SDL_PLATFORM_LINUX) || defined(__INTELLISENSE__) || defined(__JETBRAINS_IDE__) || defined(MANGA_TEST_LINUX_EMULATION)
    #define LINUX_OS 1
#else
    #define LINUX_OS 0
#endif
