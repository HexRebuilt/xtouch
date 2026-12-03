// The catalogue of the filaments of the device.
//
// It is the list of Bambu in OrcaSlicer: every kind of filament with
// every colour it comes in, the id the printer knows the filament by and
// the temperatures it is printed at. The generic materials of the
// firmware are part of it: they are the filaments the printer knows
// without a name of its own.
//
// The list is in the flash of the chip and not in its memory: there are
// hundreds of filaments and the memory of the device is small. It is
// read one filament at a time.
//
// The list has three levels, the way the user chooses a filament: the
// kind of material (PLA, PETG, ABS), the profile of it (PLA Basic, PLA
// Silk, PETG HF) and the colour of it (Black, Galaxy Black, Jade
// White).
//
// The file is written by tools/generate_materials_catalogue.py.

#include "materials_catalogue.h"
#include <string.h>

// One filament of the list.
typedef struct
{
    const char *id;     // the id the printer knows the filament by
    const char *profile; // PLA Basic, PETG HF, ASA Aero
    const char *type;   // PLA, PETG, ASA: the kind the printer knows
    const char *colour; // the colour of this filament
    uint32_t hex;       // the colour, as the printer wants it
    int16_t low;        // the lowest temperature of the nozzle
    int16_t high;       // the highest temperature of the nozzle
} xtouch_catalogue_filament_t;

