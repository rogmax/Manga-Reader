cmake_minimum_required(VERSION 3.21)
project(MangaReaderSDL3 VERSION 1.2.0 LANGUAGES C CXX)
# Intentar leer la versión desde Git Tags (ej. v1.2.0 -> 1.2.0)
find_package(Git QUIET)
set(APP_FULL_VERSION "${PROJECT_VERSION}")

if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --tags --always --dirty
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_DESC
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(GIT_DESC)
        # Quitar el prefijo 'v' si el tag es v1.2.0 -> 1.2.0
        string(REGEX REPLACE "^v" "" APP_FULL_VERSION "${GIT_DESC}")
    endif()
endif()

if(APP_FULL_VERSION MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)")
    set(PROJECT_VERSION_MAJOR "${CMAKE_MATCH_1}")
    set(PROJECT_VERSION_MINOR "${CMAKE_MATCH_2}")
    set(PROJECT_VERSION_PATCH "${CMAKE_MATCH_3}")
elseif(APP_FULL_VERSION MATCHES "^([0-9]+)\\.([0-9]+)")
    set(PROJECT_VERSION_MAJOR "${CMAKE_MATCH_1}")
    set(PROJECT_VERSION_MINOR "${CMAKE_MATCH_2}")
    set(PROJECT_VERSION_PATCH "0")
endif()
if("${PROJECT_VERSION_PATCH}" STREQUAL "")
    set(PROJECT_VERSION_PATCH "0")
endif()

# Generar automáticamente build/generated/version.h
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/include/version.h.in"
    "${CMAKE_BINARY_DIR}/generated/version.h"
    @ONLY
)

# Hacer visible version.h para toda la app y recursos de Windows
include_directories("${CMAKE_BINARY_DIR}/generated")

# Fijar el prefijo por defecto de instalación con la versión automática
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/Manga Reader_v${APP_FULL_VERSION}" CACHE PATH "..." FORCE)
endif()

if(POLICY CMP0207) 
    cmake_policy(SET CMP0207 NEW) 
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Ocultar símbolos por defecto en Linux/GCC para exportar solo las funciones del plugin
set(CMAKE_C_VISIBILITY_PRESET hidden)

