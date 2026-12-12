#include <stdio.h>
#include <SDL3/SDL.h>
#include "platform.h"

static bool ejecutar_comando(const char * const *args) {
    SDL_Process *proc = SDL_CreateProcess(args, false);
    if (!proc) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error al crear proceso: %s", SDL_GetError());
        return false;
    }

    int exitcode = 0;
    bool ok = SDL_WaitProcess(proc, true, &exitcode) && (exitcode == 0);
    SDL_DestroyProcess(proc);
    return ok;
}

bool crear_acceso_directo_sdl3(const char *nombre, const char *ejecutable) {
    /* 1. Obtener la carpeta del escritorio de forma multiplataforma */
    const char *desktop = SDL_GetUserFolder(SDL_FOLDER_DESKTOP);
    if (!desktop) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "No se encontró el escritorio: %s", SDL_GetError());
        return false;
    }

    char ruta_destino[1024];

#if defined(SDL_PLATFORM_WINDOWS)
    SDL_snprintf(ruta_destino, sizeof(ruta_destino), "%s%s.lnk", desktop, nombre);

    char ps_script[2048];
    SDL_snprintf(ps_script, sizeof(ps_script),
                 "$s=(New-Object -COM WScript.Shell).CreateShortcut('%s');"
                 "$s.TargetPath='%s';"
                 "$s.Save()",
                 ruta_destino, ejecutable);

    const char *args[] = { "powershell", "-NoProfile", "-Command", ps_script, NULL };
    return ejecutar_comando(args);

#elif defined(SDL_PLATFORM_MACOS)
    SDL_snprintf(ruta_destino, sizeof(ruta_destino), "%s%s.command", desktop, nombre);

    char contenido[2048];
    int len = SDL_snprintf(contenido, sizeof(contenido), "#!/bin/bash\nexec \"%s\" \"$@\"\n", ejecutable);

    if (!SDL_SaveFile(ruta_destino, contenido, (size_t)len)) {
        return false;
    }

    const char *args[] = { "chmod", "+x", ruta_destino, NULL };
    return ejecutar_comando(args);

#elif LINUX_OS
    SDL_snprintf(ruta_destino, sizeof(ruta_destino), "%s%s.desktop", desktop, nombre);

    char contenido[2048];
    int len = SDL_snprintf(contenido, sizeof(contenido),
                           "[Desktop Entry]\n"
                           "Type=Application\n"
                           "Name=%s\n"
                           "Exec=%s\n"
                           "Terminal=false\n",
                           nombre, ejecutable);

    if (!SDL_SaveFile(ruta_destino, contenido, (size_t)len)) {
        return false;
    }

    const char *args[] = { "chmod", "+x", ruta_destino, NULL };
    return ejecutar_comando(args);

#else
    SDL_SetError("Plataforma no soportada para accesos directos");
    return false;
#endif
}

bool CreateDesktopLinks(char *current_app_path) {
    

    /* SDL_GetBasePath() sirve si quieres apuntar a tu propio ejecutable */
    if (current_app_path==NULL||current_app_path[0]=='\0')
    {
        return false;
    }
    

    if (crear_acceso_directo_sdl3("MiJuego", current_app_path)) {
        SDL_Log("Acceso directo creado con éxito.");
    } else {
        SDL_Log("Fallo al crear acceso directo: %s", SDL_GetError());
    }

    SDL_Quit();
    return 0;
}
