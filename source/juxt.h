// Oeffentliche Posts aus Juxt (Pretendos Miiverse-Nachfolger), ohne Anmeldung
#pragma once
#include <stddef.h>
#include <stdint.h>

#define JUXT_POSTS 12
typedef struct { char name[48], game[64], text[600], face[200]; } JuxtPost;
int juxtParse(const char *html, JuxtPost *out, int max); // Posts ohne Spoiler und ohne geloeschte
int juxtLoad(JuxtPost *out, unsigned seed, int *status); // gemischt aus zufaelligen Communitys
uint8_t *juxtFace(const char *url, size_t *len, int *status);
const char *juxtError(int status);
