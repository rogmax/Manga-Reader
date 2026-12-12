#include <stdio.h>
#include <unistd.h>

#include "unity.h"
#include "core/plugin_manager.h"
#include "fff.h"
#include <SDL3/SDL.h>

DEFINE_FFF_GLOBALS;
/* Creamos un fake normal con fff */
FAKE_VALUE_FUNC(const char*, mock_SDL_GetBasePath);

void setUp(void) {
    RESET_FAKE(mock_SDL_GetBasePath);

    mock_SDL_GetBasePath_fake.return_val = TEST_PLUGINS_BASE_DIR; 

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_Init(SDL_INIT_VIDEO);
}

void tearDown(void) {
    SDL_Quit();
}

/* Verifica que plugin_manager_init cargue los decodificadores reales desde plugins/ */
void test_real_plugins_load_and_unload_cleanly(void) {
    PluginManager pm = {0};
    plugin_manager_init(&pm);

     /* Verificar que se llamó a SDL_GetBasePath */
    TEST_ASSERT_EQUAL_INT(1, mock_SDL_GetBasePath_fake.call_count);
    printf("ruta pasada por mock:%s \n",mock_SDL_GetBasePath());

    /* Debe cargar al menos 1 decodificador compilado en build/plugins/ */
    TEST_ASSERT_GREATER_THAN_INT_MESSAGE(
        0, pm.count,
        "No se cargo ningun plugin desde plugins/. Verifica que los decoders esten compilados."
    );

    for (int i = 0; i < pm.count; i++) {
        TEST_ASSERT_NOT_NULL(pm.items[i].handle);
        TEST_ASSERT_NOT_NULL(pm.items[i].decode);
        TEST_ASSERT_NOT_NULL(pm.items[i].free_buffer);
        TEST_ASSERT_NOT_EQUAL_INT(0, pm.items[i].extensions[0]);
    }

    plugin_manager_destroy(&pm);
    TEST_ASSERT_EQUAL_INT(0, pm.count);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_real_plugins_load_and_unload_cleanly);
    return UNITY_END();
}
