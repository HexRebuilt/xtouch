#include "materials.h"
#include "materials_catalogue.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The material library store.
//
// The store holds the materials of the user: the spools of the account of
// the user and the materials he typed in on the device. The list of the
// filaments of the firmware is in the catalogue (materials_catalogue.h) and
// is not copied here: there are hundreds of them and the memory of the
// device is small.

// The store is in the memory of the chip, not in the memory of the program.
//
// The memory of the program is full: the link of the firmware does not fit
// any more, and the store of the materials is the biggest thing the device
// holds that is not the screen, the printer or the page of the setup. The
// memory of the chip has room for it: the store is asked for once, when the
// program starts, and it is never given back.
static XTouchMaterial *xtouch_material_store = NULL;
static int xtouch_material_count = 0;

// The generic material of the kind that was asked for last. It is copied out
// of the catalogue, so the caller gets a pointer it can keep.
static XTouchMaterial xtouch_generic_material;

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

    if (xtouch_material_store != NULL)
    {
        memset(xtouch_material_store, 0, XTOUCH_MATERIAL_MAX * sizeof(XTouchMaterial));
        return;
    }

    xtouch_material_store = (XTouchMaterial *)calloc(XTOUCH_MATERIAL_MAX, sizeof(XTouchMaterial));
}

int xtouch_materials_count(void)
{
    return xtouch_material_count;
}

const XTouchMaterial *xtouch_materials_get(int index)
{
    if (index < 0 || index >= xtouch_material_count || xtouch_material_store == NULL)
    {
        return NULL;
    }
    return &xtouch_material_store[index];
}

int xtouch_materials_find_index_by_id(const char *id)
{
    if (id == NULL || id[0] == '\0' || xtouch_material_store == NULL)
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

    // The generic materials are in the catalogue of the firmware.
    if (!xtouch_catalogue_generic(type, &xtouch_generic_material))
    {
        return NULL;
    }

    return &xtouch_generic_material;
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
        if (xtouch_material_store == NULL || xtouch_material_count >= XTOUCH_MATERIAL_MAX)
        {
            return -1;
        }

        // The spools of the user come first: the user is looking for the
        // spool that is on the shelf.
        index = xtouch_material_count;
        xtouch_material_count++;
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
    // The materials the user typed in on the device are his own: they stay.
    // The spools of the account are replaced by the fresh list of the source.
    if (xtouch_material_store == NULL)
    {
        return;
    }

    int write = 0;
    for (int read = 0; read < xtouch_material_count; read++)
    {
        if (xtouch_material_store[read].source != XTOUCH_MATERIAL_SOURCE_REMOTE)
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
