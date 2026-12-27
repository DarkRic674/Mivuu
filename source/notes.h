// Notuu: eigene Notizen. Texte stehen zusammen in einer Datei, Zeichnungen daneben als <id>.png.
#pragma once
#include <stdbool.h>
#include <time.h>

#define NOTES 80
#define NOTE_TEXT 400
#define NOTE_W 288 // Zeichenflaeche
#define NOTE_H 128
typedef struct { int id; bool drawing; time_t when; char dir[48], text[NOTE_TEXT]; } Note; // dir: Ordner des Spiels, zu dem sie gehoert, oder leer
extern Note notes[NOTES]; // die neueste zuerst
extern int noteCount;
void notesLoad(const char *file);
void notesSave(void);
Note *noteAdd(bool drawing, const char *dir, const char *text); // speichert noch nicht; NULL: voll
void noteRemove(int i);
int noteFind(int id); // -1: gibt es nicht
