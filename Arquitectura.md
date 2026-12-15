# Manga Reader (SDL3 + C17) - Arquitectura y Roadmap (v1.2)

## 1. Estructura Actual del Proyecto (v1.2)
```text
Manga Reader/
├── CMakeLists.txt                  # Maestro: compila app, 11 plugins, tests y empaquetado portable
├── include/
│   ├── image_plugin.h              # Contrato común de decodificadores (ImageBuffer RGBA8888)
│   ├── archive_plugin.h            # Contrato común de contenedores y documentos
│   └── anim_stream.h               # Contrato y callbacks del motor de streaming animado
├── archives/                       # Plugins de archivos comprimidos y libros (.dll / .so)
│   ├── libarchive/                 # Soporte .cbz, .zip, .cbr, .rar, .cb7, .7z en RAM
│   └── mupdf/                      # Soporte .pdf, .epub, .xps, .fb2 (con caché y fondo opaco)
├── decoders/                       # Plugins decodificadores de imagen (.dll / .so)
│   ├── png/                        # libpng
│   ├── jpg/                        # libjpeg-turbo (con soporte CMYK)
│   ├── webp/                       # libwebp + libwebpdemux (estático + streaming animado)
│   ├── avif/                       # libavif (.avif/.avis estático + streaming animado)
│   ├── jxl/                        # libjxl (C++ wrapper con extern "C", estático + streaming animado)
│   ├── bmp/                        # SDL_LoadBMP nativo
│   ├── tiff/                       # libtiff
│   └── gif/                        # giflib (estático + streaming animado con disposal modes)
├── assets/                         # Recursos visuales, fuente TrueType, app.ico y manifest
├── tests/                          # Suite de pruebas con Unity + fff (unitarias e integración)
│   ├── unit/                       # Pruebas aisladas (plugin_manager, linux_integration, anim_stream)
│   ├── integration/                # Carga real de plugins dinámicos (loaders + 4 decoders animados)
│   └── mocks/                      # Mocks de rutas SDL para entorno headless
└── src/
    ├── main.c                      # Punto de entrada, ventana SDL3 y bucle principal
    ├── app/
    │   ├── app_controller.h/.c     # Estado global, ciclo de vida, sesiones y renderizado
    │   ├── input_handler.h/.c      # Enrutamiento de teclado, ratón y arrastrar/soltar
    │   ├── linux_integration.h/.c  # Integración de escritorio en Linux (.desktop / iconos)
    │   └── desktop.h/.c            # Utilidades de entorno de escritorio
    ├── core/
    │   ├── plugin_manager.h/.c     # Carga dinámica de decoders y motor anim_stream opcional
    │   ├── archive_manager.h/.c    # Carga dinámica de plugins de contenedores/ebooks
    │   ├── gallery_manager.h/.c    # Ordenamiento natural de páginas y navegación
    │   ├── prefetch_manager.h/.c   # Precarga asíncrona en RAM y caché LRU de texturas
    │   └── app_config.h/.c         # Persistencia de modos, ruta y página en config.json
    ├── plugins/
    │   └── anim_stream.c           # Motor compartido de reproducción animada por callbacks
    └── ui/
        ├── ui_theme.h              # Constantes centralizadas de dimensiones, fuentes y paleta
        ├── viewport.h/.c           # Zoom al cursor, pan con límites y fullscreen 3 pasos
        ├── page_renderer.h/.c      # Renderizado 1P/2P, textura streaming animada y título
        ├── cascade_view.h/.c       # Modo cascada / webtoon continuo con caché GPU
        ├── library_grid.h/.c       # Estantería visual con miniaturas asíncronas y caché
        ├── text_renderer.h/.c      # Renderizado de texto Unicode/CJK con SDL3_ttf
        └── browser_overlay.h/.c    # Utilidades de rutas y exploración de directorios
```

---

## 2. Estado Completado (v1.0 -> v1.2)
- [x] **Arquitectura Modular de Plugins:** Carga dinámica al iniciar (`SDL_LoadObject`) de 8 decodificadores de imagen + 2 lectores de contenedores/documentos + motor `anim_stream` sin acoplar dependencias al núcleo.
- [x] **Motor de Animación en Streaming (`anim_stream`):** Módulo opcional cargado dinámicamente una única vez por `PluginManager` que gestiona relojes, bucles infinitos y texturas `SDL_TEXTUREACCESS_STREAMING` mediante *callbacks* desde cada decoder, manteniendo bajo consumo de RAM y sin afectar miniaturas ni modo nocturno.
- [x] **Soporte Completo de Formatos Animados (WebP, GIF, AVIF/AVIS y JPEG XL):** Reproducción fluida fotograma a fotograma en modo lectura (carpetas locales y contenedores `.cbz`/`.zip`).
- [x] **Separación de Entradas y Ergonomía de Lectura:** Módulo dedicado `input_handler.c`, navegación por clic izquierdo/derecho (con umbral anti-arrastre) y ocultación automática del cursor en pantalla completa.
- [x] **Suite de Pruebas Automatizada (`Unity` + `fff` + `CTest`):** Pruebas unitarias (incluyendo `test_anim_stream`) e integración headless (`test_anim_decoders` cubriendo GIF, WebP, AVIF y JXL) ejecutadas automáticamente como compuerta previa al empaquetado (`cmake --install`).
- [x] **Decodificación Directa en Memoria (`plugin_decode_memory`), Estantería Asíncrona (`LibraryGrid`), Precarga (`PrefetchManager`), Modos de Lectura (`D`, `M`, `S`, `C`, `I`) y Empaquetado Portable Windows/Linux.**

---

## 3. Próximos Pasos (Roadmap v1.3 / v2.0)
- [ ] **Tests Unitarios de `input_handler`:** Ampliar cobertura en `tests/unit/` simulando eventos de ratón/teclado y navegación manga/occidental con `fff`.
- [ ] **Barra de Progreso y Salto Rápido:** Overlay semitransparente inferior con barra deslizable y salto directo a número de página (`Ctrl + G`).
- [ ] **Marcadores / Favoritos:** Guardar múltiples marcadores por tomo o serie dentro de `config.json`.
- [ ] **Modo Lupa / Zoom Rápido:** Lupa flotante al mantener pulsado un botón/tecla para leer notas al margen o kanjis pequeños sin perder el encuadre general.
- [ ] **Mejoras de Lectura EPUB y Paquete AppImage en Linux.**
