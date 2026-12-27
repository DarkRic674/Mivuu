// Eigene Musik: Alben sind Ordner in music/. Kein 3DS-Code, damit es auch am PC testbar ist.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Song Song;
Song *songOpen(const char *path);                          // mp3, ogg, flac, wav; NULL: geht nicht
void songClose(Song *s);
int songRate(const Song *s);
float songLength(const Song *s);                           // Sekunden, bei MP3 ohne Angabe geschaetzt
size_t songRead(Song *s, int16_t *stereo, size_t frames);  // immer zwei Kanaele; weniger als verlangt: zu Ende
void songSeek(Song *s, float seconds);

typedef struct { char title[96], artist[64], album[96]; int track; } SongTag;
void songTag(const char *path, SongTag *tag, uint8_t **cover, size_t *coverLen); // cover darf NULL sein, sonst mit free() freigeben

#define ALBUMS 100
#define ALBUM_TRACKS 300
typedef struct { char dir[160], name[96], artist[64]; int count; } Album; // dir ohne Schraegstrich am Ende
typedef struct { char file[120], title[96]; } Track;
int albumsScan(const char *root, Album *out, int max, volatile int *done, const volatile bool *stop); // liest Neues ein und merkt es sich in <album>/mivuu.txt
int albumTracks(const Album *a, Track *out, int max);
