#include "app/linux_integration.h"
#include "ui/browser_overlay.h"
#include "version.h"
#if defined LINUX_OS

#include <SDL3/SDL.h>

/* Ejecuta un comando sin abrir una shell y limpia comillas o saltos de línea */
static bool run_sdl_process(const char *const *args, char *out, size_t out_size, bool strip_quotes)
{
    SDL_PropertiesID props = SDL_CreateProperties();
    if (!props)
        return false;

    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);

    SDL_Process *proc = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!proc)
        return false;

    size_t bytes_read = 0;
    int exit_code = -1;
    char *raw = (char *)SDL_ReadProcess(proc, &bytes_read, &exit_code);
    SDL_DestroyProcess(proc);

    if (!raw || exit_code != 0 || bytes_read == 0)
    {
        SDL_free(raw);
        return false;
    }

    size_t j = 0;
    for (size_t i = 0; i < bytes_read && j < (out_size - 1); i++)
    {
        char c = raw[i];
        if (c == '\n' || c == '\r')
            continue;
        if (strip_quotes && c == '\'')
            continue;
        out[j++] = c;
    }
    out[j] = '\0';

    SDL_free(raw);
    return j > 0;
}

/* Separa "Cantarell 11" -> familia: "Cantarell", tamaño: 11.0f */
static void parse_font_string(const char *raw, char *family, size_t fam_size, float *pt_size)
{
    SDL_strlcpy(family, raw, fam_size);
    if (pt_size)
        *pt_size = 12.0f;

    char *last_space = SDL_strrchr(family, ' ');
    if (last_space && SDL_isdigit((unsigned char)*(last_space + 1)))
    {
        if (pt_size)
            *pt_size = (float)SDL_atof(last_space + 1);
        *last_space = '\0';
    }
}

/* Detecta la familia y tamaño configurados en el entorno de escritorio activo */
static void get_desktop_font_preference(char *family, size_t fam_size, float *pt_size)
{
    const char *desktop = SDL_getenv("XDG_CURRENT_DESKTOP");
    char raw[256] = {0};
    bool found = false;

    if (pt_size)
        *pt_size = 12.0f;

    if (desktop && desktop[0] != '\0')
    {
        if (SDL_strcasestr(desktop, "GNOME") || SDL_strcasestr(desktop, "Unity"))
        {
            const char *args[] = {"gsettings", "get", "org.gnome.desktop.interface", "font-name", NULL};
            found = run_sdl_process(args, raw, sizeof(raw), true);
        }
        else if (SDL_strcasestr(desktop, "XFCE"))
        {
            const char *args[] = {"xfconf-query", "-c", "xsettings", "-p", "/Gtk/FontName", NULL};
            found = run_sdl_process(args, raw, sizeof(raw), true);
        }
        else if (SDL_strcasestr(desktop, "Cinnamon"))
        {
            const char *args[] = {"gsettings", "get", "org.cinnamon.desktop.interface", "font-name", NULL};
            found = run_sdl_process(args, raw, sizeof(raw), true);
        }
        else if (SDL_strcasestr(desktop, "MATE"))
        {
            const char *args[] = {"gsettings", "get", "org.mate.interface", "font-name", NULL};
            found = run_sdl_process(args, raw, sizeof(raw), true);
        }
        else if (SDL_strcasestr(desktop, "KDE"))
        {
            const char *args6[] = {"kreadconfig6", "--file", "kdeglobals", "--group", "General", "--key", "font", NULL};
            const char *args5[] = {"kreadconfig5", "--file", "kdeglobals", "--group", "General", "--key", "font", NULL};

            if (run_sdl_process(args6, raw, sizeof(raw), true) ||
                run_sdl_process(args5, raw, sizeof(raw), true))
            {
                char *comma = SDL_strchr(raw, ',');
                if (comma)
                {
                    *comma = '\0';
                    if (pt_size)
                        *pt_size = (float)SDL_atof(comma + 1);
                    SDL_strlcpy(family, raw, fam_size);
                    return;
                }
            }
        }
    }

    if (found)
        parse_font_string(raw, family, fam_size, pt_size);
    else
        SDL_strlcpy(family, "sans-serif", fam_size);
}

/*
 * Obtiene la ruta física (.ttf/.otf) de la fuente preferida del escritorio.
 * - out_path: búfer de destino (ej. char path[BROWSER_MAX_PATH]).
 * - out_size: tamaño del búfer (sizeof(path)).
 * - out_pt_size: opcional (puede ser NULL), devuelve el tamaño en puntos del sistema.
 * Retorna out_path si tuvo éxito, o NULL si no se encontró ninguna fuente válida.
 */
