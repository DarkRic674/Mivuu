// Carduu (Karten anderer Spieler) und Pulsuu (was gerade gespielt wird). Der Server dazu liegt in server/.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "mii.h"

#define CARDS 300
#define CARD_NEW 5                 // so viele kommen hoechstens auf einmal
#define PULSE_GAMES 5
typedef struct { uint64_t id; unsigned minutes; char title[100]; } CardGame;
typedef struct {
	char id[21], name[44], mii[MII_CODE], country[3];
	unsigned hours, awards;
	int gameCount;
	CardGame games[3];
	time_t when;
	bool fresh;                    // noch nicht angesehen
} Card;
typedef struct { int online, today, count; struct { uint64_t id; int players; char title[100]; } game[PULSE_GAMES]; } Pulse; // title leer: nur eine Person spielt es

extern Card *cards;                // die neueste zuerst
extern int cardCount;
void cardsLoad(const char *file);
void cardsSave(void);
bool cardAdd(const Card *c);       // false: gab es schon, dann nur aktualisiert
void cardRemove(int i);
const char *countryName(const char *code); // leer, wenn unbekannt oder nicht angegeben

int cloudParse(const char *reply, Pulse *p, Card *out, int max); // Zahl der Karten, -1: keine Antwort von unserem Server
bool cloudKey(const char *file, char key[33]);                   // laden oder einmalig auswuerfeln
// me: eigene Karte oder NULL, title: Spiel, das gleich startet, oder NULL. got: Kennungen der zuletzt erhaltenen Karten
char *cloudPing(const char *host, int port, const char *key, const Card *me, uint64_t playing, const char *title, const Card *got, int gotCount, int *status);
bool cloudSay(const char *host, int port, const char *key, const char *what, const char *other, int *status); // "report" oder "delete"
