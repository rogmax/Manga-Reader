// include/anim_stream.h
#pragma once
#include "image_plugin.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct AnimStreamPlayer AnimStreamPlayer;

typedef struct {
    void *decoder_ctx;
    bool (*next_frame)(void *decoder_ctx, uint8_t *out_rgba, int pitch, int *out_delay_ms);
    void (*reset)(void *decoder_ctx);
    void (*destroy)(void *decoder_ctx);
} AnimDecoderCallbacks;

// Tabla de funciones exportada por plugins/anim_stream.dll (.so)
typedef struct {
    AnimStreamPlayer* (*create)(int width, int height, AnimDecoderCallbacks callbacks);
    bool (*update)(AnimStreamPlayer *player, uint32_t delta_ms, ImageBuffer *out_frame);
    void (*get_size)(const AnimStreamPlayer *player, int *out_w, int *out_h);
    void (*destroy)(AnimStreamPlayer *player);
} AnimStreamAPI;

// Símbolo único que exporta anim_stream
typedef const AnimStreamAPI* (*GetAnimStreamAPIFn)(void);

// Símbolo opcional que exportan los decoders (webp, gif, etc.)
// Recibe `api` desde la app: si `api == NULL` o la imagen es estática, retorna NULL.
typedef AnimStreamPlayer* (*PluginOpenStreamFn)(const AnimStreamAPI *api, const uint8_t *data, size_t size);

