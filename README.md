# Manga Reader - SDL3 (v1.2)

Visor de manga, cómics, imágenes (incluyendo animaciones en streaming) y libros electrónicos totalmente portable desarrollado en **C17** y **SDL3**, diseñado con una **arquitectura modular basada en plugins dinámicos** (`.dll` / `.so`) y empaquetado portable multiplataforma.

---

## Características principales

- **Arquitectura de plugins desacoplada:** Los decodificadores de imagen, lectores de contenedores y el motor de animación (`anim_stream`) se cargan dinámicamente desde `plugins/` al iniciar.
- **Reproducción animada en streaming (`anim_stream`):** Reproducción fluida en bucle infinito de imágenes animadas (`.webp`, `.gif`, `.avif`/`.avis` y `.jxl`) con consumo mínimo de RAM (decodificación fotograma a fotograma sin cargar toda la animación en memoria), disponible directamente en lectura desde carpetas o contenedores `.cbz`/`.zip`.
- **Estantería visual asíncrona (`LibraryGrid`):** Navegación por carpetas y tomos con generación de miniaturas en segundo plano, caché persistente en disco y soporte nativo para fuentes Unicode/CJK (`SDL3_ttf` + `DroidSansFallback.ttf` incluida en `assets/`, personalizable con cualquier otro `.ttf`).
- **Modos de lectura flexibles:**
  - **Modo Manga (`<-`)** y **Modo Occidental (`->`)** en lectura simple (`1P`) o doble página (`2P`).
  - **Modo Cascada / Webtoon (`C`):** Scroll vertical continuo entre páginas con ajuste automático al ancho.
  - **Modo Lectura Nocturna (`I`):** Inversión suave de contraste (papel carbón / tinta blanco hueso) para lectura cómoda de noche en novelas, PDFs y manga.
- **Precarga inteligente (`PrefetchManager`):** Decodificación anticipada en segundo plano para paso de página instantáneo.
- **Persistencia de sesión (`config.json`):** Guarda automáticamente al cerrar tus modos activos, el último tomo o carpeta abierta y la página exacta en la que quedaste.

---

## Formatos soportados

| Categoría | Extensiones | Plugin |
| :--- | :--- | :--- |
| **Imágenes Estáticas** | `.jpg`, `.jpeg`, `.png`, `.webp`, `.avif`, `.avis`, `.jxl`, `.gif`, `.bmp`, `.tif`, `.tiff` | `decoder_*` |
| **Imágenes Animadas** | `.webp`, `.gif`, `.avif`, `.avis`, `.jxl` *(streaming en bucle infinito)* | `anim_stream` + `decoder_webp/gif/avif/jxl` |
| **Contenedores / Cómics** | `.cbz`, `.zip`, `.cbr`, `.rar`, `.cb7`, `.7z` | `archive_libarchive` |
| **Documentos y E-books** | `.pdf`, `.epub`, `.xps`, `.fb2` | `archive_pdf` (MuPDF) |

---

## Controles y atajos de teclado

| Tecla / Acción | Función |
| :--- | :--- |
| `Tab` | Abrir / cerrar la biblioteca visual |
| `Flechas Izq / Der` o `Clic Izq / Der` | Pasar página (respeta dirección Manga `<-` u Occidental `->`) |
| `Espacio` | Avanzar página / desplazarse en modo cascada |
| `Rueda del ratón` | Desplazamiento vertical |
| `Ctrl + Rueda` | Zoom sobre el cursor |
| `Clic izquierdo (arrastrar)` | Mover página con zoom o deslizar cascada |
| `Enter` | Ciclo de pantalla completa: *Ajustar al alto -> Ajustar al ancho -> Ventana* (oculta el puntero en fullscreen) |
| `D` | Alternar 1 página / 2 páginas (`[2][1]`) |
| `M` | Alternar dirección Manga (`<-`) / Occidental (`->`) |
| `S` | Desfasar par de páginas (`+1`) en modo doble página |
| `C` | Activar / desactivar **Modo Cascada** |
| `I` | Activar / desactivar **Modo Lectura Nocturna** |
| `Inicio` / `Fin` | Ir a la primera / última página |
| `Esc` | Volver al tomo -> volver a carpeta -> (4 pulsaciones) resetear rutas a bienvenida |
| *Arrastrar archivo/carpeta* | Abrir directamente en el visor |

---

## Compilación, tests y empaquetado portable

### Requisitos
- **Compilador C17 / C++17** (GCC / Clang / MinGW-w64)
- **CMake 3.21+** y **Ninja**
- **Dependencias:** `SDL3`, `SDL3_ttf`, `libarchive`, `mupdf`, `libpng`, `libjpeg-turbo`, `libwebp` (`libwebpdemux`, `libwebpmux`), `libavif`, `libjxl`, `libtiff`, `giflib`.

### Compilación estándar (Windows MSYS2 UCRT64 / Linux)
```bash
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
cmake --install build-release --prefix "Manga Reader_v1.2"
```

### Ejecución de pruebas unitarias e integración (`Unity` + `fff`)
```bash
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON
cmake --build build-release
ctest --test-dir build-release --output-on-failure
```
*(Si `-DBUILD_TESTS=ON` está activo, `cmake --install` ejecuta automáticamente toda la suite de tests en modo headless antes de generar el paquete portable).*

---

## Estructura del proyecto

```text
Manga Reader/
├── src/
│   ├── app/          # Controlador principal (app_controller), entradas (input_handler) e integración SO
│   ├── core/         # Carga de plugins, galería, caché prefetch y config.json
│   ├── plugins/      # Motor opcional de reproducción animada (anim_stream)
│   └── ui/           # Viewport, renderizado de páginas, cascada, fuentes y grid
├── include/          # Interfaces públicas (image_plugin.h, archive_plugin.h, anim_stream.h)
├── decoders/         # Plugins decodificadores de imagen (8 formatos; 4 con streaming animado)
├── archives/         # Plugins de contenedores (libarchive y MuPDF)
├── tests/            # Pruebas unitarias y de integración con Unity + fff + CTest
├── assets/           # Íconos de interfaz, app.ico, pantalla de bienvenida y fuente CJK (DroidSansFallback.ttf)
└── CMakeLists.txt    # Configuración de compilación, tests y empaquetado portable
```

---

## Licencia y atribuciones

- **Código fuente:** Distribuido bajo la licencia [MIT](LICENSE).
- **Recursos visuales, tipografía y librerías de terceros:** Consulta [NOTICE.md](NOTICE.md) para ver las licencias de las librerías enlazadas (`SDL3`, `MuPDF`, `libarchive`, `Unity`, `fff`, etc.), la fuente `DroidSansFallback.ttf` y las atribuciones de los íconos de interfaz.