# --- Directorios de distribución durante desarrollo ---
set(DIST_DIR "${CMAKE_BINARY_DIR}/dist")
set(PLUGINS_DIR "${DIST_DIR}/plugins")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${DIST_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${DIST_DIR}")

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${DIST_DIR}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${DIST_DIR}")
endforeach()

set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/libs")

# En Linux: hacer que el ejecutable y plugins busquen .so portables en ./ y ./libs
if(UNIX AND NOT APPLE)
    set(CMAKE_BUILD_WITH_INSTALL_RPATH TRUE)
    set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/libs;$ORIGIN/../libs")
endif()

# --- Dependencias principales ---
find_package(SDL3 REQUIRED CONFIG)
find_package(SDL3_ttf REQUIRED CONFIG)

# --- Interfaz común de plugins ---
add_library(image_plugin_api INTERFACE)
target_include_directories(image_plugin_api INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_library(anim_stream MODULE src/plugins/anim_stream.c)
set_target_properties(anim_stream PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)
target_link_libraries(anim_stream PRIVATE image_plugin_api)
# --- Contenedores y Decodificadores ---
add_subdirectory(archives/libarchive)
add_subdirectory(archives/mupdf)
add_subdirectory(decoders/png)
add_subdirectory(decoders/jpg)
add_subdirectory(decoders/webp)
add_subdirectory(decoders/avif)
add_subdirectory(decoders/jxl)
add_subdirectory(decoders/bmp)
add_subdirectory(decoders/tiff)
add_subdirectory(decoders/gif)

# --- Ejecutable principal ---
add_executable(manga_reader
    src/main.c
    src/app/app_controller.c
    src/app/input_handler.c
    src/app/linux_integration.c
    src/app/desktop.c
    src/core/plugin_manager.c
    src/core/archive_manager.c
    src/core/gallery_manager.c
    src/core/prefetch_manager.c
    src/core/app_config.c
    src/ui/viewport.c
    src/ui/page_renderer.c
    src/ui/browser_overlay.c
    src/ui/library_grid.c
    src/ui/text_renderer.c
    src/ui/cascade_view.c
)
target_include_directories(manga_reader PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(manga_reader PRIVATE
    SDL3::SDL3
    SDL3_ttf::SDL3_ttf
    image_plugin_api
)

set(ALL_VISOR_PLUGINS
    anim_stream
    archive_libarchive
    archive_pdf
    decoder_png
    decoder_jpg
    decoder_webp
    decoder_avif
    decoder_jxl
    decoder_bmp
    decoder_tiff
    decoder_gif
)

add_dependencies(manga_reader ${ALL_VISOR_PLUGINS})

# Copiar SDL3.dll en desarrollo
if(TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET manga_reader POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:SDL3::SDL3-shared>
        $<TARGET_FILE_DIR:manga_reader>
    )
endif()

# Sincronizar carpeta assets/ siempre al compilar
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    add_custom_target(copy_assets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "${DIST_DIR}/assets"
        COMMENT "Sincronizando carpeta assets/ hacia dist/assets/..."
    )
    add_dependencies(manga_reader copy_assets)
endif()

# En Windows: ocultar consola en Release e incrustar ícono + manifiesto de libs/ desde app.rc
if(WIN32)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        set_target_properties(manga_reader PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/app.rc")
        target_sources(manga_reader PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/assets/app.rc")
    endif()
endif()

# =========================================================================
# EMPAQUETADO PORTABLE FINAL (cmake --install) - VERSION 1.0
# =========================================================================
install(TARGETS manga_reader
    RUNTIME DESTINATION .
)

install(TARGETS ${ALL_VISOR_PLUGINS}
    LIBRARY DESTINATION plugins
    RUNTIME DESTINATION plugins
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/assets/"
        DESTINATION assets
        PATTERN "*.rc" EXCLUDE
        PATTERN "*.manifest" EXCLUDE
    )
endif()

# Solo en Windows: copiar todas las .dll a libs/, generar libs.manifest y hacer strip
if(WIN32)
      get_filename_component(TOOLCHAIN_BIN_DIR "${CMAKE_C_COMPILER}" DIRECTORY)

    set(EXTRA_RUNTIME_PATTERNS
        "libcrypto-3-x64.dll"
        "libcharset-*.dll"
        "libmujs*.dll"
    )

    set(EXTRA_RUNTIME_GLOBS "")
    foreach(PAT IN LISTS EXTRA_RUNTIME_PATTERNS)
        list(APPEND EXTRA_RUNTIME_GLOBS "${TOOLCHAIN_BIN_DIR}/${PAT}")
    endforeach()

    install(CODE "
        file(GLOB EXTRA_RUNTIME_DLLS ${EXTRA_RUNTIME_GLOBS})
        file(GLOB PLUGIN_DLLS \"\${CMAKE_INSTALL_PREFIX}/plugins/*.dll\")

        file(GET_RUNTIME_DEPENDENCIES
            RESOLVED_DEPENDENCIES_VAR RESOLVED_DEPS
            UNRESOLVED_DEPENDENCIES_VAR UNRESOLVED_DEPS
            EXECUTABLES \"\${CMAKE_INSTALL_PREFIX}/manga_reader.exe\"
            MODULES \${PLUGIN_DLLS} \${EXTRA_RUNTIME_DLLS}
            DIRECTORIES \"${TOOLCHAIN_BIN_DIR}\"
            PRE_EXCLUDE_REGEXES \"api-ms-.*\" \"ext-ms-.*\"
            POST_EXCLUDE_REGEXES \".*[\\\\\\\\/][Ww][Ii][Nn][Dd][Oo][Ww][Ss][\\\\\\\\/][Ss][Yy][Ss][Tt][Ee][Mm]32[\\\\\\\\/].*\"
        )

        list(APPEND RESOLVED_DEPS \${EXTRA_RUNTIME_DLLS})
        list(REMOVE_DUPLICATES RESOLVED_DEPS)

        set(MANIFEST_FILES \"\")
        foreach(DEP IN LISTS RESOLVED_DEPS)
            file(INSTALL
                DESTINATION \"\${CMAKE_INSTALL_PREFIX}/libs\"
                TYPE SHARED_LIBRARY
                FOLLOW_SYMLINK_CHAIN
                FILES \"\${DEP}\"
            )
            get_filename_component(DLL_NAME \"\${DEP}\" NAME)
            string(APPEND MANIFEST_FILES \"  <file name=\\\"\${DLL_NAME}\\\"/>\\n\")
        endforeach()

        string(ASCII 60 LT)
        set(MAN_HEADER \"<?xml version=\\\"1.0\\\" encoding=\\\"UTF-8\\\" standalone=\\\"yes\\\"?>\\n\${LT}assembly xmlns=\\\"urn:schemas-microsoft-com:asm.v1\\\" manifestVersion=\\\"1.0\\\">\\n\")
        set(MAN_ID \"  \${LT}assemblyIdentity type=\\\"win32\\\" name=\\\"libs\\\" version=\\\"1.0.0.0\\\" processorArchitecture=\\\"amd64\\\"/>\\n\")
        file(WRITE \"\${CMAKE_INSTALL_PREFIX}/libs/libs.manifest\" \"\${MAN_HEADER}\${MAN_ID}\${MANIFEST_FILES}\${LT}/assembly>\\n\")

        file(GLOB STRIP_TARGETS
            \"\${CMAKE_INSTALL_PREFIX}/*.exe\"
            \"\${CMAKE_INSTALL_PREFIX}/libs/*.dll\"
            \"\${CMAKE_INSTALL_PREFIX}/plugins/*.dll\"
        )
        execute_process(COMMAND strip --strip-unneeded \${STRIP_TARGETS})
    ")

elseif(UNIX AND NOT APPLE)
    install(CODE [[
        file(GLOB PLUGIN_SOS "${CMAKE_INSTALL_PREFIX}/plugins/*.so")
        file(GET_RUNTIME_DEPENDENCIES
            RESOLVED_DEPENDENCIES_VAR RESOLVED_DEPS
            UNRESOLVED_DEPENDENCIES_VAR UNRESOLVED_DEPS
            EXECUTABLES "${CMAKE_INSTALL_PREFIX}/manga_reader"
            MODULES ${PLUGIN_SOS}
            POST_EXCLUDE_REGEXES
                ".*/libc\\.so.*"
                ".*/libm\\.so.*"
                ".*/libdl\\.so.*"
                ".*/librt\\.so.*"
                ".*/libpthread\\.so.*"
                ".*/ld-linux.*"
                ".*/libgcc_s\\.so.*"
                ".*/libstdc\\+\\+\\.so.*"
                ".*/libGL.*"
                ".*/libEGL.*"
                ".*/libvulkan.*"
                ".*/libdrm.*"
                ".*/libX11.*"
                ".*/libxcb.*"
                ".*/libwayland.*"
        )
        foreach(DEP ${RESOLVED_DEPS})
            file(INSTALL
                DESTINATION "${CMAKE_INSTALL_PREFIX}/libs"
                TYPE SHARED_LIBRARY
                FOLLOW_SYMLINK_CHAIN
                FILES "${DEP}"
            )
        endforeach()

        file(GLOB STRIP_TARGETS
            "${CMAKE_INSTALL_PREFIX}/manga_reader"
            "${CMAKE_INSTALL_PREFIX}/libs/*.so*"
            "${CMAKE_INSTALL_PREFIX}/plugins/*.so"
        )
        execute_process(COMMAND strip --strip-unneeded ${STRIP_TARGETS})
    ]])
endif()

option(BUILD_TESTS "Compilar tests" OFF)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ----- comandos --
##      cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
##      cmake --build build-release
##      cmake --install build-release --prefix "Manga Reader_v1.0"
