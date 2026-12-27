// HTTPS-GET mit gepruefter Zertifikatskette (mbedTLS). Nur aus einem Thread benutzen.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>

enum { NET_OK, NET_NO_WIFI = -1, NET_CONNECT = -2, NET_TLS = -3, NET_BAD_REPLY = -4, NET_TOO_BIG = -5 };

// Liefert einen malloc-Puffer (0-terminiert) oder NULL; *status = HTTP-Code oder NET_*-Fehler.
// auth: ganzer Wert des Authorization-Kopfs oder NULL.
uint8_t *netGet(const char *host, int port, const char *path, const char *auth, size_t *len, int *status);
// Andere Methoden. body faengt mit { an: JSON, sonst Formular. Wird nie doppelt gesendet.
uint8_t *netSend(const char *method, const char *host, int port, const char *path, const char *auth, const char *body, size_t *len, int *status);
uint8_t *netPost(const char *host, int port, const char *path, const char *body, size_t *len, int *status); // darf doppelt ankommen, nutzt dafuer offene Verbindungen
bool netRandom(uint8_t *out, size_t n);
uint8_t *netPart(const char *host, int port, const char *path, size_t want, size_t *len, int *status); // nur die ersten want Bytes
bool netFile(const char *host, int port, const char *path, FILE *to, size_t max, volatile int *percent, int *status); // grosse Datei direkt auf die Karte
bool netReady(void);                   // Netzwerkdienst starten, false: kein WLAN
void netClose(void);
void netNote(const char *fmt, ...);     // Zeile ins Protokoll
extern volatile bool netAbort;         // beim Beenden setzen, bricht Wartezeiten ab
extern char netMoved[2048];             // Ziel der letzten Weiterleitung oder leer
extern volatile bool netHeavy;         // rechnet gerade am TLS-Handshake, braucht viel CPU
extern const char *volatile netStage;  // was gerade passiert, fuer die Anzeige
extern const char *netLog;             // Protokoll der letzten Verbindungen (ohne API-Key)
