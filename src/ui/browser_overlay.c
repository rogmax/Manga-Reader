#include "browser_overlay.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static int natural_str_cmp(const char *s1, const char *s2)
{
    while (*s1 && *s2)
    {
        if (isdigit((unsigned char)*s1) && isdigit((unsigned char)*s2))
        {
            char *end1 = NULL;
            char *end2 = NULL;
            unsigned long num1 = strtoul(s1, &end1, 10);
            unsigned long num2 = strtoul(s2, &end2, 10);
            if (num1 != num2)
                return (num1 < num2) ? -1 : 1;
            s1 = end1;
            s2 = end2;
        }
        else
        {
            int c1 = tolower((unsigned char)*s1);
            int c2 = tolower((unsigned char)*s2);
            if (c1 != c2)
                return c1 - c2;
            s1++;
            s2++;
        }
    }
    return (unsigned char)*s1 - (unsigned char)*s2;
}

static int compare_browser_entries(const void *a, const void *b)
{
    const BrowserEntry *ea = (const BrowserEntry *)a;
    const BrowserEntry *eb = (const BrowserEntry *)b;

    if (ea->type == ENTRY_PARENT_DIR)
        return -1;
    if (eb->type == ENTRY_PARENT_DIR)
        return 1;

    // Carpetas primero, luego archivos (tomos e imágenes)
    bool a_is_dir = (ea->type == ENTRY_DIRECTORY);
    bool b_is_dir = (eb->type == ENTRY_DIRECTORY);
    if (a_is_dir != b_is_dir)
    {
        return a_is_dir ? -1 : 1;
    }

    return natural_str_cmp(ea->name, eb->name);
}

static void clean_path_slashes(char *path)
{
    size_t len = strlen(path);
    while (len > 1 && (path[len - 1] == '/' || path[len - 1] == '\\'))
    {
        if (len == 3 && path[1] == ':')
            break;
        path[len - 1] = '\0';
        len--;
    }
}

static void get_parent_directory(const char *path, char *out_parent, size_t max_len)
{
    char temp[BROWSER_MAX_PATH];
    SDL_strlcpy(temp, path, sizeof(temp));
    clean_path_slashes(temp);

    const char *slash1 = strrchr(temp, '/');
    const char *slash2 = strrchr(temp, '\\');
    const char *last_slash = (slash1 > slash2) ? slash1 : slash2;

    if (!last_slash)
    {
        SDL_strlcpy(out_parent, ".", max_len);
        return;
    }

    size_t len = (size_t)(last_slash - temp);
    if (len == 2 && temp[1] == ':')
    {
        len = 3; // Conservar "C:/"
    }
    else if (len == 0)
    {
        len = 1; // Conservar "/"
    }

    if (len >= max_len)
        len = max_len - 1;
    memcpy(out_parent, temp, len);
    out_parent[len] = '\0';
}

static void free_entries(BrowserOverlay *bo)
{
    if (bo->entries)
    {
        free(bo->entries);
        bo->entries = NULL;
    }
    bo->count = 0;
    bo->selected_index = 0;
    bo->scroll_offset = 0;
}

void browser_init(BrowserOverlay *bo, const PluginManager *pm, const ArchiveManager *am)
{
    if (!bo)
        return;
    memset(bo, 0, sizeof(BrowserOverlay));
    bo->pm = pm;
    bo->am = am;

    const char *home = SDL_GetUserFolder(SDL_FOLDER_PICTURES);
    if (!home)
        home = SDL_GetUserFolder(SDL_FOLDER_HOME);
    if (home)
    {
        SDL_strlcpy(bo->current_dir, home, sizeof(bo->current_dir));
        clean_path_slashes(bo->current_dir);
    }
    else
    {
        SDL_strlcpy(bo->current_dir, ".", sizeof(bo->current_dir));
    }
}

void browser_destroy(BrowserOverlay *bo)
{
    if (!bo)
        return;
    free_entries(bo);
    bo->is_open = false;
}

