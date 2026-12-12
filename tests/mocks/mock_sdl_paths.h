#ifndef MOCK_SDL_PATHS_H
#define MOCK_SDL_PATHS_H

#include <SDL3/SDL.h>

const char* mock_SDL_GetBasePath(void);
const char* mock_SDL_GetUserFolder(SDL_Folder folder);

#undef SDL_GetBasePath
#define SDL_GetBasePath() mock_SDL_GetBasePath()

#undef SDL_GetUserFolder
#define SDL_GetUserFolder(folder) mock_SDL_GetUserFolder(folder)

#endif
