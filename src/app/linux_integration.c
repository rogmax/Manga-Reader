#include "app/linux_integration.h"
#include "ui/browser_overlay.h"
#ifdef __linux__
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static void ensure_dir_recursive(const char *dir_path)
{
    char tmp[BROWSER_MAX_PATH];
    SDL_strlcpy(tmp, dir_path, sizeof(tmp));
    size_t len = strlen(tmp);
    if (len > 0 && tmp[len - 1] == '/')
        tmp[len - 1] = '\0';

    for (char *p = tmp + 1; *p; p++)
    {
        if (*p == '/')
        {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

static void setup_desktop_icon_and_entry(const char *src_icon_path)
{
    const char *home = SDL_getenv("HOME");
    if (!home || home[0] == '\0')
        return;

    // 1. Instalar icono en ~/.local/share/icons/hicolor/256x256/apps/manga-reader.png (solo si no existe)
    char icon_dir[BROWSER_MAX_PATH];
    char dst_icon[BROWSER_MAX_PATH];
    SDL_snprintf(icon_dir, sizeof(icon_dir), "%s/.local/share/icons/hicolor/256x256/apps", home);
    SDL_snprintf(dst_icon, sizeof(dst_icon), "%s/manga-reader.png", icon_dir);

    SDL_PathInfo info;
    if (!SDL_GetPathInfo(dst_icon, &info))
    {
        size_t sz = 0;
        void *data = SDL_LoadFile(src_icon_path, &sz);
        if (data && sz > 0)
        {
            ensure_dir_recursive(icon_dir);
            FILE *f = fopen(dst_icon, "wb");
            if (f)
            {
                fwrite(data, 1, sz, f);
                fclose(f);
            }
        }
        if (data)
            SDL_free(data);
    }

    // 2. Si corre como AppImage, registrar/actualizar el .desktop en el menu de aplicaciones
    const char *appimage_path = SDL_getenv("APPIMAGE");
    if (appimage_path && appimage_path[0] != '\0')
    {
        char apps_dir[BROWSER_MAX_PATH];
        char desktop_file[BROWSER_MAX_PATH];
        SDL_snprintf(apps_dir, sizeof(apps_dir), "%s/.local/share/applications", home);
        SDL_snprintf(desktop_file, sizeof(desktop_file), "%s/manga-reader.desktop", apps_dir);

        ensure_dir_recursive(apps_dir);
        FILE *df = fopen(desktop_file, "wb");
        if (df)
        {
            fprintf(df,
                "[Desktop Entry]\n"
                "Type=Application\n"
                "Name=Manga Reader\n"
                "Comment=Visor portable de manga, comics y libros electronicos\n"
                "Exec=\"%s\" %%f\n"
                "Icon=manga-reader\n"
                "Terminal=false\n"
                "Categories=Graphics;Viewer;\n"
                "MimeType=application/vnd.comicbook+zip;application/vnd.comicbook-rar;application/pdf;application/epub+zip;\n"
                "StartupWMClass=manga_reader\n",
                appimage_path);
            fclose(df);
        }
    }
}

void linux_integration_init(SDL_Window *window, PluginManager *pm)
{
    if (!window || !pm)
        return;

    const char *base = SDL_GetBasePath();
    if (!base)
        return;

    char icon_path[BROWSER_MAX_PATH];
    SDL_snprintf(icon_path, sizeof(icon_path), "%sassets/icon.png", base);

    setup_desktop_icon_and_entry(icon_path);

    for (int i = 0; i < pm->count; i++)
    {
        if (pm->items[i].handle && SDL_strcasestr(pm->items[i].extensions, "png") != NULL)
        {
            ImageBuffer img = {0};
            if (pm->items[i].decode(icon_path, &img) && img.pixels)
            {
                SDL_Surface *surf = SDL_CreateSurfaceFrom(
                    img.width, img.height,
                    SDL_PIXELFORMAT_RGBA32,
                    img.pixels, img.pitch);
                if (surf)
                {
                    SDL_SetWindowIcon(window, surf);
                    SDL_DestroySurface(surf);
                }
                pm->items[i].free_buffer(&img);
                break;
            }
        }
    }
}
#endif /* __linux__ */
