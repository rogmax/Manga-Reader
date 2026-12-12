#include "unity.h"
#include "fff.h"
#include "app/linux_integration.h"
#include <SDL3/SDL.h>
#include <stdlib.h>

DEFINE_FFF_GLOBALS;

/* Mocks para los callbacks del plugin decodificador de PNG */
FAKE_VALUE_FUNC(bool, mock_decode_png, const char *, ImageBuffer *);
FAKE_VOID_FUNC(mock_free_buffer, ImageBuffer *);

FAKE_VALUE_FUNC(const char*, mock_SDL_GetBasePath);
FAKE_VALUE_FUNC(const char*, mock_SDL_GetUserFolder, SDL_Folder);

/* Helper para simular una decodificación exitosa de un PNG 2x2 */
static uint8_t fake_pixels[2 * 2 * 4] = {255};
static bool custom_decode_success(const char *path, ImageBuffer *out) {
    (void)path;
    out->width = 2;
    out->height = 2;
    out->pitch = 2 * 4;
    out->pixels = fake_pixels;
    return true;
}

static const char *TEST_HOME = "./test_home_sim"; // "/tmp/manga_reader_test_home/";




void setUp(void) {
    RESET_FAKE(mock_decode_png);
    RESET_FAKE(mock_free_buffer);
    RESET_FAKE(mock_SDL_GetBasePath);
    RESET_FAKE(mock_SDL_GetUserFolder);
    FFF_RESET_HISTORY();

    /* Simulamos rutas controladas para el test */
    mock_SDL_GetBasePath_fake.return_val = "./build/dist/";
    mock_SDL_GetUserFolder_fake.return_val = TEST_HOME;

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_Init(SDL_INIT_VIDEO);

    SDL_CreateDirectory(TEST_HOME);
    SDL_unsetenv_unsafe("APPIMAGE");
    SDL_unsetenv_unsafe("XDG_CURRENT_DESKTOP");
}

void tearDown(void) {
    SDL_RemovePath(TEST_HOME);
    SDL_Quit();
}

/* 1. Verifica validación de parámetros nulos o búfer vacío */
void test_font_paths_invalid_args(void) {
    char buf[64];
    float pt = 0.0f;

    TEST_ASSERT_FALSE(linux_get_desktop_font_path(NULL, sizeof(buf), &pt));
    TEST_ASSERT_FALSE(linux_get_desktop_font_path(buf, 0, &pt));
    TEST_ASSERT_FALSE(linux_get_cjk_font_path(NULL, sizeof(buf)));
    TEST_ASSERT_FALSE(linux_get_cjk_font_path(buf, 0));
}

/* 2. Verifica detección de fuente de escritorio y tamaño por defecto */
void test_desktop_font_fallback_and_default_size(void) {
    char path[512] = {0};
    float pt_size = 0.0f;

    /* Forzamos un escritorio inexistente para probar el fallback a sans-serif / disco */
    SDL_setenv_unsafe("XDG_CURRENT_DESKTOP", "UnknownWM", 1);

    bool ok = linux_get_desktop_font_path(path, sizeof(path), &pt_size);
    /* Si el sistema tiene fontconfig o fuentes estándar instaladas, debe encontrar una ruta válida */
    if (ok) {
        SDL_PathInfo info;
        TEST_ASSERT_TRUE(SDL_GetPathInfo(path, &info));
        TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, pt_size);
    }
}

/* 3. Verifica generación del archivo .desktop cuando se ejecuta como AppImage */
void test_appimage_creates_desktop_entry(void) {
    const char *fake_appimage = "/tmp/MangaReader-x86_64.AppImage";
    SDL_setenv_unsafe("APPIMAGE", fake_appimage, 1);

    SDL_Window *win = SDL_CreateWindow("Test", 100, 100, 0);
    PluginManager pm = {0};

    linux_integration_init(win, &pm);

    char expected_desktop[512];
    SDL_snprintf(expected_desktop, sizeof(expected_desktop),
                 "%s/.local/share/applications/manga-reader.desktop", TEST_HOME);

    size_t sz = 0;
    char *content = (char *)SDL_LoadFile(expected_desktop, &sz);
    TEST_ASSERT_NOT_NULL_MESSAGE(content, "No se creo el archivo manga-reader.desktop");
    TEST_ASSERT_NOT_NULL(SDL_strstr(content, "Name=Manga Reader"));
    TEST_ASSERT_NOT_NULL(SDL_strstr(content, fake_appimage));

    SDL_free(content);
    SDL_DestroyWindow(win);
}

/* 4. Verifica que linux_integration_init decodifica el icono con el plugin PNG y libera memoria */
void test_init_sets_window_icon_via_plugin(void) {
    mock_decode_png_fake.custom_fake = custom_decode_success;

    PluginManager pm = {0};
    pm.items[0].handle = (SDL_SharedObject *)0x1234; /* Simula handle cargado */
    SDL_strlcpy(pm.items[0].extensions, "jpg,png,webp", sizeof(pm.items[0].extensions));
    pm.items[0].decode = mock_decode_png;
    pm.items[0].free_buffer = mock_free_buffer;
    pm.count = 1;

    SDL_Window *win = SDL_CreateWindow("Test", 100, 100, 0);
    linux_integration_init(win, &pm);

    TEST_ASSERT_EQUAL_INT(1, mock_decode_png_fake.call_count);
    TEST_ASSERT_EQUAL_INT(1, mock_free_buffer_fake.call_count);

    SDL_DestroyWindow(win);
}

void test_cjk_font_path_returns_true_when_found(void) {
    char path[512] = {0};
    bool ok = linux_get_cjk_font_path(path, sizeof(path));

    if (ok) {
        SDL_PathInfo info;
        TEST_ASSERT_NOT_EQUAL_INT(0, path[0]);
        TEST_ASSERT_TRUE(SDL_GetPathInfo(path, &info));
    } else {
        TEST_ASSERT_EQUAL_INT(0, path[0]);
    }
}


int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_font_paths_invalid_args);
    RUN_TEST(test_desktop_font_fallback_and_default_size);
    RUN_TEST(test_appimage_creates_desktop_entry);
    RUN_TEST(test_init_sets_window_icon_via_plugin);
    RUN_TEST(test_cjk_font_path_returns_true_when_found);
    return UNITY_END();
}
