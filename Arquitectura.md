Manga Reader/
├── CMakeLists.txt                  # Actualizado con las subcarpetas de src/
├── include/                        # Contratos / Interfaces públicas de plugins
│   ├── image_plugin.h
│   └── archive_plugin.h
├── decoders/                       # Implementaciones de plugins de imagen
├── archives/                       # Implementaciones de plugins de contenedores
└── src/
    ├── main.c                      # [Bootstrap] Solo inicia SDL, el AppController y corre el loop
    ├── app/                        # [Controller / Orquestador]
    │   ├── app_controller.h        # Estado global de la app (reemplaza variables sueltas en main)
    │   └── app_controller.c        # Despacho de eventos, apertura de rutas y coordinación
    ├── core/                       # [Services / Infraestructura]
    │   ├── plugin_manager.h/.c     # Carga dinámica de decoders
    │   ├── archive_manager.h/.c    # Carga dinámica de contenedores
    │   ├── gallery_manager.h/.c    # Modelo de tomo/carpeta y navegación
    │   └── prefetch_manager.h/.c   # Worker multihilo de precarga en RAM
    └── ui/                         # [Views / Presentación]
        ├── viewport.h/.c           # Cámara, zoom, pan y fullscreen
        ├── page_renderer.h/.c      # [NUEVO] Renderizado 1P / 2P, orden Manga y título de ventana
        └── browser_overlay.h/.c    # Mini explorador de archivos superpuesto
