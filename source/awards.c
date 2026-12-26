#include "awards.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_MAX 0x10000 // so viel liest auch das Modul
#define PIXELS (AWARD_ICON * AWARD_ICON)

static char *slurp(const char *root, uint64_t title, const char *name)
{
	char path[128];
	snprintf(path, sizeof path, "%s/%016llX/%s", root, (unsigned long long)title, name);
	FILE *f = fopen(path, "rb");
	char *s = f ? malloc(FILE_MAX + 1) : NULL;
	if (s) s[fread(s, 1, FILE_MAX, f)] = 0;
	if (f) fclose(f);
	return s;
}

static char *nextLine(char **at) // ohne Rand; NULL am Ende
{
	char *s = *at;
	if (!s || !*s) return NULL;
	char *e = strchr(s, '\n');
	*at = e ? e + 1 : NULL;
	if (e) *e = 0;
	s += strspn(s, " \t\r");
	for (e = s + strlen(s); e > s && strchr(" \t\r", e[-1]); ) *--e = 0;
	return s;
}

static char *word(char **at) // naechstes Wort, leer am Ende
{
	char *s = *at + strspn(*at, " \t");
	char *e = s + strcspn(s, " \t");
	*at = *e ? e + 1 : e;
	*e = 0;
	return s;
}

static void copyText(char *out, size_t cap, const char *s, size_t n) // UTF-8, ohne Rand
{
	while (n && (*s == ' ' || *s == '\t')) s++, n--;
	while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
	if (n >= cap) for (n = cap - 1; n && (s[n] & 0xC0) == 0x80; ) n--; // kein halbes Zeichen
	memcpy(out, s, n);
	out[n] = 0;
}

static Award *byId(AwardSet *set, const char *id)
{
	for (int i = 0; i < set->count; i++) if (!strcmp(set->list[i].id, id)) return &set->list[i];
	return NULL;
}

static void addLine(AwardSet *set, char *s) // "ID Bedingung Name | Beschreibung | Punkte"
{
	const char *id = word(&s);
	if (!*id || strlen(id) >= sizeof set->list->id || byId(set, id) || set->count == AWARDS) return; // gleiche ID: andere Bedingung zum selben Erfolg
	Award *a = &set->list[set->count];
	memset(a, 0, sizeof *a);
	strcpy(a->id, id);
	const char *how = word(&s);
	a->inParts = !strcmp(how, "@parts");
	if (!a->inParts && strncmp(how, "rc:", 3) && (!*word(&s) || !*word(&s))) return; // Adresse, Groesse, Wert
	const char *bar = strchr(s, '|'), *last = strrchr(s, '|'), *end = s + strlen(s);
	a->points = 10;
	copyText(a->name, sizeof a->name, s, (bar ? bar : end) - s);
	if (!a->name[0]) strcpy(a->name, id);
	if (bar) {
		char *rest;
		const unsigned long p = strtoul(last + 1, &rest, 10);
		if (last > bar && rest > last + 1 && !*rest) { a->points = p; end = last; }
		copyText(a->text, sizeof a->text, bar + 1, end - bar - 1);
	}
	set->count++;
}

typedef struct { char id[64]; bool done; } Part;

bool awardsLoad(const char *root, uint64_t title, AwardSet *out)
{
	memset(out, 0, sizeof *out);
	out->game = title;
	char *file = slurp(root, title, "definitions.txt"), *at, *s;
	if (!file && (at = file = slurp(root, title, "version.txt"))) { // andere Region: nennt den gemeinsamen Ordner
		uint64_t game = 0;
		while ((s = nextLine(&at))) if (!strcmp(word(&s), "game")) game = strtoull(word(&s), NULL, 16);
		free(file);
		file = game && game != title ? slurp(root, game, "definitions.txt") : NULL;
		out->game = game;
	}
	Part *part = file ? calloc(AWARDS, sizeof *part) : NULL;
	out->list = part ? malloc(AWARDS * sizeof(Award)) : NULL;
	if (!out->list) { free(part); free(file); return false; }

	int parts = 0;
	char *missable = calloc(1, FILE_MAX + 1), *m = missable; // Zeilen mit @missable duerfen vor ihren Erfolgen stehen
	for (at = file; (s = nextLine(&at)); ) {
		if (!*s || *s == '#') continue;
		if (*s != '@') { addLine(out, s); continue; }
		const char *key = word(&s);
		if (!strcmp(key, "@missable") && m) m += sprintf(m, "%s ", s);
		if (!strcmp(key, "@part") && parts < AWARDS) {
			const char *id = word(&s);
			snprintf(part[parts].id, sizeof part->id, "%s/%s", id, word(&s));
			bool known = false;
			for (int i = 0; i < parts; i++) known |= !strcmp(part[i].id, part[parts].id);
			parts += !known;
		}
	}
	free(file);
	for (m = missable; m && *m; ) { Award *a = byId(out, word(&m)); if (a) a->missable = true; }
	free(missable);

	at = file = slurp(root, out->game, "progress.txt");
	while ((s = nextLine(&at))) {
		Award *a = byId(out, s);
		if (a) a->done = true;
		for (int i = 0; i < parts; i++) if (!strcmp(part[i].id, s)) part[i].done = true;
	}
	free(file);
	for (int i = 0; i < parts; i++) {
		*strchr(part[i].id, '/') = 0;
		Award *a = byId(out, part[i].id);
		if (a) { a->parts++; a->partsDone += part[i].done; }
	}
	free(part);

	int n = 0;
	for (int i = 0; i < out->count; i++) {
		const Award *a = &out->list[i];
		if (a->inParts && !a->parts) continue;
		out->points += a->points;
		if (a->done) { out->done++; out->earned += a->points; }
		if (n != i) out->list[n] = *a;
		n++;
	}
	out->count = n;
	if (n) return true;
	free(out->list);
	out->list = NULL;
	return false;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// icons.bin: "A3IC", Format 1, Anzahl, dann je 40 Bytes: ID, Stelle des Bilds, Stelle des gesperrten Bilds (0: selbst abdunkeln)
bool awardsIcon(const char *root, uint64_t game, const Award *a, uint16_t *out)
{
	char path[128];
	uint8_t e[40];
	uint32_t at = 0;
	bool grey = false;
	snprintf(path, sizeof path, "%s/%016llX/icons.bin", root, (unsigned long long)game);
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	if (fread(e, 1, 8, f) == 8 && !memcmp(e, "A3IC\1\0", 6))
		for (int n = e[6] | e[7] << 8; n > 0 && !at && fread(e, 1, sizeof e, f) == sizeof e; n--)
			if (!strncmp((char *)e, a->id, 32)) {
				at = le32(e + 32);
				if (!a->done) { if (le32(e + 36)) at = le32(e + 36); else grey = true; }
			}
	const bool ok = at && !fseek(f, at, SEEK_SET) && fread(out, 2, PIXELS, f) == PIXELS;
	fclose(f);
	for (int i = 0; ok && i < PIXELS; i++) {
		unsigned p = out[i], r = p >> 11, g = p >> 6 & 31, b = p & 31;
		if (grey) r = g = b = (r * 3 + g * 6 + b) / 18;
		out[i] = p ? r << 11 | g << 6 | b << 1 | 1 : 0;
	}
	return ok;
}
