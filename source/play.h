// Spielzeit aus dem Verlauf, den der 3DS fuer das Aktivitaetsprotokoll fuehrt
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { PLAY_MAX = 0x11D28, PLAY_TOP = 5 }; // so viele Eintraege hebt der 3DS auf
typedef struct {
	uint32_t total, month[12], longest, starts; // Minuten; starts: Starts des am haeufigsten gestarteten Spiels
	int days, longestItem, mostItem;            // -1: Spiel ist nicht mehr installiert
	int top[PLAY_TOP];                          // -1: keins
} PlayYear;

void playEvent(uint64_t title, int type, uint32_t minute); // Eintraege der Reihe nach, aelteste zuerst
void playBegin(const uint64_t *titles, int count, uint64_t self, int year); // self zaehlt nicht mit
uint32_t playMinutes(int index);                           // Index aus playBegin
uint32_t playYearMinutes(int index);
uint32_t playLast(int index);                              // Minute seit 2000, 0 = nie
const PlayYear *playYear(void);
bool playLoad(const uint64_t *titles, int count, uint64_t self, int year); // false: der 3DS gibt den Verlauf nicht her
