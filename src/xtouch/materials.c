#include "materials.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

// The material library store.
//
// Generic presets use the filament ids the printer resolves by material. They
// are the ids Bambu Studio falls back to for a spool it has no preset for, and
// the ids Bambuddy sends for a slot whose spool has no profile of its own.

static XTouchMaterial xtouch_material_store[XTOUCH_MATERIAL_MAX];
static int xtouch_material_count = 0;

typedef struct
{
    const char *type;
    const char *id;
    const char *name;
    int temp_min;
    int temp_max;
} xtouch_generic_material_t;

static const xtouch_generic_material_t xtouch_generic_materials[] = {
    {"PLA", "GFL99", "PLA", 190, 230},
    {"PLA-CF", "GFL98", "PLA-CF", 210, 240},
    {"PLA SILK", "GFL96", "PLA Silk", 190, 230},
    {"PLA HIGH SPEED", "GFL95", "PLA High Speed", 190, 230},
    {"PETG", "GFG99", "PETG", 220, 260},
    {"PETG-CF", "GFG98", "PETG-CF", 240, 270},
    {"PETG HF", "GFG96", "PETG HF", 220, 260},
    {"PCTG", "GFG97", "PCTG", 220, 260},
    {"ABS", "GFB99", "ABS", 240, 270},
    {"ASA", "GFB98", "ASA", 240, 270},
    {"TPU", "GFU99", "TPU", 200, 240},
    {"PA", "GFN99", "PA", 260, 290},
    {"NYLON", "GFN99", "Nylon", 260, 290},
    {"PA-CF", "GFN98", "PA-CF", 270, 300},
    {"PC", "GFC99", "PC", 250, 280},
    {"PVA", "GFS99", "PVA", 190, 210},
    {"HIPS", "GFS98", "HIPS", 220, 250},
    {"PE", "GFP99", "PE", 230, 260},
    {"PP", "GFP97", "PP", 230, 260},
};

#define XTOUCH_GENERIC_MATERIAL_COUNT (sizeof(xtouch_generic_materials) / sizeof(xtouch_generic_materials[0]))

static void xtouch_materials_copy(char *destination, size_t size, const char *source)
{
    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }

    strncpy(destination, source, size - 1);
    destination[size - 1] = '\0';
}

void xtouch_materials_init(void)
{
    xtouch_material_count = 0;
    memset(xtouch_material_store, 0, sizeof(xtouch_material_store));

    for (size_t i = 0; i < XTOUCH_GENERIC_MATERIAL_COUNT && xtouch_material_count < XTOUCH_MATERIAL_MAX; i++)
    {
        XTouchMaterial *material = &xtouch_material_store[xtouch_material_count];
        xtouch_materials_copy(material->id, sizeof(material->id), xtouch_generic_materials[i].id);
        xtouch_materials_copy(material->type, sizeof(material->type), xtouch_generic_materials[i].type);
        xtouch_materials_copy(material->name, sizeof(material->name), xtouch_generic_materials[i].name);
        xtouch_materials_copy(material->color, sizeof(material->color), "FFFFFFFF");
        material->temp_min = xtouch_generic_materials[i].temp_min;
        material->temp_max = xtouch_generic_materials[i].temp_max;
        material->stock = 0;
        material->source = XTOUCH_MATERIAL_SOURCE_GENERIC;
        xtouch_material_count++;
    }
}

int xtouch_materials_count(void)
{
    return xtouch_material_count;
}

const XTouchMaterial *xtouch_materials_get(int index)
{
    if (index < 0 || index >= xtouch_material_count)
    {
        return NULL;
    }
    return &xtouch_material_store[index];
}

int xtouch_materials_find_index_by_id(const char *id)
{
    if (id == NULL || id[0] == '\0')
    {
        return -1;
    }

    for (int i = 0; i < xtouch_material_count; i++)
    {
        if (strcmp(xtouch_material_store[i].id, id) == 0)
        {
            return i;
        }
    }
    return -1;
}

const XTouchMaterial *xtouch_materials_find_by_id(const char *id)
{
    int index = xtouch_materials_find_index_by_id(id);
    return index < 0 ? NULL : &xtouch_material_store[index];
}

