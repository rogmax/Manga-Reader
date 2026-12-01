find_package(WebP CONFIG QUIET)

add_library(decoder_webp MODULE webp_decoder.c)

set_target_properties(decoder_webp PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGINS_DIR}"
)

foreach(OUTPUTCONFIG ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${OUTPUTCONFIG} OUTPUTCONFIG)
    set_target_properties(decoder_webp PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_${OUTPUTCONFIG} "${PLUGINS_DIR}"
    )
endforeach()

if(WebP_FOUND)
    target_link_libraries(decoder_webp
        PRIVATE image_plugin_api
        PRIVATE WebP::webp
    )
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp)
    target_link_libraries(decoder_webp
        PRIVATE image_plugin_api
        PRIVATE PkgConfig::WEBP
    )
endif()
