// Sprache: Im Code stehen die deutschen Texte, T() holt die englische Fassung aus lang.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>
extern bool english;
const char *T(const char *german);         // unbekannte Texte kommen unveraendert zurueck
void langSwap(char *text, size_t cap);     // schon gespeicherten Text (in egal welcher Sprache) in die aktuelle holen
