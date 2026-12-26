// Kleine Webseite im eigenen WLAN: Keys am PC oder Handy einfuegen statt am 3DS abtippen
#pragma once
#include <stdbool.h>
#define PAIR_PORT 8080
typedef struct { char sgdb[80], app[24], secret[64], bot[128], channel[24], name[48]; } PairData;
extern PairData pairData; // Ergebnis, leer = nicht ausgefuellt
bool pairRun(const char *pin, volatile bool *stop); // true: etwas empfangen
bool pairParse(const char *body, const char *pin);  // nur fuer pairRun und Tests
void pairAddress(char *out, int cap);
