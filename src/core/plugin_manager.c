#include "plugin_manager.h"
#include <string.h>
#include <ctype.h>

#if defined(_WIN32)
    #include <windows.h>
    #define PLUGIN_EXT ".dll"
#elif defined(__APPLE__)
    #define PLUGIN_EXT ".dylib"
#else
    #define PLUGIN_EXT ".so"
#endif

#define PATH_BUFFER_SIZE 1024
#define SINGLE_EXT_SIZE 32

const char *path_get_filename(const char *filepath)
{
    if (!filepath)
        return "";
    const char *slash1 = strrchr(filepath, '/');
    const char *slash2 = strrchr(filepath, '\\');
    const char *filename = filepath;

    if (slash1 && slash1 > filename)
        filename = slash1 + 1;
    if (slash2 && slash2 > filename)
        filename = slash2 + 1;
    return filename;
}

static bool extract_clean_extension(const char *filepath, char *out_ext, size_t max_len)
{
    const char *filename = path_get_filename(filepath);
    const char *dot = strrchr(filename, '.');
    if (!dot || *(dot + 1) == '\0')
        return false;

    size_t len = strlen(dot + 1);
    if (len >= max_len)
        return false;

    for (size_t i = 0; i <= len; i++)
    {
        out_ext[i] = (char)tolower((unsigned char)dot[1 + i]);
    }
    return true;
}

static LoadedPlugin *find_plugin_by_ext(PluginManager *pm, const char *filepath)
{
    char ext[SINGLE_EXT_SIZE];
    if (!extract_clean_extension(filepath, ext, sizeof(ext)))
        return NULL;

    for (int i = 0; i < pm->count; i++)
    {
        char copy[EXT_BUFFER_SIZE];
        SDL_strlcpy(copy, pm->items[i].extensions, sizeof(copy));

        char *token = strtok(copy, ",");
        while (token)
        {
            if (strcmp(token, ext) == 0)
            {
                return &pm->items[i];
            }
            token = strtok(NULL, ",");
        }
    }
    return NULL;
}

bool plugin_manager_supports_file(PluginManager *pm, const char *filepath)
{
    if (!pm || !filepath)
        return false;
    return find_plugin_by_ext(pm, filepath) != NULL;
}

void plugin_manager_init(PluginManager *pm)
{
    if (!pm)
        return;
    pm->count = 0;

    const char *base_path = SDL_GetBasePath();
    if (!base_path)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "No se pudo obtener BasePath: %s", SDL_GetError());
        return;
    }

    char plugins_dir[PATH_BUFFER_SIZE];
    SDL_snprintf(plugins_dir, sizeof(plugins_dir), "%splugins", base_path);

#if defined(_WIN32)
    const char *pattern = "decoder_*.dll";
#else
    const char *pattern = "decoder_*.so";
#endif

    int file_count = 0;
    char **files = SDL_GlobDirectory(plugins_dir, pattern, 0, &file_count);
    if (!files)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Carpeta plugins/ no encontrada o vacia.");
        return;
    }

    // Intentar cargar plugins/anim_stream.dll (.so) de forma opcional
    char stream_path[PATH_BUFFER_SIZE];
    SDL_snprintf(stream_path, sizeof(stream_path), "%s/anim_stream" PLUGIN_EXT, plugins_dir);

    pm->anim_stream_handle = SDL_LoadObject(stream_path);
    if (pm->anim_stream_handle)
    {
        GetAnimStreamAPIFn get_api = (GetAnimStreamAPIFn)SDL_LoadFunction(pm->anim_stream_handle, "anim_stream_get_api");
        if (get_api)
        {
            pm->anim_api = get_api();
            SDL_Log("[OK] Motor de animacion cargado: anim_stream" PLUGIN_EXT);
        }
    }
    else
    {
        SDL_Log("[INFO] anim_stream no presente: las imagenes animadas se mostraran estaticas.");
    }

    for (int i = 0; i < file_count && pm->count < MAX_PLUGINS; i++)
    {
        char full_path[PATH_BUFFER_SIZE];
        SDL_snprintf(full_path, sizeof(full_path), "%s/%s", plugins_dir, files[i]);

        SDL_SharedObject *obj = SDL_LoadObject(full_path);
        if (!obj)
        {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "No se pudo cargar %s: %s", files[i], SDL_GetError());
            continue;
        }
        
        GetSupportedExtsFn get_exts = (GetSupportedExtsFn)SDL_LoadFunction(obj, "plugin_get_extensions");
        DecodeImageFn decode_fn = (DecodeImageFn)SDL_LoadFunction(obj, "plugin_decode");
        FreeImageFn free_fn = (FreeImageFn)SDL_LoadFunction(obj, "plugin_free");

        if (get_exts && decode_fn && free_fn)
        {
            LoadedPlugin *slot = &pm->items[pm->count];
            slot->handle = obj;
            slot->decode = decode_fn;
            slot->free_buffer = free_fn;
            slot->open_stream = (PluginOpenStreamFn)SDL_LoadFunction(obj, "plugin_open_stream"); // animation stream
            SDL_strlcpy(slot->extensions, get_exts(), sizeof(slot->extensions));

            SDL_Log("[OK] Plugin cargado: %s -> Formatos: (%s)", files[i], slot->extensions);
            pm->count++;
        }
        else
        {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Ignorado %s: interfaz invalida.", files[i]);
            SDL_UnloadObject(obj);
        }
    }

    SDL_free(files);
    SDL_Log("Total de decodificadores activos: %d", pm->count);
}

