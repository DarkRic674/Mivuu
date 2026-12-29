// Sprache: Im Code stehen die deutschen Texte, T() holt die Fassung der gewaehlten Sprache aus lang.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef enum { LANG_DE, LANG_EN, LANG_FR, LANG_ES, LANG_JA, LANGS } Language; // steht so in settings.txt, Neues nur hinten anfuegen
extern int language;
extern const char *const langNames[LANGS];
const char *T(const char *german);         // unbekannte Texte kommen unveraendert zurueck
bool langIs(const char *text, const char *german); // ist text dieses Wort, egal in welcher Sprache?
void langSwap(char *text, size_t cap);     // schon gespeicherten Text (in egal welcher Sprache) in die aktuelle holen
int langLoad(const char *path);             // eigene Texte von der SD-Karte (tools/mivuu_textes.py), liefert die Anzahl. Einmal beim Start
static inline const char *byLang(const char *de, const char *en, const char *fr, const char *es, const char *ja) { const char *all[LANGS] = { de, en, fr, es, ja }; return all[language]; } // Datumsformate und ganze Seiten
