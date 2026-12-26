// Kleiner JSON-Leser fuer die Antworten von SteamGridDB und Discord
#pragma once
#include <stdbool.h>
#include <stddef.h>
// Liest einen String ab dem Anfuehrungszeichen, liefert das Zeichen danach.
const char *jsonString(const char *p, char *out, size_t cap);
// Schreibt text als JSON-String mit Anfuehrungszeichen. Liefert die Laenge.
size_t jsonQuote(char *out, size_t cap, const char *text);
// Ruft fn fuer jedes Feld der Objekte im ersten Array auf, auch fuer Unterobjekte ("author.username").
typedef void (*JsonField)(void *ctx, int index, const char *key, const char *value);
int jsonEach(const char *s, int max, JsonField fn, void *ctx);
// Liest ein Textfeld oder eine Zahl aus einem einzelnen Objekt, auch "error" oder "user.id".
bool jsonGet(const char *object, const char *key, char *out, size_t cap);