void browser_set_directory(BrowserOverlay *bo, const char *dir_path)
{
    if (!bo || !dir_path || dir_path[0] == '\0')
        return;

    char target_dir[BROWSER_MAX_PATH];
    SDL_PathInfo info;
    if (SDL_GetPathInfo(dir_path, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
    {
        SDL_strlcpy(target_dir, dir_path, sizeof(target_dir));
        clean_path_slashes(target_dir);
    }
    else
    {
        get_parent_directory(dir_path, target_dir, sizeof(target_dir));
    }

    int raw_count = 0;
    char **items = SDL_GlobDirectory(target_dir, "*", 0, &raw_count);

    free_entries(bo);
    SDL_strlcpy(bo->current_dir, target_dir, sizeof(bo->current_dir));

    int capacity = raw_count + 2;
    bo->entries = (BrowserEntry *)calloc((size_t)capacity, sizeof(BrowserEntry));
    if (!bo->entries)
    {
        if (items)
            SDL_free(items);
        return;
    }

    int idx = 0;

    // Añadir entrada ".." para subir de nivel
    char parent_dir[BROWSER_MAX_PATH];
    get_parent_directory(bo->current_dir, parent_dir, sizeof(parent_dir));
    if (strcmp(parent_dir, bo->current_dir) != 0)
    {
        SDL_strlcpy(bo->entries[idx].name, ".. (Subir carpeta)", sizeof(bo->entries[idx].name));
        SDL_strlcpy(bo->entries[idx].full_path, parent_dir, sizeof(bo->entries[idx].full_path));
        bo->entries[idx].type = ENTRY_PARENT_DIR;
        idx++;
    }

    if (items)
    {
        bool is_drive_root = (strlen(bo->current_dir) == 3 && bo->current_dir[1] == ':');
        for (int i = 0; i < raw_count; i++)
        {
            if (items[i][0] == '.')
                continue; // Ignorar ocultos

            char full[BROWSER_MAX_PATH];
            if (is_drive_root)
            {
                SDL_snprintf(full, sizeof(full), "%s%s", bo->current_dir, items[i]);
            }
            else
            {
                SDL_snprintf(full, sizeof(full), "%s/%s", bo->current_dir, items[i]);
            }

            SDL_PathInfo item_info;
            if (!SDL_GetPathInfo(full, &item_info))
                continue;

            BrowserEntryType type;
            if (item_info.type == SDL_PATHTYPE_DIRECTORY)
            {
                type = ENTRY_DIRECTORY;
            }
            else if (item_info.type == SDL_PATHTYPE_FILE)
            {
                if (bo->am && archive_manager_supports_file(bo->am, items[i]))
                {
                    type = ENTRY_ARCHIVE;
                }
                else if (bo->pm && plugin_manager_supports_file((PluginManager *)bo->pm, items[i]))
                {
                    type = ENTRY_IMAGE;
                }
                else
                {
                    continue; // Filtrar archivos no soportados
                }
            }
            else
            {
                continue;
            }

            SDL_strlcpy(bo->entries[idx].name, items[i], sizeof(bo->entries[idx].name));
            SDL_strlcpy(bo->entries[idx].full_path, full, sizeof(bo->entries[idx].full_path));
            bo->entries[idx].type = type;
            idx++;
        }
        SDL_free(items);
    }

    bo->count = idx;
    if (bo->count > 1)
    {
        qsort(bo->entries, (size_t)bo->count, sizeof(BrowserEntry), compare_browser_entries);
    }
}

void browser_toggle(BrowserOverlay *bo, const char *reference_path)
{
    if (!bo)
        return;
    bo->is_open = !bo->is_open;
    if (bo->is_open)
    {
        if (reference_path && reference_path[0] != '\0')
        {
            browser_set_directory(bo, reference_path);
            // Resaltar el archivo/carpeta actual en la lista
            const char *ref_name = path_get_filename(reference_path);
            for (int i = 0; i < bo->count; i++)
            {
                if (SDL_strcasecmp(bo->entries[i].name, ref_name) == 0)
                {
                    bo->selected_index = i;
                    break;
                }
            }
        }
        else
        {
            browser_set_directory(bo, bo->current_dir);
        }
    }
}

static void clamp_selection(BrowserOverlay *bo, int visible_rows)
{
    if (bo->count <= 0)
    {
        bo->selected_index = 0;
        bo->scroll_offset = 0;
        return;
    }
    if (bo->selected_index < 0)
        bo->selected_index = 0;
    if (bo->selected_index >= bo->count)
        bo->selected_index = bo->count - 1;

    if (visible_rows < 1)
        visible_rows = 10;
    if (bo->selected_index < bo->scroll_offset)
    {
        bo->scroll_offset = bo->selected_index;
    }
    else if (bo->selected_index >= bo->scroll_offset + visible_rows)
    {
        bo->scroll_offset = bo->selected_index - visible_rows + 1;
    }
}

bool browser_handle_event(
    BrowserOverlay *bo,
    const SDL_Event *event,
    SDL_Window *window,
    char *out_selected_path,
    size_t max_len)
{
    if (!bo || !bo->is_open || !event)
        return false;

    int win_w = 0, win_h = 0;
    SDL_GetWindowSizeInPixels(window, &win_w, &win_h);
    int panel_h = (int)(win_h * 0.80f);
    int visible_rows = (panel_h - 90) / 26;
    if (visible_rows < 5)
        visible_rows = 5;

    switch (event->type)
    {
    case SDL_EVENT_KEY_DOWN:
    {
        switch (event->key.key)
        {
        case SDLK_ESCAPE:
        case SDLK_TAB:
            bo->is_open = false;
            return false;

        case SDLK_UP:
            bo->selected_index--;
            clamp_selection(bo, visible_rows);
            return false;

        case SDLK_DOWN:
            bo->selected_index++;
            clamp_selection(bo, visible_rows);
            return false;

        case SDLK_BACKSPACE:
        {
            char parent[BROWSER_MAX_PATH];
            get_parent_directory(bo->current_dir, parent, sizeof(parent));
            browser_set_directory(bo, parent);
            return false;
        }

        // Espacio sobre una carpeta la abre directamente para leerla como galería
        case SDLK_SPACE:
        {
            if (bo->count > 0 && bo->entries[bo->selected_index].type == ENTRY_DIRECTORY)
            {
                SDL_strlcpy(out_selected_path, bo->entries[bo->selected_index].full_path, max_len);
                bo->is_open = false;
                return true;
            }
            break;
        }

        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        {
            if (bo->count <= 0)
                return false;
            BrowserEntry *sel = &bo->entries[bo->selected_index];
            if (sel->type == ENTRY_PARENT_DIR || sel->type == ENTRY_DIRECTORY)
            {
                browser_set_directory(bo, sel->full_path);
                return false;
            }
            else
            {
                SDL_strlcpy(out_selected_path, sel->full_path, max_len);
                bo->is_open = false;
                return true;
            }
        }
        }
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL:
    {
        if (event->wheel.y > 0)
            bo->selected_index -= 3;
        else if (event->wheel.y < 0)
            bo->selected_index += 3;
        clamp_selection(bo, visible_rows);
        return false;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    {
        if (event->button.button == SDL_BUTTON_LEFT && bo->count > 0)
        {
            float panel_x = win_w * 0.10f;
            float panel_y = win_h * 0.10f;
            float panel_w = win_w * 0.80f;
            float list_y = panel_y + 58.0f;
            float mx = event->button.x;
            float my = event->button.y;
            // Clic fuera del panel cierra el explorador
            if (mx < panel_x || mx > panel_x + panel_w || my < panel_y || my > panel_y + panel_h)
            {
                bo->is_open = false;
                return false;
            }
            int clicked_row = (int)((my - list_y) / 26.0f);
            int target_idx = bo->scroll_offset + clicked_row;
            if (clicked_row >= 0 && target_idx >= 0 && target_idx < bo->count)
            {
                bo->selected_index = target_idx;
                BrowserEntry *sel = &bo->entries[target_idx];
                if (sel->type == ENTRY_PARENT_DIR || sel->type == ENTRY_DIRECTORY)
                {
                    browser_set_directory(bo, sel->full_path);
                }
                else
                {
                    SDL_strlcpy(out_selected_path, sel->full_path, max_len);
                    bo->is_open = false;
                    return true;
                }
            }
        }
        break;
    }
    }
    return false;
}
void browser_render(const BrowserOverlay *bo, SDL_Renderer *renderer, int win_w, int win_h)
{
    if (!bo || !bo->is_open || !renderer)
        return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    // Fondo oscurecido translúcido
    SDL_SetRenderDrawColor(renderer, 10, 10, 14, 210);
    SDL_FRect backdrop = {0.0f, 0.0f, (float)win_w, (float)win_h};
    SDL_RenderFillRect(renderer, &backdrop);
    // Panel central del explorador
    SDL_FRect panel = {
        .x = win_w * 0.10f,
        .y = win_h * 0.10f,
        .w = win_w * 0.80f,
        .h = win_h * 0.80f};
    SDL_SetRenderDrawColor(renderer, 28, 30, 38, 245);
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawColor(renderer, 95, 130, 210, 255);
    SDL_RenderRect(renderer, &panel);
    // Cabecera con ruta actual
    SDL_SetRenderDrawColor(renderer, 42, 46, 58, 255);
    SDL_FRect header = {panel.x + 1.0f, panel.y + 1.0f, panel.w - 2.0f, 46.0f};
    SDL_RenderFillRect(renderer, &header);
    SDL_SetRenderDrawColor(renderer, 235, 240, 255, 255);
    char header_text[BROWSER_MAX_PATH + 32];
    SDL_snprintf(header_text, sizeof(header_text), "EXPLORADOR: %s", bo->current_dir);
    SDL_RenderDebugText(renderer, panel.x + 14.0f, panel.y + 12.0f, header_text);
    SDL_SetRenderDrawColor(renderer, 160, 175, 200, 255);
    SDL_RenderDebugText(renderer, panel.x + 14.0f, panel.y + 28.0f,
                        "[Enter/Clic] Abrir  [Espacio] Leer carpeta  [Backspace] Subir  [Tab/Esc] Cerrar");
    // Lista de entradas
    float list_y = panel.y + 58.0f;
    float row_h = 26.0f;
    int visible_rows = (int)((panel.h - 70.0f) / row_h);
    if (visible_rows < 1)
        visible_rows = 1;
    for (int i = 0; i < visible_rows && (bo->scroll_offset + i) < bo->count; i++)
    {
        int idx = bo->scroll_offset + i;
        const BrowserEntry *e = &bo->entries[idx];
        float y = list_y + (float)i * row_h;
        if (idx == bo->selected_index)
        {
            SDL_SetRenderDrawColor(renderer, 65, 105, 185, 230);
            SDL_FRect sel_rect = {panel.x + 8.0f, y - 3.0f, panel.w - 16.0f, row_h - 2.0f};
            SDL_RenderFillRect(renderer, &sel_rect);
        }
        const char *tag = "[IMG] ";
        if (e->type == ENTRY_PARENT_DIR)
        {
            SDL_SetRenderDrawColor(renderer, 255, 210, 120, 255);
            tag = "[UP]  ";
        }
        else if (e->type == ENTRY_DIRECTORY)
        {
            SDL_SetRenderDrawColor(renderer, 130, 215, 255, 255);
            tag = "[DIR] ";
        }
        else if (e->type == ENTRY_ARCHIVE)
        {
            SDL_SetRenderDrawColor(renderer, 160, 245, 175, 255);
            tag = "[TOMO]";
        }
        else
        {
            SDL_SetRenderDrawColor(renderer, 230, 230, 235, 255);
        }
        char line[320];
        SDL_snprintf(line, sizeof(line), "%s %s", tag, e->name);
        SDL_RenderDebugText(renderer, panel.x + 16.0f, y + 4.0f, line);
    }
}
bool browser_step_sibling(
    BrowserOverlay *bo,
    const char *current_item_path,
    int delta,
    char *out_next_path,
    size_t max_len)
{
    if (!bo || !current_item_path || current_item_path[0] == '\0')
        return false;
    char parent[BROWSER_MAX_PATH];
    get_parent_directory(current_item_path, parent, sizeof(parent));
    browser_set_directory(bo, parent);
    const char *target_name = path_get_filename(current_item_path);
    int found = -1;
    for (int i = 0; i < bo->count; i++)
    {
        if (SDL_strcasecmp(bo->entries[i].name, target_name) == 0)
        {
            found = i;
            break;
        }
    }
    if (found == -1)
        return false;
    int next = found + delta;
    while (next >= 0 && next < bo->count)
    {
        BrowserEntryType t = bo->entries[next].type;
        if (t == ENTRY_DIRECTORY || t == ENTRY_ARCHIVE)
        {
            SDL_strlcpy(out_next_path, bo->entries[next].full_path, max_len);
            return true;
        }
        next += (delta > 0) ? 1 : -1;
    }
    return false;
}