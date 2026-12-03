#!/usr/bin/env python3
"""Writes the catalogue of the filaments for the firmware.

The table is written in the flash of the chip: there are hundreds of
filaments and the memory of the device is small.

The list has three levels, the same way the user chooses a filament:

    the kind of material   PLA, PETG, ABS
    the profile of it      PLA Basic, PLA Silk, PETG HF
    the colour of it       Black, Galaxy Black, Jade White

The generic presets of the firmware are part of the list as well: they are
the filaments the printer knows without a name of its own.

The colours come from the list of colour codes of Bambu in OrcaSlicer and
the temperatures from the profiles of the filaments of Bambu in OrcaSlicer.
The data is in "orca_materials_catalogue.json", next to this script.

Usage:

    python3 tools/generate_materials_catalogue.py
"""

import json
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SOURCE = os.path.join(HERE, "orca_materials_catalogue.json")
OUT = os.path.join(ROOT, "src", "xtouch", "materials_catalogue.c")

# The kinds of material the printer knows. A profile of a material is named
# after it ("PLA Basic", "PETG HF"), so the kind of a profile is the
# beginning of its name. A profile that is made of another material
# ("Support for ABS") carries the kind in its name.
TYPES = [
    "PLA", "PLA-CF", "PLA SILK", "PLA HIGH SPEED",
    "PETG", "PETG-CF", "PETG HF", "PCTG", "PET",
    "ABS", "ASA", "TPU", "PA", "NYLON", "PA-CF", "PC", "PVA", "HIPS",
    "PE", "PP", "PPA", "PPS",
]

# The generic materials of the firmware: the filaments the printer knows
# without a profile of its own. Their id is the one Bambu Studio falls back
# to for a spool it has no preset for.
#
#   the id, the kind of material, the lowest and the highest temperature
GENERIC = [
    ("GFL99", "PLA", 190, 230),
    ("GFL98", "PLA-CF", 210, 240),
    ("GFL96", "PLA SILK", 190, 230),
    ("GFL95", "PLA HIGH SPEED", 190, 230),
    ("GFG99", "PETG", 220, 260),
    ("GFG98", "PETG-CF", 240, 270),
    ("GFG96", "PETG HF", 220, 260),
    ("GFG97", "PCTG", 220, 260),
    ("GFB99", "ABS", 240, 270),
    ("GFB98", "ASA", 240, 270),
    ("GFU99", "TPU", 200, 240),
    ("GFN99", "PA", 260, 290),
    ("GFN99", "NYLON", 260, 290),
    ("GFN98", "PA-CF", 270, 300),
    ("GFC99", "PC", 250, 280),
    ("GFS99", "PVA", 190, 210),
    ("GFS98", "HIPS", 220, 250),
    ("GFP99", "PE", 230, 260),
    ("GFP97", "PP", 230, 260),
]

# The name of the colour of the generic materials: the printer does not know
# a colour for them, so every colour is allowed.
ANY_COLOUR = "ANY COLOUR"


def generic_type(kind):
    """The kind of material the printer knows: PLA, PETG, ABS and so on.

    A profile of a material is named after it ("PLA Basic", "PETG HF"), so
    the kind is the beginning of the name. A profile that is made of another
    material ("Support for ABS") carries the kind in its name.
    """
    upper = kind.upper()

    best = ""
    for name in TYPES:
        if upper.startswith(name) and len(name) > len(best):
            best = name

    if best:
        return best

    # The kind of a profile that is made of another material is the one that
    # is named first: "Support for PA/PET" is a support of PA.
    best = ""
    best_at = len(upper) + 1
    for name in TYPES:
        found = re.search(r"\b%s\b" % re.escape(name), upper)
        if found is None:
            continue
        if found.start() < best_at or (found.start() == best_at and len(name) > len(best)):
            best = name
            best_at = found.start()

    if best:
        return best

    return upper