static const xtouch_catalogue_filament_t xtouch_catalogue_filaments[] = {
    {"GFB99", "ABS", "ABS", "ANY COLOUR", 0xFFFFFFFF, 240, 270},
    {"GFB00", "ABS", "ABS", "Azure", 0x489FDFFF, 240, 280},
    {"GFB00", "ABS", "ABS", "Bambu Green", 0x00AE42FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Beige", 0xDFD1A7FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Black", 0x000000FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Blue", 0x0A2CA5FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Lavender", 0x7248BDFF, 240, 280},
    {"GFB00", "ABS", "ABS", "Mint", 0x7AE1BFFF, 240, 280},
    {"GFB00", "ABS", "ABS", "Navy Blue", 0x0C2340FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Olive", 0x789D4AFF, 240, 280},
    {"GFB00", "ABS", "ABS", "Orange", 0xFF6A13FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Purple", 0xAF1685FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Red", 0xD32941FF, 240, 280},
    {"GFB00", "ABS", "ABS", "Silver", 0x87909AFF, 240, 280},
    {"GFB00", "ABS", "ABS", "Tangerine Yellow", 0xFFC72CFF, 240, 280},
    {"GFB00", "ABS", "ABS", "White", 0xFFFFFFFF, 240, 280},
    {"GFB00", "ABS", "ABS", "Yellow", 0xFCE900FF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "Black", 0x000000FF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "Blue", 0x0C3B95FF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "Gray", 0xC6C6C6FF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "Green", 0x61BF36FF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "Orange", 0xF48438FF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "Red", 0xE83100FF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "White", 0xFFFFFFFF, 240, 280},
    {"GFB50", "ABS-GF", "ABS", "Yellow", 0xFFE133FF, 240, 280},
    {"GFS06", "Support for ABS", "ABS", "White", 0xFFFFFFFF, 240, 270},
    {"GFB98", "ASA", "ASA", "ANY COLOUR", 0xFFFFFFFF, 240, 270},
    {"GFB01", "ASA", "ASA", "Black", 0x000000FF, 240, 280},
    {"GFB01", "ASA", "ASA", "Blue", 0x2140B4FF, 240, 280},
    {"GFB01", "ASA", "ASA", "Gray", 0x8A949EFF, 240, 280},
    {"GFB01", "ASA", "ASA", "Green", 0x00A6A0FF, 240, 280},
    {"GFB01", "ASA", "ASA", "Red", 0xE02928FF, 240, 280},
    {"GFB01", "ASA", "ASA", "White", 0xFFFAF2FF, 240, 280},
    {"GFB02", "ASA Aero", "ASA", "White", 0xF5F1DDFF, 240, 280},
    {"GFB51", "ASA-CF", "ASA", "Black", 0x000000FF, 250, 280},
    {"GFS98", "HIPS", "HIPS", "ANY COLOUR", 0xFFFFFFFF, 220, 250},
    {"GFN99", "NYLON", "NYLON", "ANY COLOUR", 0xFFFFFFFF, 260, 290},
    {"GFN99", "PA", "PA", "ANY COLOUR", 0xFFFFFFFF, 260, 290},
    {"GFN05", "PA6-CF", "PA", "Black", 0x000000FF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "Black", 0x000000FF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "Blue", 0x75AED8FF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "Brown", 0x5B492FFF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "Gray", 0x353533FF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "Lime", 0xC5ED48FF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "Orange", 0xFF4800FF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "White", 0xEAEAE4FF, 260, 300},
    {"GFN08", "PA6-GF", "PA", "Yellow", 0xFFCE00FF, 260, 300},
    {"GFN04", "PAHT-CF", "PA", "Black", 0x000000FF, 260, 300},
    {"GFS03", "Support for PA/PET", "PA", "Green", 0xC0DF16FF, 260, 300},
    {"GFN98", "PA-CF", "PA-CF", "ANY COLOUR", 0xFFFFFFFF, 270, 300},
    {"GFC99", "PC", "PC", "ANY COLOUR", 0xFFFFFFFF, 250, 280},
    {"GFC00", "PC", "PC", "Black", 0x000000FF, 260, 290},
    {"GFC00", "PC", "PC", "Clear Black", 0x68686580, 260, 290},
    {"GFC00", "PC", "PC", "Transparent", 0x00000000, 260, 290},
    {"GFC00", "PC", "PC", "White", 0xFFFFFFFF, 260, 290},
    {"GFC01", "PC FR", "PC", "Black", 0x000000FF, 260, 290},
    {"GFC01", "PC FR", "PC", "Gray", 0xA8A8AAFF, 260, 290},
    {"GFC01", "PC FR", "PC", "White", 0xFFFFFFFF, 260, 290},
    {"GFG97", "PCTG", "PCTG", "ANY COLOUR", 0xFFFFFFFF, 220, 260},
    {"GFP99", "PE", "PE", "ANY COLOUR", 0xFFFFFFFF, 230, 260},
    {"GFT01", "PET-CF", "PET", "Black", 0x000000FF, 260, 290},
    {"GFG99", "PETG", "PETG", "ANY COLOUR", 0xFFFFFFFF, 220, 260},
    {"GFG00", "PETG Basic", "PETG", "Black", 0x000000FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Bright Green", 0x97D700FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Dark Beige", 0xDBC8B6FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Dark Brown", 0x4F2C1DFF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Gray", 0x7F7E83FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Green", 0x009639FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Hot Pink", 0xF277C6FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Misty Blue", 0x688197FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Navy Blue", 0x0086D6FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Orange", 0xFF671FFF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Pine Green", 0x034638FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Purple", 0x8A75D1FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Red", 0xD6001CFF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Reflex Blue", 0x001489FF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Sunflower Yellow", 0xFFB81CFF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "White", 0xFFFFFFFF, 230, 270},
    {"GFG00", "PETG Basic", "PETG", "Yellow", 0xFCE300FF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "Avocado Green", 0xBCE194FF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "Baby Blue", 0xB9D9EBFF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "Black", 0x000000FF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "Gray", 0x7F7E83FF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "Lime", 0xC0DF16FF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "Pink", 0xFABBCBFF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "Violet", 0xA7A4E0FF, 230, 270},
    {"GFG03", "PETG Matte", "PETG", "White", 0xFFFFFFFF, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Clear", 0x00000000, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Brown", 0xC9A38180, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Gray", 0x8E8E8E80, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Light Blue", 0x61B0FF80, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Olive", 0x748C4580, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Orange", 0xFF911A80, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Pink", 0xF9C1BD80, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Purple", 0xD6ABFF80, 230, 270},
    {"GFG01", "PETG Translucent", "PETG", "Translucent Teal", 0x77EDD780, 230, 270},
    {"GFG96", "PETG HF", "PETG HF", "ANY COLOUR", 0xFFFFFFFF, 220, 260},
    {"GFG02", "PETG HF", "PETG HF", "Black", 0x000000FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Blue", 0x002E96FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Cream", 0xF9DFB9FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Dark Gray", 0x515151FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Forest Green", 0x39541AFF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Gray", 0xADB1B2FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Green", 0x00AE42FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Lake Blue", 0x1F79E5FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Lime Green", 0x6EE53CFF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Orange", 0xF75403FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Peanut Brown", 0x875718FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Red", 0xBC0900FF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "White", 0xFFFFFFFF, 230, 270},
    {"GFG02", "PETG HF", "PETG HF", "Yellow", 0xFFD00BFF, 230, 270},
    {"GFG98", "PETG-CF", "PETG-CF", "ANY COLOUR", 0xFFFFFFFF, 240, 270},
    {"GFG50", "PETG-CF", "PETG-CF", "Black", 0x000000FF, 240, 270},
    {"GFG50", "PETG-CF", "PETG-CF", "Brick Red", 0x9F332AFF, 240, 270},
    {"GFG50", "PETG-CF", "PETG-CF", "Indigo Blue", 0x324585FF, 240, 270},
    {"GFG50", "PETG-CF", "PETG-CF", "Malachite Green", 0x16B08EFF, 240, 270},
    {"GFG50", "PETG-CF", "PETG-CF", "Titan Gray", 0x565656FF, 240, 270},
    {"GFG50", "PETG-CF", "PETG-CF", "Violet Purple", 0x583061FF, 240, 270},
    {"GFL99", "PLA", "PLA", "ANY COLOUR", 0xFFFFFFFF, 190, 230},
    {"GFA11", "PLA Aero", "PLA", "Black", 0x000000FF, 210, 260},
    {"GFA11", "PLA Aero", "PLA", "Gray", 0xCDCECAFF, 210, 260},
    {"GFA11", "PLA Aero", "PLA", "White", 0xFFFFFFFF, 210, 260},
    {"GFA00", "PLA Basic", "PLA", "Arctic Whisper", 0x9CDBD9FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Bambu Green", 0x00AE42FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Beige", 0xF7E6DEFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Black", 0x000000FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Blue", 0x0A2989FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Blue Gray", 0x5B6579FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Blueberry Bubblegum", 0x6FCAEFFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Bright Green", 0xBECF00FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Bronze", 0x847D48FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Brown", 0x9D432CFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Cobalt Blue", 0x0056B8FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Cocoa Brown", 0x6F5034FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Cotton Candy Cloud", 0xE7C1D5FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Cyan", 0x0086D6FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Dark Gray", 0x545454FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Dusk Glare", 0xCE4406FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Gold", 0xE4BD68FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Gray", 0x8E9089FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Hot Pink", 0xF5547CFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Indigo Purple", 0x482960FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Jade White", 0xFFFFFFFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Light Gray", 0xD1D3D5FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Magenta", 0xEC008CFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Maroon Red", 0x9D2235FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Mint Lime", 0xB6FF43FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Mistletoe Green", 0x3F8E43FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Ocean to Meadow", 0x307FE2FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Orange", 0xFF6A13FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Pink", 0xF55A74FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Pink Citrus", 0xF78F77FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Pumpkin Orange", 0xFF9016FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Purple", 0x5E43B7FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Red", 0xC12E1FFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Silver", 0xA6A9AAFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Solar Breeze", 0xE94B3CFF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Sunflower Yellow", 0xFEC600FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Turquoise", 0x00B1B7FF, 190, 240},
    {"GFA00", "PLA Basic", "PLA", "Yellow", 0xF4EE2AFF, 190, 240},
    {"GFA13", "PLA Dynamic", "PLA", "UV Color Changing - White to Coral", 0xFFFFFFFF, 190, 240},
    {"GFA15", "PLA Galaxy", "PLA", "Brown", 0x684A43FF, 190, 240},
    {"GFA15", "PLA Galaxy", "PLA", "Green", 0x3B665EFF, 190, 240},
    {"GFA15", "PLA Galaxy", "PLA", "Nebulae", 0x424379FF, 190, 240},
    {"GFA15", "PLA Galaxy", "PLA", "Purple", 0x594177FF, 190, 240},
    {"GFA12", "PLA Glow", "PLA", "Glow Blue", 0x7AC0E9FF, 190, 240},
    {"GFA12", "PLA Glow", "PLA", "Glow Green", 0xA1FFACFF, 190, 240},
    {"GFA12", "PLA Glow", "PLA", "Glow Orange", 0xFF9D5BFF, 190, 240},
    {"GFA12", "PLA Glow", "PLA", "Glow Pink", 0xF17B8FFF, 190, 240},
    {"GFA12", "PLA Glow", "PLA", "Glow Yellow", 0xF8FF80FF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Black", 0x000000FF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Blue", 0x004EA8FF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Cocoa Brown", 0x745335FF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Cyan", 0x4DAFDAFF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Dark Gray", 0x8C8B8CFF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Gray", 0x999D9DFF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Green", 0x00BB31FF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Matte Beige", 0xECC3B2FF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Orange", 0xFF671FFF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Red", 0xC6001AFF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Sunflower Yellow", 0xFFB549FF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "White", 0xFFFFFFFF, 190, 240},
    {"GFA18", "PLA Lite", "PLA", "Yellow", 0xEFE255FF, 190, 240},
    {"GFA07", "PLA Marble", "PLA", "Red Granite", 0xAD4E38FF, 190, 240},
    {"GFA07", "PLA Marble", "PLA", "White Marble", 0xF7F3F0FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Apple Green", 0xC2E189FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Ash Gray", 0x9B9EA0FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Bone White", 0xCBC6B8FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Caramel", 0xAE835BFF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Charcoal", 0x000000FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Dark Blue", 0x042F56FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Dark Brown", 0x7D6556FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Dark Chocolate", 0x4D3324FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Dark Green", 0x68724DFF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Dark Red", 0xBB3D43FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Desert Tan", 0xE8DBB7FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Grass Green", 0x61C680FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Ice Blue", 0xA3D8E1FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Ivory White", 0xFFFFFFFF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Latte Brown", 0xD3B7A7FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Lemon Yellow", 0xF7D959FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Lilac Purple", 0xAE96D4FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Mandarin Orange", 0xF99963FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Marine Blue", 0x0078BFFF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Nardo Gray", 0x757575FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Plum", 0x950051FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Sakura Pink", 0xE8AFCFFF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Scarlet Red", 0xDE4343FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Sky Blue", 0x56B7E6FF, 190, 240},
    {"GFA01", "PLA Matte", "PLA", "Terracotta", 0xB15533FF, 190, 240},
    {"GFA02", "PLA Metal", "PLA", "Cobalt Blue Metallic", 0x39699EFF, 190, 240},
    {"GFA02", "PLA Metal", "PLA", "Copper Brown Metallic", 0xAA6443FF, 190, 240},
    {"GFA02", "PLA Metal", "PLA", "Iridium Gold Metallic", 0xB39B84FF, 190, 240},
    {"GFA02", "PLA Metal", "PLA", "Iron Gray Metallic", 0x43403DFF, 190, 240},
    {"GFA02", "PLA Metal", "PLA", "Oxide Green Metallic", 0x1D7C6AFF, 190, 240},
    {"GFA19", "PLA Pure", "PLA", "Absolute Black", 0x000000FF, 190, 220},
    {"GFA19", "PLA Pure", "PLA", "Apricot", 0xFFB673FF, 190, 220},
    {"GFA19", "PLA Pure", "PLA", "Baby Blue", 0xA4DBE8FF, 190, 220},
    {"GFA19", "PLA Pure", "PLA", "Milky Pink", 0xF7CED7FF, 190, 220},
    {"GFA19", "PLA Pure", "PLA", "Pure White", 0xFFFFFFFF, 190, 220},
    {"GFA08", "PLA Sparkle", "PLA", "Alpine Green Sparkle", 0x3F5443FF, 190, 240},
    {"GFA08", "PLA Sparkle", "PLA", "Classic Gold Sparkle", 0xCEA629FF, 190, 240},
    {"GFA08", "PLA Sparkle", "PLA", "Crimson Red Sparkle", 0x792B36FF, 190, 240},
    {"GFA08", "PLA Sparkle", "PLA", "Onyx Black Sparkle", 0x2D2B28FF, 190, 240},
    {"GFA08", "PLA Sparkle", "PLA", "Royal Purple Sparkle", 0x483D8BFF, 190, 240},
    {"GFA08", "PLA Sparkle", "PLA", "Slate Gray Sparkle", 0x8E9089FF, 190, 240},
    {"GFA09", "PLA Tough", "PLA", "Black", 0x25282AFF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Gray", 0x515A6CFF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Lavender Blue", 0x6667ABFF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Light Blue", 0x0085ADFF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Orange", 0xFF7F41FF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Pine Green", 0x00482BFF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Silver", 0x898D8DFF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Vermilion Red", 0xDD3C22FF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "White", 0xF9F7F4FF, 220, 250},
    {"GFA09", "PLA Tough", "PLA", "Yellow", 0xFEDB00FF, 220, 250},
    {"GFA10", "PLA Tough+", "PLA", "Black", 0x000000FF, 220, 250},
    {"GFA10", "PLA Tough+", "PLA", "Cyan", 0x009BD8FF, 220, 250},
    {"GFA10", "PLA Tough+", "PLA", "Gray", 0xAFB1AEFF, 220, 250},
    {"GFA10", "PLA Tough+", "PLA", "Orange", 0xDC3A27FF, 220, 250},
    {"GFA10", "PLA Tough+", "PLA", "Silver", 0x959698FF, 220, 250},
    {"GFA10", "PLA Tough+", "PLA", "White", 0xFFFFFFFF, 220, 250},
    {"GFA10", "PLA Tough+", "PLA", "Yellow", 0xF4D53FFF, 220, 250},
    {"GFA17", "PLA Translucent", "PLA", "Blue", 0x0047BB80, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Cherry Pink", 0xF5B6CD80, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Ice Blue", 0xB8CDE980, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Lavender", 0xB8ACD680, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Light Jade", 0x96D8AF80, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Mellow Yellow", 0xF5DBAB80, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Orange", 0xF74E0280, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Purple", 0x8344B080, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Red", 0xB5001180, 190, 240},
    {"GFA17", "PLA Translucent", "PLA", "Teal", 0x009FA180, 190, 240},
    {"GFA16", "PLA Wood", "PLA", "Black Walnut", 0x4F3F24FF, 190, 240},
    {"GFA16", "PLA Wood", "PLA", "Classic Birch", 0x918669FF, 190, 240},
    {"GFA16", "PLA Wood", "PLA", "Clay Brown", 0x995F11FF, 190, 240},
    {"GFA16", "PLA Wood", "PLA", "Ochre Yellow", 0xC98935FF, 190, 240},
    {"GFA16", "PLA Wood", "PLA", "Rosewood", 0x4C241CFF, 190, 240},
    {"GFA16", "PLA Wood", "PLA", "White Oak", 0xD6CCA3FF, 190, 240},
    {"GFS02", "Support for PLA", "PLA", "White", 0xFFFFFFFF, 190, 240},
    {"GFS05", "Support for PLA/PETG", "PLA", "Black", 0x000000FF, 190, 240},
    {"GFS05", "Support for PLA/PETG", "PLA", "Nature", 0x00000000, 190, 240},
    {"GFL95", "PLA HIGH SPEED", "PLA HIGH SPEED", "ANY COLOUR", 0xFFFFFFFF, 190, 230},
    {"GFL96", "PLA SILK", "PLA SILK", "ANY COLOUR", 0xFFFFFFFF, 190, 230},
    {"GFA05", "PLA Silk", "PLA SILK", "Aurora Purple", 0x7F3696FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Blue", 0x147BD1FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Blue Hawaii", 0x418FDEFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Copper", 0x5E4B3CFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Dawn Radiance", 0xEC984CFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Gilded Rose", 0xFF9425FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Gold", 0xE5B03DFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Green", 0x4CE4A0FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Midnight Blaze", 0x0047BBFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Mystic Magenta", 0x720062FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Neon City", 0x0047BBFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Phantom Blue", 0x00629BFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Pink", 0xEEB1C1FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Purple", 0x854CE4FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Silver", 0xEAECEBFF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "South Beach", 0xF772A4FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "Velvet Eclipse (Black-Red)", 0x000000FF, 190, 240},
    {"GFA05", "PLA Silk", "PLA SILK", "White", 0xFFFFFFFF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Baby Blue", 0xA8C6EEFF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Blue", 0x008BDAFF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Candy Green", 0x018814FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Candy Red", 0xD02727FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Champagne", 0xF3CFB2FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Gold", 0xF4A925FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Mint", 0x96DCB9FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Pink", 0xF7ADA6FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Purple", 0x8671CBFF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Rose Gold", 0xBA9594FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Silver", 0xC8C8C8FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "Titan Gray", 0x5F6367FF, 190, 240},
    {"GFA06", "PLA Silk+", "PLA SILK", "White", 0xFFFFFFFF, 190, 240},
    {"GFL98", "PLA-CF", "PLA-CF", "ANY COLOUR", 0xFFFFFFFF, 210, 240},
    {"GFA50", "PLA-CF", "PLA-CF", "Black", 0x000000FF, 210, 250},
    {"GFA50", "PLA-CF", "PLA-CF", "Burgundy Red", 0x951E23FF, 210, 250},
    {"GFA50", "PLA-CF", "PLA-CF", "Iris Purple", 0x69398EFF, 210, 250},
    {"GFA50", "PLA-CF", "PLA-CF", "Jeans Blue", 0x6E88BCFF, 210, 250},
    {"GFA50", "PLA-CF", "PLA-CF", "Lava Gray", 0x4D5054FF, 210, 250},
    {"GFA50", "PLA-CF", "PLA-CF", "Matcha Green", 0x5C9748FF, 210, 250},
    {"GFA50", "PLA-CF", "PLA-CF", "Royal Blue", 0x2842ADFF, 210, 250},
    {"GFP97", "PP", "PP", "ANY COLOUR", 0xFFFFFFFF, 230, 260},
    {"GFN06", "PPA-CF", "PPA", "Black", 0x000000FF, 280, 320},
    {"GFT02", "PPS-CF", "PPS", "Black", 0x000000FF, 310, 340},
    {"GFS99", "PVA", "PVA", "ANY COLOUR", 0xFFFFFFFF, 190, 210},
    {"GFS04", "PVA", "PVA", "Clear", 0xF0F1A880, 210, 250},
    {"GFU99", "TPU", "TPU", "ANY COLOUR", 0xFFFFFFFF, 200, 240},
    {"GFU04", "TPU 85A", "TPU", "Black", 0x000000FF, 200, 240},
    {"GFU04", "TPU 85A", "TPU", "Light Cyan", 0xC3E2D6FF, 200, 240},
    {"GFU04", "TPU 85A", "TPU", "Lime Green", 0xCDEA80FF, 200, 240},
    {"GFU04", "TPU 85A", "TPU", "Neon Orange", 0xF68B1BFF, 200, 240},
    {"GFU04", "TPU 85A", "TPU", "Rose Beige/Flesh", 0xF3CFB2FF, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "Black", 0x000000FF, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "Blaze", 0xD21B3CFF, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "Cocoa Brown", 0x5C4738FF, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "Crystal Blue", 0x7EB4E180, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "Frozen", 0x40B6E4FF, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "Grape Jelly", 0xD6ABFF80, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "Quicksilver", 0x9EA2A2FF, 200, 240},
    {"GFU03", "TPU 90A", "TPU", "White", 0xFFFFFFFF, 200, 240},
    {"GFU01", "TPU 95A", "TPU", "Black", 0x000000FF, 200, 250},
    {"GFU01", "TPU 95A", "TPU", "White", 0xFFFFFFFF, 200, 250},
    {"GFU00", "TPU 95A HF", "TPU", "Black", 0x101820FF, 200, 250},
    {"GFU00", "TPU 95A HF", "TPU", "Blue", 0x0072CEFF, 200, 250},
    {"GFU00", "TPU 95A HF", "TPU", "Gray", 0x898D8DFF, 200, 250},
    {"GFU00", "TPU 95A HF", "TPU", "Red", 0xC8102EFF, 200, 250},
    {"GFU00", "TPU 95A HF", "TPU", "White", 0xFFFFFFFF, 200, 250},
    {"GFU00", "TPU 95A HF", "TPU", "Yellow", 0xF3E600FF, 200, 250},
    {"GFU02", "TPU for AMS", "TPU", "Black", 0x000000FF, 220, 240},
    {"GFU02", "TPU for AMS", "TPU", "Blue", 0x5898DDFF, 220, 240},
    {"GFU02", "TPU for AMS", "TPU", "Gray", 0x939393FF, 220, 240},
    {"GFU02", "TPU for AMS", "TPU", "Neon Green", 0x90FF1AFF, 220, 240},
    {"GFU02", "TPU for AMS", "TPU", "Red", 0xED0000FF, 220, 240},
    {"GFU02", "TPU for AMS", "TPU", "White", 0xFFFFFFFF, 220, 240},
    {"GFU02", "TPU for AMS", "TPU", "Yellow", 0xF9EF41FF, 220, 240},
};

// One profile of the list: a kind of filament with all its colours.
typedef struct
{
    const char *name;
    int16_t type;  // the kind of material the profile belongs to
    int16_t first; // the first filament of the profile
    int16_t count; // how many filaments the profile has
} xtouch_catalogue_profile_t;

static const xtouch_catalogue_profile_t xtouch_catalogue_profiles[] = {
    {"ABS", 0, 0, 17},
    {"ABS-GF", 0, 17, 8},
    {"Support for ABS", 0, 25, 1},
    {"ASA", 1, 26, 7},
    {"ASA Aero", 1, 33, 1},
    {"ASA-CF", 1, 34, 1},
    {"HIPS", 2, 35, 1},
    {"NYLON", 3, 36, 1},
    {"PA", 4, 37, 1},
    {"PA6-CF", 4, 38, 1},
    {"PA6-GF", 4, 39, 8},
    {"PAHT-CF", 4, 47, 1},
    {"Support for PA/PET", 4, 48, 1},
    {"PA-CF", 5, 49, 1},
    {"PC", 6, 50, 5},
    {"PC FR", 6, 55, 3},
    {"PCTG", 7, 58, 1},
    {"PE", 8, 59, 1},
    {"PET-CF", 9, 60, 1},
    {"PETG", 10, 61, 1},
    {"PETG Basic", 10, 62, 17},
    {"PETG Matte", 10, 79, 8},
    {"PETG Translucent", 10, 87, 9},
    {"PETG HF", 11, 96, 15},
    {"PETG-CF", 12, 111, 7},
    {"PLA", 13, 118, 1},
    {"PLA Aero", 13, 119, 3},
    {"PLA Basic", 13, 122, 38},
    {"PLA Dynamic", 13, 160, 1},
    {"PLA Galaxy", 13, 161, 4},
    {"PLA Glow", 13, 165, 5},
    {"PLA Lite", 13, 170, 13},
    {"PLA Marble", 13, 183, 2},
    {"PLA Matte", 13, 185, 25},
    {"PLA Metal", 13, 210, 5},
    {"PLA Pure", 13, 215, 5},
    {"PLA Sparkle", 13, 220, 6},
    {"PLA Tough", 13, 226, 10},
    {"PLA Tough+", 13, 236, 7},
    {"PLA Translucent", 13, 243, 10},
    {"PLA Wood", 13, 253, 6},
    {"Support for PLA", 13, 259, 1},
    {"Support for PLA/PETG", 13, 260, 2},
    {"PLA HIGH SPEED", 14, 262, 1},
    {"PLA SILK", 15, 263, 1},
    {"PLA Silk", 15, 264, 18},
    {"PLA Silk+", 15, 282, 13},
    {"PLA-CF", 16, 295, 8},
    {"PP", 17, 303, 1},
    {"PPA-CF", 18, 304, 1},
    {"PPS-CF", 19, 305, 1},
    {"PVA", 20, 306, 2},
    {"TPU", 21, 308, 1},
    {"TPU 85A", 21, 309, 5},
    {"TPU 90A", 21, 314, 8},
    {"TPU 95A", 21, 322, 2},
    {"TPU 95A HF", 21, 324, 6},
    {"TPU for AMS", 21, 330, 7},
};

// The kinds of material. The profiles of a kind stand next to each other.
typedef struct
{
    const char *name;
    int16_t first; // the first profile of the kind
    int16_t count; // how many profiles the kind has
} xtouch_catalogue_type_t;

static const xtouch_catalogue_type_t xtouch_catalogue_types[] = {
    {"ABS", 0, 3},
    {"ASA", 3, 3},
    {"HIPS", 6, 1},
    {"NYLON", 7, 1},
    {"PA", 8, 5},
    {"PA-CF", 13, 1},
    {"PC", 14, 2},
    {"PCTG", 16, 1},
    {"PE", 17, 1},
    {"PET", 18, 1},
    {"PETG", 19, 4},
    {"PETG HF", 23, 1},
    {"PETG-CF", 24, 1},
    {"PLA", 25, 18},
    {"PLA HIGH SPEED", 43, 1},
    {"PLA SILK", 44, 3},
    {"PLA-CF", 47, 1},
    {"PP", 48, 1},
    {"PPA", 49, 1},
    {"PPS", 50, 1},
    {"PVA", 51, 1},
    {"TPU", 52, 6},
};

#define XT_CATALOGUE_FILAMENT_COUNT (sizeof(xtouch_catalogue_filaments) / sizeof(xtouch_catalogue_filaments[0]))
#define XT_CATALOGUE_PROFILE_COUNT (sizeof(xtouch_catalogue_profiles) / sizeof(xtouch_catalogue_profiles[0]))
#define XT_CATALOGUE_TYPE_COUNT (sizeof(xtouch_catalogue_types) / sizeof(xtouch_catalogue_types[0]))

int xtouch_catalogue_count(void)
{
    return (int)XT_CATALOGUE_FILAMENT_COUNT;
}

bool xtouch_catalogue_get(int index, XTouchMaterial *material)
{
    if (index < 0 || index >= (int)XT_CATALOGUE_FILAMENT_COUNT || material == NULL)
    {
        return false;
    }

    const xtouch_catalogue_filament_t *filament = &xtouch_catalogue_filaments[index];

    memset(material, 0, sizeof(*material));

    strncpy(material->id, filament->id, sizeof(material->id) - 1);
    strncpy(material->type, filament->type, sizeof(material->type) - 1);
    strncpy(material->name, filament->profile, sizeof(material->name) - 1);

    // The colour of the filament, as the printer wants it.
    snprintf(material->color, sizeof(material->color), "%06X", (unsigned int)(filament->hex >> 8));
    strncat(material->color, "FF", sizeof(material->color) - strlen(material->color) - 1);

    material->temp_min = filament->low;
    material->temp_max = filament->high;
    material->stock = 0;
    material->source = XTOUCH_MATERIAL_SOURCE_CATALOGUE;

    return true;
}

// The colour of a filament of the list.
const char *xtouch_catalogue_colour_name(int index)
{
    if (index < 0 || index >= (int)XT_CATALOGUE_FILAMENT_COUNT)
    {
        return "";
    }
    return xtouch_catalogue_filaments[index].colour;
}

// The whole name of a filament of the list: the profile of it and the
// colour of it, the way the printer names a spool.
bool xtouch_catalogue_name(int index, char *out, size_t size)
{
    if (index < 0 || index >= (int)XT_CATALOGUE_FILAMENT_COUNT || out == NULL || size == 0)
    {
        return false;
    }

    const xtouch_catalogue_filament_t *filament = &xtouch_catalogue_filaments[index];

    strncpy(out, filament->profile, size - 1);
    out[size - 1] = '\0';

    if (strcmp(filament->colour, "ANY COLOUR") == 0)
    {
        return true;
    }

    size_t used = strlen(out);
    if (used + 2 < size)
    {
        out[used] = ' ';
        out[used + 1] = '\0';
        used++;
    }

    strncat(out, filament->colour, size - used - 1);

    return true;
}

int xtouch_catalogue_type_count(void)
{
    return (int)XT_CATALOGUE_TYPE_COUNT;
}

const char *xtouch_catalogue_type_name(int type)
{
    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)
    {
        return "";
    }
    return xtouch_catalogue_types[type].name;
}

int xtouch_catalogue_type_profile_count(int type)
{
    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)
    {
        return 0;
    }
    return xtouch_catalogue_types[type].count;
}

int xtouch_catalogue_type_profile(int type, int index)
{
    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)
    {
        return -1;
    }
    if (index < 0 || index >= xtouch_catalogue_types[type].count)
    {
        return -1;
    }
    return xtouch_catalogue_types[type].first + index;
}

int xtouch_catalogue_type_filament_count(int type)
{
    if (type < 0 || type >= (int)XT_CATALOGUE_TYPE_COUNT)
    {
        return 0;
    }

    int total = 0;
    for (int i = 0; i < xtouch_catalogue_types[type].count; i++)
    {
        int profile = xtouch_catalogue_type_profile(type, i);
        if (profile >= 0)
        {
            total += xtouch_catalogue_profiles[profile].count;
        }
    }
    return total;
}

int xtouch_catalogue_profile_count(void)
{
    return (int)XT_CATALOGUE_PROFILE_COUNT;
}

const char *xtouch_catalogue_profile_name(int profile)
{
    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)
    {
        return "";
    }
    return xtouch_catalogue_profiles[profile].name;
}

int xtouch_catalogue_profile_type(int profile)
{
    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)
    {
        return -1;
    }
    return xtouch_catalogue_profiles[profile].type;
}

