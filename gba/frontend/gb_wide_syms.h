#pragma once
// Made by tools from pret's pokegold and pokecrystal symbol files (their builds match these cartridges):
// where the Game Boy wide layer (gb_wide.h) reads each game's map. Do not edit by hand.
#include <cstdint>

namespace GbWide {
struct Gen2Place { const char* sha1; const char* name; bool crystal;
    uint16_t mapBlocks, mapAnchor, metaX, metaY, bgAnchor, mapWidth, borderBlock, blocksBank, blocksAddr, tilesetPals, mapGroup;
    uint8_t palsBank, groupPalsBank; uint16_t groupPals; };
inline const Gen2Place kGen2[] = {
    { "d8b8a3600a465308c9953dfa04f0081c05bdcb94", "Gold (US/Europe)", false, 0xC700, 0xD07D, 0xD080, 0xD07F, 0xD05B, 0xD088, 0xD086, 0xD0C5, 0xD0C6, 0xD0CF, 0xDA00, 0x02, 0x02, 0x45D7 },
    { "49b163f7e57702bc939d642a18f591de55d92dae", "Silver (US/Europe)", false, 0xC700, 0xD07D, 0xD080, 0xD07F, 0xD05B, 0xD088, 0xD086, 0xD0C5, 0xD0C6, 0xD0CF, 0xDA00, 0x02, 0x02, 0x45D7 },
    { "f4cd194bdee0d04ca4eac29e09b8e4e9d818c133", "Crystal 1.0 (US/Europe)", true, 0xC800, 0xD194, 0xD197, 0xD196, 0xD152, 0xD19F, 0xD19D, 0xD1DC, 0xD1DD, 0xD1E6, 0xDCB5, 0x13, 0x13, 0x4E05 },
    { "f2f52230b536214ef7c9924f483392993e226cfb", "Crystal 1.1 (US/Europe)", true, 0xC800, 0xD194, 0xD197, 0xD196, 0xD152, 0xD19F, 0xD19D, 0xD1DC, 0xD1DD, 0xD1E6, 0xDCB5, 0x13, 0x13, 0x4E05 },
};
}

namespace GbWide {
struct Gen1Place { const char* sha1; const char* name;
    uint16_t overworldMap, viewPtr, xBlock, yBlock, vramPtr, mapWidth, tilesetBank, blocksPtr; };
inline const Gen1Place kGen1[] = {
    { "ea9bcae617fdf159b045185467ae58b2e4a48b9a", "Red (US/Europe)", 0xC6E8, 0xD35F, 0xD364, 0xD363, 0xD526, 0xD369, 0xD52B, 0xD52C },
    { "d7037c83e1ae5b39bde3c30787637ba1d4c48ce2", "Blue (US/Europe)", 0xC6E8, 0xD35F, 0xD364, 0xD363, 0xD526, 0xD369, 0xD52B, 0xD52C },
    { "cc7d03262ebfaf2f06772c1a480c7d9d5f4a38e1", "Yellow (US/Europe)", 0xC6E8, 0xD35E, 0xD363, 0xD362, 0xD525, 0xD368, 0xD52A, 0xD52B },
};
}
