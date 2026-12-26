// Erfolge aus den Dateien von "3DS Achievements" (github.com/LiamTrader43/3ds-Achievements) unter /achievements/games.
// Dessen Modul prueft und speichert im Spiel, hier wird nur gelesen. Kein 3DS-Code, damit es am PC testbar ist.
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define AWARDS 256
#define AWARD_ICON 48
typedef struct { char id[32], name[64], text[256]; uint16_t points; bool done, missable, inParts; int parts, partsDone; } Award;
typedef struct { uint64_t game; int count, done, points, earned; Award *list; } AwardSet; // game: Ordner, den alle Regionen teilen

bool awardsLoad(const char *root, uint64_t title, AwardSet *out);  // false: fuer den Titel gibt es keine Erfolge; list mit free() freigeben
bool awardsIcon(const char *root, uint64_t game, const Award *a, uint16_t *out); // 48x48 im Kachelformat, RGBA5551