void plugin_manager_destroy(PluginManager *pm)
{
    if (!pm)
        return;
    for (int i = 0; i < pm->count; i++)
    {
        if (pm->items[i].handle)
        {
            SDL_UnloadObject(pm->items[i].handle);
            pm->items[i].handle = NULL;
        }
    }
    pm->count = 0;
    if (pm->anim_stream_handle)
    {
        SDL_UnloadObject(pm->anim_stream_handle);
        pm->anim_stream_handle = NULL;
        pm->anim_api = NULL;
    }
}

static SDL_Texture *decode_from_disk_path(
    PluginManager *pm,
    SDL_Renderer *renderer,
    const char *disk_path,
    int *out_w,
    int *out_h)
{
    ImageBuffer buffer = {0};
    LoadedPlugin *used_plugin = NULL;

    // Intento 1: Coincidencia directa por extensión
    LoadedPlugin *primary = find_plugin_by_ext(pm, disk_path);
    if (primary && primary->decode(disk_path, &buffer) && buffer.pixels)
    {
        used_plugin = primary;
    }
    else
    {
        // Intento 2: Respaldo probando el resto de plugins por firma interna
        for (int i = 0; i < pm->count; i++)
        {
            if (&pm->items[i] == primary)
                continue;
            if (pm->items[i].decode(disk_path, &buffer) && buffer.pixels)
            {
                used_plugin = &pm->items[i];
                break;
            }
        }
    }

    if (!used_plugin || !buffer.pixels)
    {
        return NULL;
    }

    SDL_Texture *texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STATIC,
        buffer.width,
        buffer.height);

    if (texture)
    {
        SDL_UpdateTexture(texture, NULL, buffer.pixels, buffer.pitch);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        if (out_w)
            *out_w = buffer.width;
        if (out_h)
            *out_h = buffer.height;
    }
    else
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error creando textura SDL: %s", SDL_GetError());
    }

    used_plugin->free_buffer(&buffer);
    return texture;
}

SDL_Texture *plugin_manager_load_texture_from_memory(
    PluginManager *pm,
    SDL_Renderer *renderer,
    const char *virtual_filename,
    const uint8_t *data,
    size_t size,
    int *out_w,
    int *out_h)
{
    if (!pm || !renderer || !data || size == 0)
        return NULL;

    int w = 0, h = 0;

    // 1. Intentar decodificación directa en RAM si el plugin expone plugin_decode_memory
    LoadedPlugin *primary = find_plugin_by_ext(pm, virtual_filename);
    if (primary && primary->handle)
    {
        DecodeMemoryFn mem_fn = (DecodeMemoryFn)SDL_LoadFunction(primary->handle, "plugin_decode_memory");
        if (mem_fn)
        {
            ImageBuffer buffer = {0};
            if (mem_fn(data, size, &buffer) && buffer.pixels)
            {
                SDL_Texture *tex = SDL_CreateTexture(
                    renderer,
                    SDL_PIXELFORMAT_RGBA32,
                    SDL_TEXTUREACCESS_STATIC,
                    buffer.width,
                    buffer.height);
                if (tex)
                {
                    SDL_UpdateTexture(tex, NULL, buffer.pixels, buffer.pitch);
                    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
                    if (out_w)
                        *out_w = buffer.width;
                    if (out_h)
                        *out_h = buffer.height;
                    SDL_Log("Imagen cargada (RAM): %s (%dx%d)",
                            path_get_filename(virtual_filename), buffer.width, buffer.height);
                }
                primary->free_buffer(&buffer);
                return tex;
            }
        }
    }

    // 2. Respaldo universal: escribir en ruta temporal ASCII pura (page_temp.<ext>)
    // Garantiza soporte completo de rutas UTF-8 (chino, japonés, tildes) en todos los plugins
    char ext[SINGLE_EXT_SIZE] = "bin";
    extract_clean_extension(virtual_filename, ext, sizeof(ext));

    const char *pref_dir = SDL_GetPrefPath("Manga Reader", "TempCache");
    if (!pref_dir)
        return NULL;

    char temp_path[PATH_BUFFER_SIZE];
    SDL_snprintf(temp_path, sizeof(temp_path), "%spage_temp.%s", pref_dir, ext);
    SDL_free((void *)pref_dir);

    SDL_IOStream *io = SDL_IOFromFile(temp_path, "wb");
    if (!io)
        return NULL;
    SDL_WriteIO(io, data, size);
    SDL_CloseIO(io);

    SDL_Texture *tex = decode_from_disk_path(pm, renderer, temp_path, &w, &h);
    SDL_RemovePath(temp_path);

    if (tex)
    {
        if (out_w)
            *out_w = w;
        if (out_h)
            *out_h = h;
        SDL_Log("Imagen cargada: %s (%dx%d)", path_get_filename(virtual_filename), w, h);
    }
    else
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "No se pudo decodificar: %s",
                     path_get_filename(virtual_filename));
    }

    return tex;
}

