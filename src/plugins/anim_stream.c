// src/plugins/anim_stream.c
#include "anim_stream.h"
#include <stdlib.h>
#include <string.h>

struct AnimStreamPlayer {
    int width;
    int height;
    AnimDecoderCallbacks cbs;
    ImageBuffer frame;
    int current_delay_ms;
    uint32_t elapsed_ms;
};

static AnimStreamPlayer* stream_create(int width, int height, AnimDecoderCallbacks callbacks) {
    if (width <= 0 || height <= 0 || !callbacks.next_frame || !callbacks.destroy) {
        if (callbacks.destroy && callbacks.decoder_ctx) callbacks.destroy(callbacks.decoder_ctx);
        return NULL;
    }

    AnimStreamPlayer *p = (AnimStreamPlayer *)calloc(1, sizeof(AnimStreamPlayer));
    if (!p) {
        callbacks.destroy(callbacks.decoder_ctx);
        return NULL;
    }

    p->width = width;
    p->height = height;
    p->cbs = callbacks;
    p->frame.width = width;
    p->frame.height = height;
    p->frame.pitch = width * 4;
    p->frame.pixels = (uint8_t *)malloc((size_t)height * (size_t)p->frame.pitch);

    if (!p->frame.pixels || !p->cbs.next_frame(p->cbs.decoder_ctx, p->frame.pixels, p->frame.pitch, &p->current_delay_ms)) {
        free(p->frame.pixels);
        p->cbs.destroy(p->cbs.decoder_ctx);
        free(p);
        return NULL;
    }
    if (p->current_delay_ms <= 0) p->current_delay_ms = 100;
    return p;
}

static bool stream_update(AnimStreamPlayer *p, uint32_t delta_ms, ImageBuffer *out_frame) {
    if (!p || !out_frame) return false;

    if (delta_ms == 0) {
        *out_frame = p->frame;
        return true;
    }

    p->elapsed_ms += delta_ms;
    if (p->elapsed_ms < (uint32_t)p->current_delay_ms) {
        return false;
    }

    p->elapsed_ms %= (uint32_t)p->current_delay_ms;

    if (!p->cbs.next_frame(p->cbs.decoder_ctx, p->frame.pixels, p->frame.pitch, &p->current_delay_ms)) {
        if (p->cbs.reset) {
            p->cbs.reset(p->cbs.decoder_ctx);
            if (!p->cbs.next_frame(p->cbs.decoder_ctx, p->frame.pixels, p->frame.pitch, &p->current_delay_ms)) {
                return false;
            }
        } else {
            return false;
        }
    }

    if (p->current_delay_ms <= 0) p->current_delay_ms = 100;
    *out_frame = p->frame;
    return true;
}

static void stream_get_size(const AnimStreamPlayer *p, int *out_w, int *out_h) {
    if (!p) return;
    if (out_w) *out_w = p->width;
    if (out_h) *out_h = p->height;
}

static void stream_destroy(AnimStreamPlayer *p) {
    if (!p) return;
    if (p->cbs.destroy) p->cbs.destroy(p->cbs.decoder_ctx);
    free(p->frame.pixels);
    free(p);
}

static const AnimStreamAPI g_api = {
    .create   = stream_create,
    .update   = stream_update,
    .get_size = stream_get_size,
    .destroy  = stream_destroy
};

PLUGIN_EXPORT const AnimStreamAPI* anim_stream_get_api(void) {
    return &g_api;
}

