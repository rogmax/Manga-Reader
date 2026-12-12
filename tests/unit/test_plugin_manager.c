#include "unity.h"
#include "fff.h"
#include "core/plugin_manager.h"
#include <SDL3/SDL.h>

DEFINE_FFF_GLOBALS;

FAKE_VALUE_FUNC(bool, mock_decode, const char *, ImageBuffer *);
FAKE_VOID_FUNC(mock_free, ImageBuffer *);

static uint8_t fake_rgba[4 * 4 * 4] = {0xFF};
static bool fake_decode_4x4(const char *path, ImageBuffer *out) {
    (void)path;
    out->width = 4;
    out->height = 4;
    out->pitch = 4 * 4;
    out->pixels = fake_rgba;
    return true;
}

static SDL_Surface *sw_surface = NULL;
static SDL_Renderer *sw_renderer = NULL;

void setUp(void) {
    RESET_FAKE(mock_decode);
    RESET_FAKE(mock_free);
    FFF_RESET_HISTORY();

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_Init(SDL_INIT_VIDEO);

    sw_surface = SDL_CreateSurface(64, 64, SDL_PIXELFORMAT_RGBA32);
    sw_renderer = SDL_CreateSoftwareRenderer(sw_surface);
}

void tearDown(void) {
    if (sw_renderer) SDL_DestroyRenderer(sw_renderer);
    if (sw_surface) SDL_DestroySurface(sw_surface);
    sw_renderer = NULL;
    sw_surface = NULL;
    SDL_Quit();
}

/* 1. Prueba extracción de nombres de archivo en rutas Unix, Windows y UTF-8 */
void test_path_get_filename(void) {
    TEST_ASSERT_EQUAL_STRING("", path_get_filename(NULL));
    TEST_ASSERT_EQUAL_STRING("page_01.jpg", path_get_filename("/home/user/manga/page_01.jpg"));
    TEST_ASSERT_EQUAL_STRING("page_02.png", path_get_filename("C:\\Users\\Manga\\page_02.png"));
    TEST_ASSERT_EQUAL_STRING("第01話.webp", path_get_filename("/manga/進撃の巨人/第01話.webp"));
}

/* 2. Prueba detección de extensión soportada (insensible a mayúsculas) */
void test_supports_file_extensions(void) {
    PluginManager pm = {0};
    SDL_strlcpy(pm.items[0].extensions, "jpg,jpeg,png", sizeof(pm.items[0].extensions));
    SDL_strlcpy(pm.items[1].extensions, "webp,avif", sizeof(pm.items[1].extensions));
    pm.count = 2;

    TEST_ASSERT_TRUE(plugin_manager_supports_file(&pm, "volumen1/001.JPG"));
    TEST_ASSERT_TRUE(plugin_manager_supports_file(&pm, "volumen1/002.WebP"));
    TEST_ASSERT_FALSE(plugin_manager_supports_file(&pm, "volumen1/notas.txt"));
    TEST_ASSERT_FALSE(plugin_manager_supports_file(&pm, "archivo_sin_extension"));
    TEST_ASSERT_FALSE(plugin_manager_supports_file(NULL, "001.jpg"));
}

/* 3. Prueba detección de Magic Bytes para los 8 formatos soportados */
void test_detect_magic_ext_formats(void) {
    const uint8_t png_sig[12]  = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 0};
    const uint8_t jpg_sig[12]  = {0xFF, 0xD8, 0xFF, 0xE0, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t webp_sig[12] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'E', 'B', 'P'};
    const uint8_t gif_sig[12]  = {'G', 'I', 'F', '8', '9', 'a', 0, 0, 0, 0, 0, 0};
    const uint8_t bmp_sig[12]  = {'B', 'M', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t tiff_sig[12] = {'I', 'I', 0x2A, 0x00, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t jxl_sig[12]  = {0xFF, 0x0A, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint8_t avif_sig[12] = {0, 0, 0, 0x20, 'f', 't', 'y', 'p', 'a', 'v', 'i', 'f'};
    const uint8_t junk_sig[12] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0, 0, 0, 0};

    TEST_ASSERT_EQUAL_STRING("png",  plugin_manager_detect_magic_ext(png_sig, sizeof(png_sig)));
    TEST_ASSERT_EQUAL_STRING("jpg",  plugin_manager_detect_magic_ext(jpg_sig, sizeof(jpg_sig)));
    TEST_ASSERT_EQUAL_STRING("webp", plugin_manager_detect_magic_ext(webp_sig, sizeof(webp_sig)));
    TEST_ASSERT_EQUAL_STRING("gif",  plugin_manager_detect_magic_ext(gif_sig, sizeof(gif_sig)));
    TEST_ASSERT_EQUAL_STRING("bmp",  plugin_manager_detect_magic_ext(bmp_sig, sizeof(bmp_sig)));
    TEST_ASSERT_EQUAL_STRING("tiff", plugin_manager_detect_magic_ext(tiff_sig, sizeof(tiff_sig)));
    TEST_ASSERT_EQUAL_STRING("jxl",  plugin_manager_detect_magic_ext(jxl_sig, sizeof(jxl_sig)));
    TEST_ASSERT_EQUAL_STRING("avif", plugin_manager_detect_magic_ext(avif_sig, sizeof(avif_sig)));

    TEST_ASSERT_NULL(plugin_manager_detect_magic_ext(junk_sig, sizeof(junk_sig)));
    TEST_ASSERT_NULL(plugin_manager_detect_magic_ext(png_sig, 5)); /* Buffer muy corto */
    TEST_ASSERT_NULL(plugin_manager_detect_magic_ext(NULL, 12));
}

/* 4. Prueba pipeline completo en memoria (fallback a archivo temporal + creación de SDL_Texture + free_buffer) */
void test_load_texture_from_memory_pipeline(void) {
    mock_decode_fake.custom_fake = fake_decode_4x4;

    PluginManager pm = {0};
    pm.items[0].handle = NULL; /* Fuerza el flujo de archivo temporal universal */
    SDL_strlcpy(pm.items[0].extensions, "png", sizeof(pm.items[0].extensions));
    pm.items[0].decode = mock_decode;
    pm.items[0].free_buffer = mock_free;
    pm.count = 1;

    const uint8_t dummy_data[] = {1, 2, 3, 4};
    int w = 0, h = 0;

    SDL_Texture *tex = plugin_manager_load_texture_from_memory(
        &pm, sw_renderer, "tomo_01/página_日本語.png", dummy_data, sizeof(dummy_data), &w, &h
    );

    TEST_ASSERT_NOT_NULL(tex);
    TEST_ASSERT_EQUAL_INT(4, w);
    TEST_ASSERT_EQUAL_INT(4, h);
    TEST_ASSERT_EQUAL_INT(1, mock_decode_fake.call_count);
    TEST_ASSERT_EQUAL_INT(1, mock_free_fake.call_count);

    SDL_DestroyTexture(tex);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_path_get_filename);
    RUN_TEST(test_supports_file_extensions);
    RUN_TEST(test_detect_magic_ext_formats);
    RUN_TEST(test_load_texture_from_memory_pipeline);
    return UNITY_END();
}
