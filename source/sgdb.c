#include "sgdb.h"
#include "lang.h"
#include "json.h"
#include "net.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifndef API_HOST
#define API_HOST "www.steamgriddb.com"
#define API_PORT 443
#define CDN_DOMAIN "steamgriddb.com"
#endif

char sgdbKey[80];

static void encode(char *dst, size_t cap, const char *src)
{
	size_t n = 0;
	for (; *src && n + 4 < cap; src++) {
		unsigned char c = *src;
		if (isalnum(c) || strchr("-_.~", c)) dst[n++] = c;
		else n += sprintf(dst + n, "%%%02X", c);
	}
	dst[n] = 0;
}

static void gameField(void *ctx, int i, const char *key, const char *v)
{
	SgdbGame *g = (SgdbGame *)ctx + i;
	if (!strcmp(key, "id")) g->id = atoi(v);
	if (!strcmp(key, "name")) jsonString(v, g->name, sizeof g->name);
}

static void imageField(void *ctx, int i, const char *key, const char *v)
{
	if (!strcmp(key, "thumb")) jsonString(v, ((SgdbUrl *)ctx)[i], sizeof(SgdbUrl));
}

static void urlField(void *ctx, int i, const char *key, const char *v)
{
	if (!strcmp(key, "url")) jsonString(v, ((SgdbUrl *)ctx)[i], sizeof(SgdbUrl));
}

static uint8_t *api(const char *path, int *status)
{
	size_t len;
	char auth[96];
	snprintf(auth, sizeof auth, "Bearer %s", sgdbKey);
	uint8_t *b = netGet(API_HOST, API_PORT, path, auth, &len, status);
	if (b && *status != 200) { free(b); b = NULL; }
	return b;
}

int sgdbSearch(const char *term, SgdbGame *out, int *status)
{
	char path[600] = "/api/v2/search/autocomplete/";
	size_t n = strlen(path);
	encode(path + n, sizeof path - n, term);
	uint8_t *b = api(path, status);
	if (!b) return 0;
	memset(out, 0, sizeof *out * SGDB_GAMES);
	int count = jsonEach((char *)b, SGDB_GAMES, gameField, out);
	free(b);
	return count;
}

int sgdbList(int game, ArtKind kind, bool animated, SgdbUrl *out, int *status)
{
	static const char *what[ART_KINDS] = { "grids", "heroes", "logos" };
	static const char *still[ART_KINDS] = { "dimensions=512x512,1024x1024&mimes=image/png,image/jpeg", "mimes=image/png,image/jpeg", "mimes=image/png" };
	char path[240];
	// Quadratische Cover gibt es kaum animiert, darum dort auch die hohen (werden mittig zugeschnitten).
	snprintf(path, sizeof path, "/api/v2/%s/game/%d?%s&types=%s&nsfw=false", what[kind], game,
		!animated ? still[kind] : kind == ART_COVER ? "dimensions=512x512,1024x1024,600x900&mimes=image/webp,image/png&epilepsy=false" : "mimes=image/webp,image/png&epilepsy=false",
		animated ? "animated" : "static");
	uint8_t *b = api(path, status);
	if (!b) return 0;
	memset(out, 0, sizeof(SgdbUrl) * SGDB_IMAGES);
	int count = jsonEach((char *)b, SGDB_IMAGES, animated ? urlField : imageField, out); // Vorschauen von Animationen sind WebM-Videos
	free(b);
	return count;
}

static bool split(const char *url, char host[64], char path[200], int *port)
{
	*port = 443;
	if (sscanf(url, "https://%63[^/]/%198s", host, path + 1) != 2) return false;
	path[0] = '/';
	char *colon = strchr(host, ':');
	if (colon) { *port = atoi(colon + 1); *colon = 0; }
	size_t h = strlen(host), d = strlen(CDN_DOMAIN); // nur Bilder von SteamGridDB selbst laden
	return h >= d && !strcmp(host + h - d, CDN_DOMAIN) && (h == d || host[h - d - 1] == '.');
}

uint8_t *sgdbFetch(const char *url, size_t part, size_t *len, int *status)
{
	char host[64], path[200];
	int port;
	*status = NET_BAD_REPLY;
	if (!split(url, host, path, &port)) return NULL;
	uint8_t *b = part ? netPart(host, port, path, part, len, status) : netGet(host, port, path, NULL, len, status);
	if (b && *status != 200) { free(b); b = NULL; }
	return b;
}

bool sgdbFile(const char *url, FILE *to, size_t max, volatile int *percent, int *status)
{
	char host[64], path[200];
	int port;
	*status = NET_BAD_REPLY;
	return split(url, host, path, &port) && netFile(host, port, path, to, max, percent, status);
}

bool sgdbAuto(const char *name, ArtKind kind, uint8_t **data, size_t *len, int *status)
{
	static char lastName[128];
	static SgdbGame games[SGDB_GAMES];
	static SgdbUrl urls[SGDB_IMAGES];
	static int found;
	if (strcmp(name, lastName)) { // Cover, Hero und Logo desselben Spiels brauchen nur eine Suche
		char shortName[128];
		found = sgdbSearch(name, games, status);
		if (!found && *status == 200) {
			snprintf(shortName, sizeof shortName, "%s", name);
			shortName[strcspn(shortName, ":-(")] = 0;
			if (strlen(shortName) > 2 && strcmp(shortName, name)) found = sgdbSearch(shortName, games, status);
		}
		if (*status != 200) { lastName[0] = 0; return false; }
		snprintf(lastName, sizeof lastName, "%s", name);
	}
	*status = 200;
	if (!found || !sgdbList(games[0].id, kind, false, urls, status)) return false;
	return (*data = sgdbFetch(urls[0], 0, len, status)) != NULL;
}

const char *sgdbError(int status)
{
	switch (status) {
	case NET_NO_WIFI: return T("WLAN ist aus");
	case NET_CONNECT: return T("Keine Verbindung");
	case NET_TLS: return T("Sichere Verbindung klappt nicht");
	case NET_TOO_BIG: return T("Datei ist zu groß");
	case NET_BAD_REPLY: return T("Unerwartete Antwort");
	case 401: case 403: return T("API-Key wird nicht akzeptiert");
	case 429: return T("Zu viele Anfragen, kurz warten");
	default: return T("SteamGridDB antwortet nicht");
	}
}