const XTouchMaterial *xtouch_materials_generic_for_type(const char *type)
{
    if (type == NULL || type[0] == '\0')
    {
        return NULL;
    }

    for (int i = 0; i < xtouch_material_count; i++)
    {
        XTouchMaterial *material = &xtouch_material_store[i];
        if (material->source == XTOUCH_MATERIAL_SOURCE_GENERIC && strcmp(material->type, type) == 0)
        {
            return material;
        }
    }
    return NULL;
}

// Normalizes "#RRGGBB", "RRGGBB" or "RRGGBBAA" into the "RRGGBBAA" form the
// printer expects. An empty text becomes white.
void xtouch_materials_normalize_color(const char *input, char *output, size_t size)
{
    if (output == NULL || size == 0)
    {
        return;
    }

    if (input == NULL || input[0] == '\0')
    {
        xtouch_materials_copy(output, size, "FFFFFFFF");
        return;
    }

    const char *source = input;
    if (source[0] == '#')
    {
        source++;
    }

    size_t length = strlen(source);
    if (length >= 8)
    {
        xtouch_materials_copy(output, size, source);
    }
    else
    {
        // "#RRGGBB" or "RRGGBB" -> "RRGGBBFF"
        snprintf(output, size, "%.6sFF", source);
    }

    for (size_t i = 0; output[i] != '\0'; i++)
    {
        output[i] = (char)toupper((unsigned char)output[i]);
    }
}

int xtouch_materials_add(const char *id, const char *type, const char *name, const char *color,
                         int temp_min, int temp_max, int stock, uint8_t source)
{
    if (id == NULL || id[0] == '\0')
    {
        return -1;
    }

    int index = xtouch_materials_find_index_by_id(id);
    if (index < 0)
    {
        if (xtouch_material_count >= XTOUCH_MATERIAL_MAX)
        {
            return -1;
        }

        // The spools of the user come before the presets of the firmware:
        // the user is looking for the spool that is on the shelf, and the
        // presets are only there for the spools he does not know.
        int insert = xtouch_material_count;

        if (source != XTOUCH_MATERIAL_SOURCE_GENERIC)
        {
            for (int i = 0; i < xtouch_material_count; i++)
            {
                if (xtouch_material_store[i].source == XTOUCH_MATERIAL_SOURCE_GENERIC)
                {
                    insert = i;
                    break;
                }
            }
        }

        // The entries from the place of the new one move one place down.
        for (int i = xtouch_material_count; i > insert; i--)
        {
            xtouch_material_store[i] = xtouch_material_store[i - 1];
        }

        xtouch_material_count++;
        index = insert;
        memset(&xtouch_material_store[index], 0, sizeof(xtouch_material_store[index]));
    }

    XTouchMaterial *material = &xtouch_material_store[index];
    xtouch_materials_copy(material->id, sizeof(material->id), id);
    xtouch_materials_copy(material->type, sizeof(material->type), type != NULL ? type : "");
    xtouch_materials_copy(material->name, sizeof(material->name), name != NULL && name[0] != '\0' ? name : (type != NULL ? type : id));
    xtouch_materials_copy(material->color, sizeof(material->color), color != NULL && color[0] != '\0' ? color : "FFFFFFFF");
    material->temp_min = temp_min;
    material->temp_max = temp_max;
    material->stock = stock;
    material->source = source;

    return index;
}

bool xtouch_materials_update_temps(const char *id, int temp_min, int temp_max)
{
    int index = xtouch_materials_find_index_by_id(id);
    if (index < 0)
    {
        return false;
    }

    xtouch_material_store[index].temp_min = temp_min;
    xtouch_material_store[index].temp_max = temp_max;

    return true;
}

void xtouch_materials_clear_remote(void)
{
    int write = 0;
    for (int read = 0; read < xtouch_material_count; read++)
    {
        if (xtouch_material_store[read].source == XTOUCH_MATERIAL_SOURCE_GENERIC)
        {
            if (write != read)
            {
                xtouch_material_store[write] = xtouch_material_store[read];
            }
            write++;
        }
    }
    xtouch_material_count = write;
}
