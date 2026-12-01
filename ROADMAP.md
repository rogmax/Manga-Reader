# Manga Reader (SDL3 + C17) - Arquitectura y Roadmap (v1.0)

## 1. Estructura Actual del Proyecto (v1.0)
```text
Manga Reader/
├── CMakeLists.txt                  # Maestro: compila app, plugins y empaquetado portable
├── include/
│   ├── image_plugin.h              # Contrato común de decodificadores (ImageBuffer RGBA8888)
│   └── archive_plugin.h            # Contrato común de contenedores y documentos
├── archives/                       # Plugins de archivos comprimidos y libros (.dll / .so)
│   ├── libarchive/                 # Soporte .cbz, .zip, .cbr, .rar, .cb7, .7z en RAM
│   └── mupdf/                      # Soporte .pdf, .epub, .xps, .fb2 (con caché y fondo opaco)
├── decoders/                       # Plugins decodificadores de imagen (.dll / .so)
│   ├── png/                        # libpng
│   ├── jpg/                        # libjpeg-turbo (con soporte CMYK)
│   ├── webp/                       # libwebp
│   ├── avif/                       # libavif
│   ├── jxl/                        # libjxl (C++ wrapper con extern "C")
│   ├── bmp/                        # SDL_LoadBMP nativo
│   ├── tiff/                       # libtiff
│   └── gif/                        # giflib
├── assets/                         # Recursos visuales, fuente TrueType, app.ico y manifest
└── src/
    ├── main.c                      # Punto de entrada, ventana SDL3 y bucle principal
    ├── app/
    │   └── app_controller.h/.c     # Controlador central, atajos de teclado y flujo de estados
    ├── core/
    │   ├── plugin_manager.h/.c     # Carga dinámica de plugins de imagen y firma binaria
    │   ├── archive_manager.h/.c    # Carga dinámica de plugins de contenedores/ebooks
    │   ├── gallery_manager.h/.c    # Ordenamiento natural de páginas y navegación
    │   ├── prefetch_manager.h/.c   # Precarga asíncrona en RAM y caché LRU de texturas
    │   └── app_config.h/.c         # Persistencia de modos, ruta y página en config.json
    └── ui/
        ├── ui_theme.h              # Constantes centralizadas de dimensiones, fuentes y paleta
        ├── viewport.h/.c           # Zoom al cursor, pan con límites y fullscreen 3 pasos
        ├── page_renderer.h/.c      # Renderizado simple y doble página (Manga <- / Occ ->)
        ├── cascade_view.h/.c       # Modo cascada / webtoon continuo con caché GPU
        ├── library_grid.h/.c       # Estantería visual con miniaturas asíncronas y caché
        ├── text_renderer.h/.c      # Renderizado de texto Unicode/CJK con SDL3_ttf
        └── browser_overlay.h/.c    # Utilidades de rutas y exploración de directorios
```

---

## 2. Estado Completado (v1.0)
- [x] **Arquitectura Modular de 10 Plugins:** Carga dinámica al iniciar (`SDL_LoadObject`) de 8 decodificadores de imagen + 2 lectores de contenedores/documentos sin acoplar dependencias al núcleo.
- [x] **Decodificación Directa en Memoria (`plugin_decode_memory`):** Lectura directa en RAM desde archivos comprimidos y documentos sin escribir archivos temporales en disco.
- [x] **Soporte de Contenedores y E-books:** Apertura nativa de `.cbz`, `.zip`, `.cbr`, `.rar`, `.cb7`, `.7z`, `.pdf`, `.epub`, `.xps` y `.fb2` (con fondo blanco opaco en PDFs transparentes y caché de maquetado en EPUB).
- [x] **Estantería Visual Asíncrona (`LibraryGrid`):** Exploración por tarjetas con generación de portadas en hilo secundario, caché persistente en disco, íconos personalizados y tipografía Unicode/CJK (`SDL3_ttf`).
- [x] **Precarga Asíncrona (`PrefetchManager`):** Hilo en segundo plano (`SDL_CreateThread`) que decodifica las páginas adyacentes en RAM para un cambio instantáneo.
- [x] **Modos de Lectura Avanzados:**
  - **Doble Página (`D`)** con orden Manga `[2][1]` (`<-`) por defecto y desfase de página (`S`).
  - **Modo Cascada / Webtoon (`C`):** Tira vertical continua con ajuste automático al ancho y sincronización de página en tiempo real.
  - **Modo Lectura Nocturna (`I`):** Inversión suave de contraste (papel carbón / tinta blanco hueso) ideal para novelas, PDFs y manga de noche.
- [x] **Persistencia y Navegación Inteligente:** Guardado automático en `config.json` al cerrar (modos, tomo/carpeta y página) y navegación progresiva con `Esc` (volver al tomo -> volver a carpeta -> 4x `Esc` para resetear rutas a pantalla de bienvenida).
- [x] **Empaquetado Portable (`CMake Install`):** Distribución autocontenida para Windows (`libs/` + manifiesto XML + `app.ico` + `strip`) y Linux (`$ORIGIN/libs` + `strip`).

---

## 3. Próximos Pasos (Roadmap v1.1 / v2.0)
- [ ] **Barra de Progreso y Salto Rápido:** Overlay semitransparente inferior con barra deslizable y salto directo a número de página (`Ctrl + G`).
- [ ] **Marcadores / Favoritos:** Guardar múltiples marcadores por tomo o serie dentro de `config.json`.
- [ ] **Modo Lupa / Zoom Rápido:** Lupa flotante al mantener clic derecho para leer notas al margen o kanjis pequeños sin perder el encuadre general.
- [ ] **Mejoras de Lectura EPUB:** Atajos para cambiar tamaño de fuente o márgenes de maquetado en caliente dentro de `archive_pdf`.
- [ ] **Compilación y Paquete AppImage en Linux:** Generar release binario portable para distribuciones Linux de 64 bits.
