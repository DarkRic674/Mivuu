#pragma once
#include <stdint.h>
#define MII_BYTES 0x60
#define MII_CODE 95
// Wandelt ein 3DS-Mii (CFLStoreData) in den Code, mit dem Nintendos Mii Studio ein Bild rendert.
void miiStudioCode(const uint8_t mii[MII_BYTES], char out[MII_CODE]);
