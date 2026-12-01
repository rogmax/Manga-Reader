# Manga Reader - SDL3 (v1.0)

Visor de manga, cómics, imágenes y libros electrónicos totalmente portable desarrollado en **C17** y **SDL3**, diseñado con una **arquitectura modular basada en plugins dinámicos** (`.dll` / `.so`) y empaquetado portable multiplataforma.

---

## Características principales

- **Arquitectura de plugins desacoplada:** Los decodificadores de imagen y lectores de contenedores se cargan dinámicamente desde `plugins/` al iniciar.
- **Estantería visual asíncrona (`LibraryGrid`):** Navegación por carpetas y tomos con generación de miniaturas en segundo plano, caché persistente en disco y soporte opcional para fuentes Unicode/CJK (`SDL3_ttf`) colocando cualquier `.ttf` en `assets/`.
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
| **Imágenes** | `.jpg`, `.jpeg`, `.png`, `.webp`, `.avif`, `.jxl`, `.gif`, `.bmp`, `.tif`, `.tiff` | `decoder_*` |
| **Contenedores / Cómics** | `.cbz`, `.zip`, `.cbr`, `.rar`, `.cb7`, `.7z` | `archive_libarchive` |
| **Documentos y E-books** | `.pdf`, `.epub`, `.xps`, `.fb2` | `archive_pdf` (MuPDF) |

---

## Controles y atajos de teclado

| Tecla / Acción | Función |
| :--- | :--- |
| `Tab` | Abrir / cerrar la biblioteca visual |
| `Flechas Izq / Der` | Pasar página (respeta dirección Manga `<-` u Occidental `->`) |
| `Espacio` | Avanzar página / desplazarse en modo cascada |
| `Rueda del ratón` | Desplazamiento vertical |
| `Ctrl + Rueda` | Zoom sobre el cursor |
| `Clic izquierdo (arrastrar)` | Mover página con zoom o deslizar cascada |
| `Enter` | Ciclo de pantalla completa: *Ajustar al alto -> Ajustar al ancho -> Ventana* |
| `D` | Alternar 1 página / 2 páginas (`[2][1]`) |
| `M` | Alternar dirección Manga (`<-`) / Occidental (`->`) |
| `S` | Desfasar par de páginas (`+1`) en modo doble página |
| `C` | Activar / desactivar **Modo Cascada** |
| `I` | Activar / desactivar **Modo Lectura Nocturna** |
| `Inicio` / `Fin` | Ir a la primera / última página |
| `Esc` | Volver al tomo -> volver a carpeta -> (4 pulsaciones) resetear rutas a bienvenida |
| *Arrastrar archivo/carpeta* | Abrir directamente en el visor |

---

## Compilación y empaquetado portable

### Requisitos
- **Compilador C17** (GCC / Clang / MinGW-w64)
- **CMake 3.21+** y **Ninja**
- **Dependencias:** `SDL3`, `SDL3_ttf`, `libarchive`, `mupdf`, `libpng`, `libjpeg-turbo`, `libwebp`, `libavif`, `libjxl`, `libtiff`, `giflib`.

### Windows (MSYS2 UCRT64)
```bash
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
cmake --install build-release --prefix "Manga Reader_v1.0"
```
Genera la carpeta portable `Manga Reader_v1.0/` lista para Windows 10/11 (64 bits) con todas las `.dll` encapsuladas en `libs/`.

### Linux
```bash
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
cmake --install build-release --prefix "Manga Reader_Linux_v1.0"
```
*(Nota: Para máxima compatibilidad entre distribuciones Linux, se recomienda generar el paquete portable dentro de una base LTS como Ubuntu 22.04 o Debian 12)*.

---

## Estructura del proyecto

```text
Manga Reader/
├── src/
│   ├── app/          # Controlador principal y enrutamiento de eventos
│   ├── core/         # Carga de plugins, galería, caché prefetch y config.json
│   └── ui/           # Viewport, renderizado de páginas, cascada, fuentes y grid
├── include/          # Interfaces públicas de plugins (image_plugin.h, archive_plugin.h)
├── decoders/         # Plugins decodificadores de imagen (8 formatos)
├── archives/         # Plugins de contenedores (libarchive y MuPDF)
├── assets/           # Íconos de interfaz, app.ico, pantalla de bienvenida y fuente .ttf opcional
└── CMakeLists.txt    # Configuración de compilación y empaquetado portable
```

---

## Licencia y atribuciones

- **Código fuente:** Distribuido bajo la licencia [MIT](LICENSE).
- **Recursos visuales y librerías de terceros:** Consulta [NOTICE.md](NOTICE.md) para ver las licencias de las librerías enlazadas (`SDL3`, `MuPDF`, `libarchive`, etc.) y las atribuciones de los íconos de interfaz.
