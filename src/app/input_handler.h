#ifndef INPUT_HANDLER_H
#define INPUT_HANDLER_H

#include <SDL3/SDL.h>
#include "app/app_controller.h"

// Procesa todos los eventos de teclado, ratón y arrastrar/soltar archivos
void input_handle_event(AppController *app, const SDL_Event *event);

#endif
