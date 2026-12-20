#include <stdio.h>
#include <SDL3/SDL.h>
#include "platform.h"

static bool ejecutar_comando(const char * const *args) ;

bool crear_acceso_directo_sdl3(const char *nombre, const char *ejecutable);

bool CreateDesktopLinks(char *current_app_path);