def main():
    catalogue = json.load(open(SOURCE))

    filaments = []

    # The generic materials of the firmware. Every colour of them is the same
    # filament: the printer knows the material, not the colour.
    for identifier, kind, low, high in GENERIC:
        filaments.append({
            "id": identifier,
            "profile": kind,
            "type": kind,
            "colour": ANY_COLOUR,
            "hex": "FFFFFFFF",
            "low": low,
            "high": high,
            "generic": True,
        })

    # The filaments of Bambu in OrcaSlicer.
    for material in catalogue:
        filaments.append({
            "id": material["id"],
            "profile": material["kind"],
            "type": generic_type(material["kind"]),
            "colour": material["colour"],
            "hex": material["hex"],
            "low": material["low"],
            "high": material["high"],
            "generic": False,
        })

    # The filaments of a profile stand next to each other, and the profiles
    # of a kind of material stand next to each other too. The generic
    # material of a kind is the first profile of it.
    filaments.sort(key=lambda m: (m["type"], m["profile"].upper(), m["colour"].upper()))

    profiles = []
    for index, filament in enumerate(filaments):
        if not profiles or profiles[-1]["name"] != filament["profile"]:
            profiles.append({"name": filament["profile"], "type": filament["type"],
                             "first": index, "count": 0})
        profiles[-1]["count"] += 1

    types = []
    for index, profile in enumerate(profiles):
        if not types or types[-1]["name"] != profile["type"]:
            types.append({"name": profile["type"], "first": index, "count": 0})
        types[-1]["count"] += 1

    lines = []
    add = lines.append

    add("// The catalogue of the filaments of the device.")
    add("//")
    add("// It is the list of Bambu in OrcaSlicer: every kind of filament with")
    add("// every colour it comes in, the id the printer knows the filament by and")
    add("// the temperatures it is printed at. The generic materials of the")
    add("// firmware are part of it: they are the filaments the printer knows")
    add("// without a name of its own.")
    add("//")
    add("// The list is in the flash of the chip and not in its memory: there are")
    add("// hundreds of filaments and the memory of the device is small. It is")
    add("// read one filament at a time.")
    add("//")
    add("// The list has three levels, the way the user chooses a filament: the")
    add("// kind of material (PLA, PETG, ABS), the profile of it (PLA Basic, PLA")
    add("// Silk, PETG HF) and the colour of it (Black, Galaxy Black, Jade")
    add("// White).")
    add("//")
    add("// The file is written by tools/generate_materials_catalogue.py.")
    add("")
    add('#include "materials_catalogue.h"')
    add("#include <string.h>")
    add("")
    add("// One filament of the list.")
    add("typedef struct")
    add("{")
    add("    const char *id;     // the id the printer knows the filament by")
    add("    const char *profile; // PLA Basic, PETG HF, ASA Aero")
    add("    const char *type;   // PLA, PETG, ASA: the kind the printer knows")
    add("    const char *colour; // the colour of this filament")
    add("    uint32_t hex;       // the colour, as the printer wants it")
    add("    int16_t low;        // the lowest temperature of the nozzle")
    add("    int16_t high;       // the highest temperature of the nozzle")
    add("} xtouch_catalogue_filament_t;")
    add("")
    add("static const xtouch_catalogue_filament_t xtouch_catalogue_filaments[] = {")
    for filament in filaments:
        add('    {"%s", "%s", "%s", "%s", 0x%s, %d, %d},' % (
            filament["id"], filament["profile"], filament["type"], filament["colour"],
            filament["hex"], filament["low"], filament["high"]))
    add("};")
    add("")
    add("// One profile of the list: a kind of filament with all its colours.")
    add("typedef struct")
    add("{")
    add("    const char *name;")
    add("    int16_t type;  // the kind of material the profile belongs to")
    add("    int16_t first; // the first filament of the profile")
    add("    int16_t count; // how many filaments the profile has")
    add("} xtouch_catalogue_profile_t;")
    add("")
    type_index = {kind["name"]: index for index, kind in enumerate(types)}

    add("static const xtouch_catalogue_profile_t xtouch_catalogue_profiles[] = {")
    for profile in profiles:
        add('    {"%s", %d, %d, %d},' % (profile["name"], type_index[profile["type"]],
                                        profile["first"], profile["count"]))
    add("};")
    add("")
    add("// The kinds of material. The profiles of a kind stand next to each other.")
    add("typedef struct")
    add("{")
    add("    const char *name;")
    add("    int16_t first; // the first profile of the kind")
    add("    int16_t count; // how many profiles the kind has")
    add("} xtouch_catalogue_type_t;")
    add("")
    add("static const xtouch_catalogue_type_t xtouch_catalogue_types[] = {")
    for kind in types:
        add('    {"%s", %d, %d},' % (kind["name"], kind["first"], kind["count"]))
    add("};")
    add("")
    add("#define XT_CATALOGUE_FILAMENT_COUNT (sizeof(xtouch_catalogue_filaments) / sizeof(xtouch_catalogue_filaments[0]))")
    add("#define XT_CATALOGUE_PROFILE_COUNT (sizeof(xtouch_catalogue_profiles) / sizeof(xtouch_catalogue_profiles[0]))")
    add("#define XT_CATALOGUE_TYPE_COUNT (sizeof(xtouch_catalogue_types) / sizeof(xtouch_catalogue_types[0]))")
    add("")
    add("int xtouch_catalogue_count(void)")
    add("{")
    add("    return (int)XT_CATALOGUE_FILAMENT_COUNT;")
    add("}")
    add("")
    add("bool xtouch_catalogue_get(int index, XTouchMaterial *material)")
    add("{")
    add("    if (index < 0 || index >= (int)XT_CATALOGUE_FILAMENT_COUNT || material == NULL)")
    add("    {")
    add("        return false;")
    add("    }")
    add("")
    add("    const xtouch_catalogue_filament_t *filament = &xtouch_catalogue_filaments[index];")
    add("")
    add("    memset(material, 0, sizeof(*material));")
    add("")
    add("    strncpy(material->id, filament->id, sizeof(material->id) - 1);")
    add("    strncpy(material->type, filament->type, sizeof(material->type) - 1);")
    add("    strncpy(material->name, filament->profile, sizeof(material->name) - 1);")
    add("")
    add("    // The colour of the filament, as the printer wants it.")
    add("    snprintf(material->color, sizeof(material->color), \"%06X\", (unsigned int)(filament->hex >> 8));")
    add("    strncat(material->color, \"FF\", sizeof(material->color) - strlen(material->color) - 1);")
    add("")
    add("    material->temp_min = filament->low;")
    add("    material->temp_max = filament->high;")
    add("    material->stock = 0;")
    add("    material->source = XTOUCH_MATERIAL_SOURCE_CATALOGUE;")
    add("")
    add("    return true;")
    add("}")
    add("")
    add("// The colour of a filament of the list.")
    add("const char *xtouch_catalogue_colour_name(int index)")
    add("{")
    add("    if (index < 0 || index >= (int)XT_CATALOGUE_FILAMENT_COUNT)")
    add("    {")
    add("        return \"\";")
    add("    }")
    add("    return xtouch_catalogue_filaments[index].colour;")
    add("}")
    add("")
    add("// The whole name of a filament of the list: the profile of it and the")
    add("// colour of it, the way the printer names a spool.")
    add("bool xtouch_catalogue_name(int index, char *out, size_t size)")
    add("{")
    add("    if (index < 0 || index >= (int)XT_CATALOGUE_FILAMENT_COUNT || out == NULL || size == 0)")
    add("    {")
    add("        return false;")
    add("    }")
    add("")
    add("    const xtouch_catalogue_filament_t *filament = &xtouch_catalogue_filaments[index];")
    add("")
    add("    strncpy(out, filament->profile, size - 1);")
    add("    out[size - 1] = '\\0';")
    add("")
    add("    if (strcmp(filament->colour, \"ANY COLOUR\") == 0)")
    add("    {")
    add("        return true;")
    add("    }")
    add("")
    add("    size_t used = strlen(out);")
    add("    if (used + 2 < size)")
    add("    {")
    add("        out[used] = ' ';")
    add("        out[used + 1] = '\\0';")
    add("        used++;")
    add("    }")
    add("")
    add("    strncat(out, filament->colour, size - used - 1);")
    add("")
    add("    return true;")
    add("}")
    add("")
    add("int xtouch_catalogue_type_count(void)")
    add("{")
    add("    return (int)XT_CATALOGUE_TYPE_COUNT;")
    add("}")
    add("")
    add("const char *xtouch_catalogue_type_name(int type)")
    add("{")
    add("    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)")
    add("    {")
    add("        return \"\";")
    add("    }")
    add("    return xtouch_catalogue_types[type].name;")
    add("}")
    add("")
    add("int xtouch_catalogue_type_profile_count(int type)")
    add("{")
    add("    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)")
    add("    {")
    add("        return 0;")
    add("    }")
    add("    return xtouch_catalogue_types[type].count;")
    add("}")
    add("")
    add("int xtouch_catalogue_type_profile(int type, int index)")
    add("{")
    add("    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)")
    add("    {")
    add("        return -1;")
    add("    }")
    add("    if (index < 0 || index >= xtouch_catalogue_types[type].count)")
    add("    {")
    add("        return -1;")
    add("    }")
    add("    return xtouch_catalogue_types[type].first + index;")
    add("}")
    add("")
    add("int xtouch_catalogue_type_filament_count(int type)")
    add("{")
    add("    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)")
    add("    {")
    add("        return 0;")
    add("    }")
    add("")
    add("    int total = 0;")
    add("    for (int i = 0; i < xtouch_catalogue_types[type].count; i++)")
    add("    {")
    add("        int profile = xtouch_catalogue_type_profile(type, i);")
    add("        if (profile >= 0)")
    add("        {")
    add("            total += xtouch_catalogue_profiles[profile].count;")
    add("        }")
    add("    }")
    add("    return total;")
    add("}")
    add("")
    add("int xtouch_catalogue_profile_count(void)")
    add("{")
    add("    return (int)XT_CATALOGUE_PROFILE_COUNT;")
    add("}")
    add("")
    add("const char *xtouch_catalogue_profile_name(int profile)")
    add("{")
    add("    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)")
    add("    {")
    add("        return \"\";")
    add("    }")
    add("    return xtouch_catalogue_profiles[profile].name;")
    add("}")
    add("")
    add("int xtouch_catalogue_profile_type(int profile)")
    add("{")
    add("    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)")
    add("    {")
    add("        return -1;")
    add("    }")
    add("    return xtouch_catalogue_profiles[profile].type;")
    add("}")
    add("")
    add("int xtouch_catalogue_profile_first(int profile)")
    add("{")
    add("    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)")
    add("    {")
    add("        return 0;")
    add("    }")
    add("    return xtouch_catalogue_profiles[profile].first;")
    add("}")
    add("")
    add("int xtouch_catalogue_profile_size(int profile)")
    add("{")
    add("    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)")
    add("    {")
    add("        return 0;")
    add("    }")
    add("    return xtouch_catalogue_profiles[profile].count;")
    add("}")
    add("")
    add("// The generic material of a kind of material: the filament the printer")
    add("// knows without a name of its own. It is the first filament of the")
    add("// profile of the kind.")
    add("bool xtouch_catalogue_generic(const char *type, XTouchMaterial *material)")
    add("{")
    add("    if (type == NULL || material == NULL)")
    add("    {")
    add("        return false;")
    add("    }")
    add("")
    add("    for (int profile = 0; profile < (int)XT_CATALOGUE_PROFILE_COUNT; profile++)")
    add("    {")
    add("        if (strcmp(xtouch_catalogue_profiles[profile].name, type) != 0)")
    add("        {")
    add("            continue;")
    add("        }")
    add("")
    add("        int first = xtouch_catalogue_profiles[profile].first;")
    add("        if (first < 0 || first >= (int)XT_CATALOGUE_FILAMENT_COUNT)")
    add("        {")
    add("            continue;")
    add("        }")
    add("")
    add("        // The generic materials are the only filaments of the list with")
    add("        // the colour of any colour.")
    add("        if (strcmp(xtouch_catalogue_filaments[first].colour, \"ANY COLOUR\") != 0)")
    add("        {")
    add("            continue;")
    add("        }")
    add("")
    add("        return xtouch_catalogue_get(first, material);")
    add("    }")
    add("")
    add("    return false;")
    add("}")
    add("")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as handle:
        handle.write("\n".join(lines))

    print("the filaments:", len(filaments))
    print("the profiles:", len(profiles))
    print("the kinds of material:", len(types))
    print("the file:", OUT, os.path.getsize(OUT), "bytes")


main()
