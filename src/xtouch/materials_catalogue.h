#ifndef _XLCD_MATERIALS_CATALOGUE
#define _XLCD_MATERIALS_CATALOGUE

// The catalogue of the filaments of the device.
//
// It is the list of Bambu in OrcaSlicer: every kind of filament with every
// colour it comes in, the id the printer knows the filament by and the
// temperatures it is printed at.
//
// The list lives in the flash of the chip and not in its memory: there are
// hundreds of filaments and the memory of the device is small. It is read
// one filament at a time.
//
// The list has three levels, the way the user chooses a filament: the kind
// of material (PLA, PETG, ABS), the profile of it (PLA Basic, PLA Silk,
// PETG HF) and the colour of it (Black, Galaxy Black, Jade White).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "materials.h"

#ifdef __cplusplus
extern "C" {
#endif

// How many filaments the catalogue holds.
int xtouch_catalogue_count(void);

// Reads one filament of the catalogue into the given material.
//
// Returns false when the index is outside the catalogue.
bool xtouch_catalogue_get(int index, XTouchMaterial *material);

// The colour of a filament of the catalogue, e.g. "Galaxy Black".
const char *xtouch_catalogue_colour_name(int index);

// The whole name of a filament of the catalogue: the profile of it and the
// colour of it, the way the printer names a spool.
bool xtouch_catalogue_name(int index, char *out, size_t size);

// How many kinds of material the catalogue holds.
int xtouch_catalogue_type_count(void);

// The name of a kind of material, e.g. "PLA".
const char *xtouch_catalogue_type_name(int type);

// How many profiles a kind of material has.
int xtouch_catalogue_type_profile_count(int type);

// The profile of a kind of material, by its number in the kind.
int xtouch_catalogue_type_profile(int type, int index);

// How many filaments a kind of material has.
int xtouch_catalogue_type_filament_count(int type);

// How many profiles the catalogue holds.
int xtouch_catalogue_profile_count(void);

// The name of a profile, e.g. "PLA Basic".
const char *xtouch_catalogue_profile_name(int profile);

// The kind of material a profile belongs to.
int xtouch_catalogue_profile_type(int profile);

// The first filament of a profile in the catalogue.
int xtouch_catalogue_profile_first(int profile);

// How many filaments a profile has.
int xtouch_catalogue_profile_size(int profile);

// The generic material of a kind of material: the filament the printer
// knows without a name of its own.
bool xtouch_catalogue_generic(const char *type, XTouchMaterial *material);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
