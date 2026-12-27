#include "notes.h"
#include "disk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Note notes[NOTES];
int noteCount;
static char path[128];

// Eine Zeile je Notiz: Nummer, Art, Zeit, Spiel, Text. Zeilenumbrueche im Text stehen als \n.
void notesLoad(const char *file)
{
	static char line[NOTE_TEXT * 2 + 120];
	snprintf(path, sizeof path, "%s", file);
	diskRescue(path);
	noteCount = 0;
	FILE *f = fopen(path, "r");
	while (f && noteCount < NOTES && fgets(line, sizeof line, f)) {
		Note *n = &notes[noteCount];
		char kind, *p = line;
		long long when;
		memset(n, 0, sizeof *n);
		line[strcspn(line, "\r\n")] = 0;
		if (sscanf(line, "%d\t%c\t%lld", &n->id, &kind, &when) != 3 || n->id < 1 || noteFind(n->id) >= 0) continue;
		n->drawing = kind == 'z';
		n->when = when;
		for (int i = 0; i < 3 && p; i++) if ((p = strchr(p, '\t'))) p++;
		char *tab = p ? strchr(p, '\t') : NULL;
		if (!tab) continue;
		*tab++ = 0;
		snprintf(n->dir, sizeof n->dir, "%s", p);
		size_t k = 0;
		for (; *tab && k < sizeof n->text - 1; tab++) {
			if (tab[0] == '\\' && tab[1]) { tab++; n->text[k++] = *tab == 'n' ? '\n' : *tab; }
			else n->text[k++] = *tab;
		}
		noteCount++;
	}
	if (f) fclose(f);
}

void notesSave(void)
{
	DiskFile d;
	FILE *f = diskBegin(&d);
	if (!f) return;
	for (int i = 0; i < noteCount; i++) {
		const Note *n = &notes[i];
		fprintf(f, "%d\t%c\t%lld\t%s\t", n->id, n->drawing ? 'z' : 't', (long long)n->when, n->dir);
		for (const char *p = n->text; *p; p++) {
			if (*p == '\n') fputs("\\n", f);
			else if (*p == '\\') fputs("\\\\", f);
			else if (*p != '\r') fputc(*p == '\t' ? ' ' : *p, f);
		}
		fputc('\n', f);
	}
	diskEnd(&d, path);
}

int noteFind(int id)
{
	for (int i = 0; i < noteCount; i++) if (notes[i].id == id) return i;
	return -1;
}

Note *noteAdd(bool drawing, const char *dir, const char *text)
{
	int id = 1;
	if (noteCount == NOTES) return NULL;
	for (int i = 0; i < noteCount; i++) if (notes[i].id >= id) id = notes[i].id + 1;
	memmove(&notes[1], &notes[0], noteCount++ * sizeof *notes);
	notes[0] = (Note){ .id = id, .drawing = drawing, .when = time(NULL) };
	snprintf(notes[0].dir, sizeof notes[0].dir, "%s", dir);
	snprintf(notes[0].text, sizeof notes[0].text, "%s", text);
	return &notes[0];
}

void noteRemove(int i)
{
	memmove(&notes[i], &notes[i + 1], (--noteCount - i) * sizeof *notes);
}
