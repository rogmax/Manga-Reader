#ifndef UI_THEME_H
#define UI_THEME_H

#include <SDL3/SDL.h>

// =========================================================================
// DIMENSIONES DE LA ESTANTERÍA / BIBLIOTECA (library_grid)
// =========================================================================
#define UI_GRID_CARD_W              190.0f
#define UI_GRID_CARD_H              334.0f
#define UI_GRID_CARD_GAP            20.0f
#define UI_GRID_CARD_PADDING        10.0f
#define UI_GRID_LABEL_AREA_H        84.0f   // Espacio inferior reservado para hasta 3 líneas
#define UI_GRID_LABEL_TOP_OFFSET    62.0f   // Distancia desde el borde inferior de la tarjeta al texto
#define UI_GRID_LABEL_LINE_H        20.0f   // Interlineado por renglón
#define UI_GRID_LABEL_MAX_LINES     3

#define UI_GRID_HEADER_H            58.0f
#define UI_GRID_HEADER_PAD_X        18.0f
#define UI_GRID_HEADER_TITLE_Y      6.0f
#define UI_GRID_HEADER_HINT_Y       32.0f

#define UI_GRID_ICON_MAX_DIM        110.0f
#define UI_GRID_BADGE_W             48.0f
#define UI_GRID_BADGE_H             20.0f
#define UI_GRID_BADGE_OFFSET        4.0f
#define UI_GRID_SCROLL_STEP         90.0f

// Miniaturas en segundo plano

#define UI_THUMB_MAX_W              240
#define UI_THUMB_MAX_H              340
#define UI_THUMB_CACHE_MAX          256

// =========================================================================
// TIPOGRAFÍA Y CACHÉ DE TEXTO (text_renderer)
// =========================================================================
#define UI_FONT_SIZE_SMALL          14.0f
#define UI_FONT_SIZE_NORMAL         16.0f
#define UI_FONT_SIZE_TITLE          20.0f
#define UI_TEXT_CACHE_MAX           256

// =========================================================================
// PALETA DE COLORES DE LA INTERFAZ (RGBA)
// =========================================================================
static const SDL_Color UI_COL_BG_OVERLAY      = {  18,  20,  26, 248 };
static const SDL_Color UI_COL_HEADER_BG       = {  26,  29,  38, 255 };
static const SDL_Color UI_COL_CARD_BG         = {  30,  33,  42, 255 };
static const SDL_Color UI_COL_CARD_SELECTED   = {  46,  62,  94, 255 };
static const SDL_Color UI_COL_CARD_BORDER     = { 100, 160, 255, 255 };
static const SDL_Color UI_COL_COVER_BOX       = {  20,  22,  28, 255 };
static const SDL_Color UI_COL_BADGE_BG        = {  15,  18,  24, 220 };

static const SDL_Color UI_COL_TEXT_TITLE      = { 240, 245, 255, 255 };
static const SDL_Color UI_COL_TEXT_NORMAL     = { 225, 230, 240, 255 };
static const SDL_Color UI_COL_TEXT_SELECTED   = { 255, 255, 255, 255 };
static const SDL_Color UI_COL_TEXT_MUTED      = { 140, 155, 185, 255 };
static const SDL_Color UI_COL_TEXT_HINT       = { 155, 170, 200, 255 };
static const SDL_Color UI_COL_TEXT_BADGE      = { 150, 225, 180, 255 };
static const SDL_Color UI_COL_TEXT_UP         = { 255, 210, 120, 255 };

// =========================================================================
// VIEWPORT Y NAVEGACIÓN DEL LECTOR (viewport)
// =========================================================================
#define UI_VIEWPORT_MIN_ZOOM        0.25f
#define UI_VIEWPORT_MAX_ZOOM        8.0f
#define UI_VIEWPORT_ZOOM_STEP       1.15f
#define UI_VIEWPORT_WHEEL_PAN_STEP  80.0f
#define UI_VIEWPORT_KEY_PAN_STEP    60.0f
#define UI_VIEWPORT_TOP_ANCHOR_PAN  1000000.0f

// Fallbacks sin ícono en la biblioteca
#define UI_GRID_FALLBACK_UP_X       48.0f
#define UI_GRID_FALLBACK_LOAD_X     42.0f
#define UI_GRID_FALLBACK_TEXT_Y     0.45f
#define UI_GRID_BADGE_TEXT_PAD_X    6.0f
#define UI_GRID_BADGE_TEXT_PAD_Y    2.0f

// =========================================================================
// MODO CASCADA / WEBTOON (cascade_renderer)
// =========================================================================
#define UI_CASCADE_PAGE_GAP         10.0f   // Separación vertical entre páginas
#define UI_CASCADE_SCROLL_STEP      110.0f  // Velocidad de rueda del ratón
#define UI_CASCADE_KEY_STEP         80.0f   // Velocidad de flechas Arriba/Abajo
#define UI_CASCADE_CACHE_SLOTS      6       // Texturas activas simultáneamente en GPU


#endif // UI_THEME_H