bool linux_get_desktop_font_path(char *out_path, size_t out_size, float *out_pt_size)
{
    if (!out_path || out_size == 0)
        return false;

    out_path[0] = '\0';

    char family[128];
    get_desktop_font_preference(family, sizeof(family), out_pt_size);

    /* 1. Resolver con fc-match -f "%{file}" (compatible con todas las distros con fontconfig) */
    const char *fc_args[] = {"fc-match", "-f", "%{file}", family, NULL};
    if (run_sdl_process(fc_args, out_path, out_size, false))
    {
        SDL_PathInfo info;
        if (SDL_GetPathInfo(out_path, &info))
            return true;
    }

    /* 2. Respaldo directo en disco si fc-match no está disponible */
    static const char *const fallback_fonts[] = {
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", /* Debian / Ubuntu */
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",          /* Arch / Fedora */
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",     /* Debian / Ubuntu */
        "/usr/share/fonts/TTF/DejaVuSans.ttf",                 /* Arch */
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",   /* Fedora / RHEL */
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"};

    for (size_t i = 0; i < SDL_arraysize(fallback_fonts); i++)
    {
        SDL_PathInfo info;
        if (SDL_GetPathInfo(fallback_fonts[i], &info))
        {
            SDL_strlcpy(out_path, fallback_fonts[i], out_size);
            return true;
        }
    }

    return false;
}

/*
 * Obtiene la ruta física (.ttf/.otf/.ttc) de una fuente con soporte CJK (japonés/chino)
 * usando SDL_Process + fc-match, con respaldo a rutas habituales entre distros.
 */
bool linux_get_cjk_font_path(char *out_path, size_t out_size)
{
    if (!out_path || out_size == 0)
        return false;

    out_path[0] = '\0';

    /* 1. Consultar dinámicamente vía fc-match por idioma japonés y chino */
    const char *queries[] = {":lang=ja", ":lang=zh", NULL};
    for (int i = 0; queries[i] != NULL; i++)
    {
        const char *fc_args[] = {"fc-match", "-f", "%{file}", queries[i], NULL};
        if (run_sdl_process(fc_args, out_path, out_size, false))
        {
            SDL_PathInfo info;
            if (SDL_GetPathInfo(out_path, &info))
                return true;
        }
    }

    /* 2. Respaldo directo si fc-match no está disponible */
    static const char *const cjk_fallbacks[] = {
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",        /* Arch */
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",   /* Debian / Ubuntu */
        "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc", /* Fedora / RHEL */
        "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
        "/usr/share/fonts/wenquanyi/wqy-zenhei/wqy-zenhei.ttc"};

    for (size_t i = 0; i < SDL_arraysize(cjk_fallbacks); i++)
    {
        SDL_PathInfo info;
        if (SDL_GetPathInfo(cjk_fallbacks[i], &info))
        {
            SDL_strlcpy(out_path, cjk_fallbacks[i], out_size);
            return true;
        }
    }

    out_path[0] = '\0';
    return false;
}

static void setup_desktop_icon_and_entry(const char *src_icon_path)
{
    const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    if (!home || home[0] == '\0')
        return;

    /* 1. Instalar icono en ~/.local/share/icons/hicolor/256x256/apps/manga-reader.png */
    char icon_dir[BROWSER_MAX_PATH];
    char dst_icon[BROWSER_MAX_PATH];
    char hicolor_dir[BROWSER_MAX_PATH];
    SDL_snprintf(hicolor_dir, sizeof(hicolor_dir), "%s.local/share/icons/hicolor", home);
    SDL_snprintf(icon_dir, sizeof(icon_dir), "%s/256x256/apps", hicolor_dir);
    SDL_snprintf(dst_icon, sizeof(dst_icon), "%s/manga-reader.png", icon_dir);

    SDL_PathInfo info;
    if (!SDL_GetPathInfo(dst_icon, &info))
    {
        size_t sz = 0;
        void *data = SDL_LoadFile(src_icon_path, &sz);
        if (data && sz > 0)
        {
            if (SDL_CreateDirectory(icon_dir))
                SDL_SaveFile(dst_icon, data, sz);
        }
        if (data)
            SDL_free(data);
    }

    /* 2. Si corre como AppImage, registrar/actualizar el .desktop en el menú */
    const char *appimage_path = SDL_getenv("APPIMAGE");
    if (appimage_path && appimage_path[0] != '\0')
    {
        char apps_dir[BROWSER_MAX_PATH];
        char desktop_file[BROWSER_MAX_PATH];
        SDL_snprintf(apps_dir, sizeof(apps_dir), "%s/.local/share/applications", home);
        SDL_snprintf(desktop_file, sizeof(desktop_file), "%s/manga-reader.desktop", apps_dir);

        if (SDL_CreateDirectory(apps_dir))
        {
            char content[1024];
            int len = SDL_snprintf(content, sizeof(content),
                                   "[Desktop Entry]\n"
                                   "Type=Application\n"
                                   "Name=Manga Reader\n"
                                   "Comment=Visor portable de manga, comics y libros electronicos v%s \n"
                                   "X-AppImage-Version=%s\n"
                                   "Exec=%s %%U\n"
                                   "Icon=%s\n"
                                   "Path=%s\n"
                                   "Terminal=false\n"
                                   "Categories=Graphics;Viewer;\n"
                                   "MimeType=application/vnd.comicbook+zip;application/vnd.comicbook-rar;application/pdf;application/epub+zip;\n"
                                   "StartupWMClass=manga_reader\n",
                                   APP_VERSION_STRING, APP_VERSION_STRING,appimage_path, dst_icon,appimage_path);
            if (len > 0 && (size_t)len < sizeof(content))
                SDL_SaveFile(desktop_file, content, (size_t)len);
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
#endif /* LINUX_OS */
