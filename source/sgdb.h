// SteamGridDB: Spiel suchen, Bilder auflisten, Vorschaubild laden
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>

typedef enum { ART_COVER, ART_HERO, ART_LOGO, ART_KINDS } ArtKind;
typedef struct { int id; char name[96]; } SgdbGame;
#define SGDB_GAMES 8
#define SGDB_IMAGES 48
typedef char SgdbUrl[200];

extern char sgdbKey[80];
int sgdbSearch(const char *term, SgdbGame *out, int *status);         // Anzahl Treffer
int sgdbList(int game, ArtKind kind, bool animated, SgdbUrl *out, int *status); // Anzahl Bilder
uint8_t *sgdbFetch(const char *url, size_t part, size_t *len, int *status); // part: nur so viele Bytes vom Anfang, 0 = alles
bool sgdbFile(const char *url, FILE *to, size_t max, volatile int *percent, int *status);
bool sgdbAuto(const char *name, ArtKind kind, uint8_t **data, size_t *len, int *status); // bester Treffer
const char *sgdbError(int status);