SDL_Texture *plugin_manager_load_texture(
    PluginManager *pm,
    SDL_Renderer *renderer,
    const char *filepath,
    int *out_w,
    int *out_h)
{
    if (!pm || !renderer || !filepath)
        return NULL;

    // SDL_LoadFile soporta rutas UTF-8 (chino, japonés, emojis, tildes) nativamente en Windows y Linux
    size_t file_size = 0;
    void *file_data = SDL_LoadFile(filepath, &file_size);
    if (!file_data || file_size == 0)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Error leyendo archivo (UTF-8): %s -> %s",
                     filepath, SDL_GetError());
        if (file_data)
            SDL_free(file_data);
        return NULL;
    }

    SDL_Texture *tex = plugin_manager_load_texture_from_memory(
        pm, renderer, filepath, (const uint8_t *)file_data, file_size, out_w, out_h);

    SDL_free(file_data);
    return tex;
}
const char *plugin_manager_detect_magic_ext(const uint8_t *data, size_t size)
{
    if (!data || size < 12)
        return NULL;

    // PNG: 89 50 4E 47 0D 0A 1A 0A
    if (memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0)
        return "png";

    // JPEG: FF D8 FF
    if (data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF)
        return "jpg";

    // WebP: "RIFF" .... "WEBP"
    if (memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WEBP", 4) == 0)
        return "webp";

    // GIF: "GIF87a" o "GIF89a"
    if (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0)
        return "gif";

    // BMP: "BM"
    if (data[0] == 'B' && data[1] == 'M')
        return "bmp";

    // TIFF: "II*\0" (little-endian) o "MM\0*" (big-endian)
    if ((data[0] == 'I' && data[1] == 'I' && data[2] == 0x2A && data[3] == 0x00) ||
        (data[0] == 'M' && data[1] == 'M' && data[2] == 0x00 && data[3] == 0x2A))
        return "tiff";

    // JPEG XL: codestream (FF 0A) o contenedor ISOBMFF (00 00 00 0C 4A 58 4C 20)
    if ((data[0] == 0xFF && data[1] == 0x0A) ||
        memcmp(data, "\x00\x00\x00\x0C\x4A\x58\x4C\x20", 8) == 0)
        return "jxl";

    // AVIF: caja ISOBMFF "ftypavif" o "ftypavis" en bytes 4..11
    if (memcmp(data + 4, "ftypavif", 8) == 0 || memcmp(data + 4, "ftypavis", 8) == 0)
        return "avif";

    return NULL; // No es ninguno de los 8 formatos soportados (archivo corrupto o basura)
}

// Implementación de los helpers:
AnimStreamPlayer* plugin_manager_open_stream_from_memory(
    PluginManager *pm,
    const char *virtual_filename,
    const uint8_t *data,
    size_t size
) {
    if (!pm || !pm->anim_api || !virtual_filename || !data || size == 0) return NULL;

    LoadedPlugin *primary = find_plugin_by_ext(pm, virtual_filename);
    if (primary && primary->open_stream) {
        return primary->open_stream(pm->anim_api, data, size);
    }
    return NULL;
}

AnimStreamPlayer* plugin_manager_open_stream_from_file(
    PluginManager *pm,
    const char *filepath
) {
    if (!pm || !pm->anim_api || !filepath) return NULL;

    LoadedPlugin *primary = find_plugin_by_ext(pm, filepath);
    if (!primary || !primary->open_stream) return NULL;

    size_t size = 0;
    void *data = SDL_LoadFile(filepath, &size);
    if (!data || size == 0) {
        if (data) SDL_free(data);
        return NULL;
    }

    AnimStreamPlayer *player = primary->open_stream(pm->anim_api, (const uint8_t *)data, size);
    SDL_free(data);
    return player;
}