int xtouch_catalogue_profile_first(int profile)
{
    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)
    {
        return 0;
    }
    return xtouch_catalogue_profiles[profile].first;
}

int xtouch_catalogue_profile_size(int profile)
{
    if (profile < 0 || profile >= (int)XT_CATALOGUE_PROFILE_COUNT)
    {
        return 0;
    }
    return xtouch_catalogue_profiles[profile].count;
}

// The generic material of a kind of material: the filament the printer
// knows without a name of its own. It is the first filament of the
// profile of the kind.
bool xtouch_catalogue_generic(const char *type, XTouchMaterial *material)
{
    if (type == NULL || material == NULL)
    {
        return false;
    }

    for (int profile = 0; profile < (int)XT_CATALOGUE_PROFILE_COUNT; profile++)
    {
        if (strcmp(xtouch_catalogue_profiles[profile].name, type) != 0)
        {
            continue;
        }

        int first = xtouch_catalogue_profiles[profile].first;
        if (first < 0 || first >= (int)XT_CATALOGUE_FILAMENT_COUNT)
        {
            continue;
        }

        // The generic materials are the only filaments of the list with
        // the colour of any colour.
        if (strcmp(xtouch_catalogue_filaments[first].colour, "ANY COLOUR") != 0)
        {
            continue;
        }

        return xtouch_catalogue_get(first, material);
    }

    return false;
}
