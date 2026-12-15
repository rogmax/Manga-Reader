#ifndef VIEWPORT_H
#define VIEWPORT_H

#include <SDL3/SDL.h>
#include <stdbool.h>

typedef enum {
    FIT_CONTAIN,    // Ajusta toda la página dentro de la ventana (por defecto)
    FIT_HEIGHT,     // Ajusta toda la página dentro de la ventana (por defecto)
    FIT_WIDTH       // Ajusta al ancho de la ventana (ideal para pantalla completa y webtoon)
} FitMode;

typedef struct {
    FitMode mode;
    float zoom;         // Multiplicador de zoom manual (1.0 = sin zoom extra)
    float pan_x;        // Desplazamiento horizontal en píxeles
    float pan_y;        // Desplazamiento vertical en píxeles
    bool is_dragging;   // Estado del arrastre con clic izquierdo
    bool is_fullscreen; // Estado de pantalla completa sin bordes
} Viewport;

// Inicializa el viewport con valores por defecto
void viewport_init(Viewport *vp);

// Reinicia zoom y posición (llamar al cambiar de página)
void viewport_reset(Viewport *vp);

// Alterna entre ventana normal y pantalla completa tipo ventana (Borderless Desktop)
// Al entrar en pantalla completa activa FIT_WIDTH; al salir vuelve a FIT_CONTAIN
void viewport_toggle_fullscreen(Viewport *vp, SDL_Window *window);

// Procesa eventos de ratón (rueda para zoom, clic para arrastrar) y teclas (scroll vertical)
void viewport_handle_event(Viewport *vp, const SDL_Event *event, SDL_Window *window, int img_w, int img_h);

// Sale del modo fullscream
void viewport_exit_fullscreen(Viewport *vp, SDL_Window *window);

// Calcula el rectángulo final de dibujo en pantalla aplicando escala, zoom y límites
SDL_FRect viewport_compute_dest_rect(const Viewport *vp, int win_w, int win_h, int img_w, int img_h);

#endif
