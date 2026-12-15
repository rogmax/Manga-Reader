#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include "app/app_controller.h"
#include "app/input_handler.h"


int main(int argc, char *argv[]) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error iniciando SDL3: %s", SDL_GetError());
        return 1;
    }

    AppController app;
    if (!app_init(&app)) {
        SDL_Quit();
        return 1;
    }

    if (argc > 1) {
        app_open_path(&app, argv[1]);
    }else {
        app_restore_last_session(&app);
    }

    SDL_Event event;
    while (app.running) {
        while (SDL_PollEvent(&event)) {
            input_handle_event(&app, &event);
        }
        app_render(&app);
        SDL_Delay(16);
    }

    app_destroy(&app);
    SDL_Quit();
    return 0;
}
