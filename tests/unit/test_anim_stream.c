// tests/unit/test_anim_stream.c
#include "unity.h"
#include "fff.h"
#include "anim_stream.h"
#include <SDL3/SDL.h>
#include <string.h>

DEFINE_FFF_GLOBALS;

// Fakes de los callbacks que implementaría cualquier plugin
FAKE_VALUE_FUNC(const char*, mock_SDL_GetBasePath);
FAKE_VALUE_FUNC(bool, fake_next_frame, void *, uint8_t *, int, int *);
FAKE_VOID_FUNC(fake_reset, void *);
FAKE_VOID_FUNC(fake_destroy, void *);

static int g_sim_frame = 0;

// Comportamiento simulado de un decoder de 2 frames (frame 0 = rojo 100ms, frame 1 = azul 200ms)
static bool custom_next_frame(void *ctx, uint8_t *out_rgba, int pitch, int *out_delay_ms) {
    (void)ctx;
    if (g_sim_frame == 0) {
        out_rgba[0] = 255; out_rgba[1] = 0; out_rgba[2] = 0; out_rgba[3] = 255;
        *out_delay_ms = 100;
        g_sim_frame++;
        return true;
    } else if (g_sim_frame == 1) {
        out_rgba[0] = 0; out_rgba[1] = 0; out_rgba[2] = 255; out_rgba[3] = 255;
        *out_delay_ms = 200;
        g_sim_frame++;
        return true;
    }
    return false; // Fin de animación
}

static void custom_reset(void *ctx) {
    (void)ctx;
    g_sim_frame = 0;
}

static SDL_SharedObject *g_stream_so = NULL;
static const AnimStreamAPI *g_api = NULL;

void setUp(void) {
    RESET_FAKE(fake_next_frame);
    RESET_FAKE(fake_reset);
    RESET_FAKE(fake_destroy);
    RESET_FAKE(mock_SDL_GetBasePath);
    FFF_RESET_HISTORY();

    g_sim_frame = 0;
    fake_next_frame_fake.custom_fake = custom_next_frame;
    fake_reset_fake.custom_fake = custom_reset;
    mock_SDL_GetBasePath_fake.return_val = TEST_PLUGINS_BASE_DIR;
}

void tearDown(void) {}

void test_anim_stream_lifecycle_and_infinite_loop(void) {
    TEST_ASSERT_NOT_NULL_MESSAGE(g_api, "No se pudo cargar anim_stream");

    int dummy_ctx = 42;
    AnimDecoderCallbacks cbs = {
        .decoder_ctx = &dummy_ctx,
        .next_frame  = fake_next_frame,
        .reset       = fake_reset,
        .destroy     = fake_destroy
    };

    AnimStreamPlayer *player = g_api->create(2, 2, cbs);
    TEST_ASSERT_NOT_NULL(player);
    TEST_ASSERT_EQUAL_UINT(1, fake_next_frame_fake.call_count); // Precargó frame 0

    int w = 0, h = 0;
    g_api->get_size(player, &w, &h);
    TEST_ASSERT_EQUAL_INT(2, w);
    TEST_ASSERT_EQUAL_INT(2, h);

    // 1. delta_ms = 0 devuelve el frame 0 (rojo) sin avanzar
    ImageBuffer frame = {0};
    TEST_ASSERT_TRUE(g_api->update(player, 0, &frame));
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[0]);

    // 2. Avanzar 50ms (< 100ms): no debe cambiar de fotograma
    TEST_ASSERT_FALSE(g_api->update(player, 50, &frame));
    TEST_ASSERT_EQUAL_UINT(1, fake_next_frame_fake.call_count);

    // 3. Avanzar otros 60ms (total 110ms >= 100ms): cambia a frame 1 (azul)
    TEST_ASSERT_TRUE(g_api->update(player, 60, &frame));
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[2]);
    TEST_ASSERT_EQUAL_UINT(2, fake_next_frame_fake.call_count);

    // 4. Avanzar 200ms: llega al final, dispara reset() y vuelve al frame 0 (rojo)
    TEST_ASSERT_TRUE(g_api->update(player, 200, &frame));
    TEST_ASSERT_EQUAL_UINT(1, fake_reset_fake.call_count);
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[0]);

    // 5. Destruir libera el contexto del decoder
    g_api->destroy(player);
    TEST_ASSERT_EQUAL_UINT(1, fake_destroy_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_ctx, fake_destroy_fake.arg0_val);
}

void test_anim_stream_rejects_invalid_dimensions(void) {
    int dummy_ctx=99;
    AnimDecoderCallbacks cbs = {
        .decoder_ctx = &dummy_ctx,
        .next_frame  = fake_next_frame,
        .reset       = fake_reset,
        .destroy     = fake_destroy
    };

    TEST_ASSERT_NULL(g_api->create(0, 10, cbs));
    TEST_ASSERT_EQUAL_UINT(1, fake_destroy_fake.call_count);
    TEST_ASSERT_EQUAL_PTR(&dummy_ctx,fake_destroy_fake.arg0_val);
}

int main(void) {
    SDL_Init(SDL_INIT_VIDEO);

#if defined(_WIN32)
    const char *path = TEST_PLUGINS_BASE_DIR "plugins/anim_stream.dll";
#else
    const char *path = TEST_PLUGINS_BASE_DIR "plugins/anim_stream.so";
#endif

    g_stream_so = SDL_LoadObject(path);
    if (g_stream_so) {
        GetAnimStreamAPIFn get_api = (GetAnimStreamAPIFn)SDL_LoadFunction(g_stream_so, "anim_stream_get_api");
        if (get_api) g_api = get_api();
    }

    UNITY_BEGIN();
    RUN_TEST(test_anim_stream_lifecycle_and_infinite_loop);
    RUN_TEST(test_anim_stream_rejects_invalid_dimensions);
    int res = UNITY_END();

    if (g_stream_so) SDL_UnloadObject(g_stream_so);
    SDL_Quit();
    return res;
}
