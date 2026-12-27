// Alles, worauf die Oberflaeche nie warten darf: Speichern auf die SD-Karte, Protokoll, Akku, Schritte, Kartenslot, neue Ordner.
// Auf langsamen Karten dauert ein einziges Speichern Sekunden, solange stand vorher das ganze Bild.
#pragma once
#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>
typedef struct { char *data; size_t size; FILE *f; } DiskFile;
FILE *diskBegin(DiskFile *d);                    // schreibt in den Speicher, NULL: kein Speicher
void diskEnd(DiskFile *d, const char *path);     // ab hier im Hintergrund: erst daneben schreiben, dann tauschen
void diskText(const char *path, const char *text);
void diskFlush(void);                            // warten, bis alles geschrieben ist: vor dem Lesen eigener Dateien
void diskRescue(const char *path);               // Strom weg zwischen Loeschen und Umbenennen: das Neue zurueckholen
void diskLog(const char *path, const char *line);
void diskStart(void (*poll)(unsigned tick));     // poll laeuft alle 300 ms im Hintergrund
void diskIdle(void);                             // aus poll heraus: Wartendes schreiben
void diskExit(void);                             // schreibt alles zu Ende
