# 1. Descarga Unity y fff en C nativo (solo al configurar, sin Ruby/Python)
include(FetchContent)
FetchContent_Declare(unity GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git GIT_TAG v2.7.0)
FetchContent_Declare(fff   GIT_REPOSITORY https://github.com/meekrosoft/fff.git GIT_TAG v1.1)
FetchContent_MakeAvailable(unity fff)

#------------------------------------------------------------------------------------------------#
#  Correr un test:   ctest --test-dir build-release -R unit_linux_integration --output-on-failure #
#  Correr por grupo: ctest --test-dir build-release -L unit --output-on-failure                  #
#------------------------------------------------------------------------------------------------#



# 2. Función auxiliar para registrar tests fácilmente
# Uso: add_manga_test(nombre_ejecutable etiqueta archivo_test.c [archivos_src.c ...] [LIBS ...])
function(add_manga_test TEST_NAME TEST_LABEL)

    cmake_parse_arguments(ARG "" "" "SOURCES;LIBS" ${ARGN})

    add_executable(${TEST_NAME} ${ARG_SOURCES})
    set_target_properties(${TEST_NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    target_compile_features(${TEST_NAME} PRIVATE c_std_17)
    target_include_directories(${TEST_NAME} PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
        ${fff_SOURCE_DIR}
    )
    target_link_libraries(${TEST_NAME} PRIVATE unity ${ARG_LIBS})

    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    set_tests_properties(${TEST_NAME} PROPERTIES
        LABELS "${TEST_LABEL}"
        # Fuerza modo headless en SDL3 para que corra sin ventana gráfica
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;MANGA_TEST_FIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    )
endfunction()


# ==============================================================================
# PRUEBAS UNITARIAS (Lógica aislada, rápidas, sin plugins reales)
# ==============================================================================

add_manga_test(unit_linux_integration "unit"
    SOURCES
        unit/test_linux_integration.c
        ${CMAKE_SOURCE_DIR}/src/app/linux_integration.c
    LIBS SDL3::SDL3
)
target_compile_options(unit_linux_integration PRIVATE 
    -include "${CMAKE_CURRENT_SOURCE_DIR}/mocks/mock_sdl_paths.h"
)
if(NOT (UNIX AND NOT APPLE))
    target_compile_definitions(unit_linux_integration PRIVATE MANGA_TEST_LINUX_EMULATION=1)
endif()

add_manga_test(unit_plugin_manager "unit"
    SOURCES
        unit/test_plugin_manager.c
        ${CMAKE_SOURCE_DIR}/src/core/plugin_manager.c
    LIBS SDL3::SDL3
)
target_link_options(unit_plugin_manager PRIVATE  
    -include "${CMAKE_CURRENT_SOURCE_DIR}/mocks/mock_sdl_paths.h"
)
target_compile_definitions(unit_plugin_manager PRIVATE 
    TEST_PLUGINS_BASE_DIR="${CMAKE_BINARY_DIR}/dist/"
)
add_manga_test(unit_anim_stream "unit"
    SOURCES
        unit/test_anim_stream.c
    LIBS SDL3::SDL3
)
add_dependencies(unit_anim_stream anim_stream)
target_compile_definitions(unit_anim_stream PRIVATE 
    TEST_PLUGINS_BASE_DIR="${CMAKE_BINARY_DIR}/dist/"
)

# ==============================================================================
# PRUEBAS DE INTEGRACIÓN (Cargan los plugins dinámicos compilados reales)
# ==============================================================================

add_manga_test(integration_plugins "integration"
    SOURCES
        integration/test_plugin_loader.c
        ${CMAKE_SOURCE_DIR}/src/core/plugin_manager.c
    LIBS SDL3::SDL3
)
target_compile_options(integration_plugins PRIVATE 
    -include "${CMAKE_CURRENT_SOURCE_DIR}/mocks/mock_sdl_paths.h"
)
target_compile_definitions(integration_plugins PRIVATE 
    TEST_PLUGINS_BASE_DIR="${CMAKE_BINARY_DIR}/dist/"
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(WEBP_TEST REQUIRED libwebp libwebpmux)
pkg_check_modules(AVIF_TEST REQUIRED libavif)
pkg_check_modules(JXL_TEST REQUIRED libjxl)

add_manga_test(integration_anim_decoders "integration"
    SOURCES
        integration/test_anim_decoders.c
        ${CMAKE_SOURCE_DIR}/src/core/plugin_manager.c
    LIBS SDL3::SDL3 ${WEBP_TEST_LIBRARIES} ${AVIF_TEST_LIBRARIES} ${JXL_TEST_LIBRARIES}
)
add_dependencies(integration_anim_decoders anim_stream decoder_webp decoder_gif decoder_avif decoder_jxl)
target_include_directories(integration_anim_decoders PRIVATE
    ${WEBP_TEST_INCLUDE_DIRS}
    ${AVIF_TEST_INCLUDE_DIRS}
    ${JXL_TEST_INCLUDE_DIRS}
)
target_link_directories(integration_anim_decoders PRIVATE
    ${WEBP_TEST_LIBRARY_DIRS}
    ${AVIF_TEST_LIBRARY_DIRS}
    ${JXL_TEST_LIBRARY_DIRS}
)
target_compile_options(integration_anim_decoders PRIVATE
    -include "${CMAKE_CURRENT_SOURCE_DIR}/mocks/mock_sdl_paths.h"
)
target_compile_definitions(integration_anim_decoders PRIVATE
    TEST_PLUGINS_BASE_DIR="${CMAKE_BINARY_DIR}/dist/"
)

# ==============================================================================
# 3. Hook en el INSTALL: corre todos los tests antes de empaquetar
# ==============================================================================


install(CODE "
    message(STATUS \"Ejecutando suite de pruebas antes de instalar...\")
    execute_process(
        COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure -C \${CMAKE_INSTALL_CONFIG_NAME}
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        RESULT_VARIABLE TEST_RESULT
    )
    if(NOT TEST_RESULT EQUAL 0)
        message(FATAL_ERROR \"Los tests fallaron. Se cancela el empaquetado (install).\")
    endif()
")


#   cmake -B build -G Ninja -DBUILD_TESTS=ON
#   cmake --build build
#   ctest --test-dir build-release -R unit_plugin_manager --output-on-failure
