#include "update.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "stb_image.h"

#define INSIDE "3ds/Mivuu/"   // nur diese Dateien der ZIP
#define APP_FILE "Mivuu.3dsx"
#define NUMBER_FILE "stand.txt"
#define READY_FILE "fertig.txt" // kommt zuletzt: ohne sie gilt das Bereitgelegte als unvollstaendig
#define ZIP_MAX (16 * 1024 * 1024)

int updateNumber(const char *tag)
{
	int major = 0, minor = 0;
	if (*tag == 'v' || *tag == 'V') tag++;
	return sscanf(tag, "%d.%d", &major, &minor) >= 1 && major > 0 && major < 100000 && minor >= 0 && minor < 1000 ? major * 1000 + minor : 0;
}

typedef struct { char name[64], url[256], digest[80]; size_t size; } Asset;
static void assetField(void *ctx, int i, const char *key, const char *v)
{
	Asset *a = (Asset *)ctx + i;
	if (!strcmp(key, "name")) jsonString(v, a->name, sizeof a->name);
	else if (!strcmp(key, "browser_download_url")) jsonString(v, a->url, sizeof a->url);
	else if (!strcmp(key, "digest")) jsonString(v, a->digest, sizeof a->digest);
	else if (!strcmp(key, "size")) a->size = strtoul(v, NULL, 10);
}

bool updateParse(const char *json, Update *u)
{
	char tag[24];
	static Asset list[8];
	memset(u, 0, sizeof *u);
	memset(list, 0, sizeof list);
	if (!jsonGet(json, "tag_name", tag, sizeof tag) || !updateNumber(tag)) return false;
	const char *assets = strstr(json, "\"assets\"");
	const int n = assets ? jsonEach(assets, 8, assetField, list) : 0;
	for (int i = 0; i < n; i++) {
		const Asset *a = &list[i];
		if (strcmp(a->name, UPDATE_ZIP) || strncmp(a->digest, "sha256:", 7) || strlen(a->digest) != 71 || !a->size || a->size > ZIP_MAX) continue;
		snprintf(u->tag, sizeof u->tag, "%s", tag + (tag[0] == 'v' || tag[0] == 'V'));
		strcpy(u->url, a->url);
		strcpy(u->sha, a->digest + 7);
		u->size = a->size;
		return true;
	}
	return false;
}

static uint32_t crc32(const uint8_t *p, size_t n)
{
	static uint32_t t[256];
	if (!t[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320 : c >> 1; t[i] = c; }
	uint32_t c = ~0u;
	while (n--) c = c >> 8 ^ t[(c ^ *p++) & 255];
	return ~c;
}

static uint32_t rd(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | p[n]; return v; }

static bool save(const char *dir, const char *name, const void *data, size_t n)
{
	char path[160];
	snprintf(path, sizeof path, "%s/%s", dir, name);
	FILE *f = fopen(path, "wb");
	if (!f) return false;
	const bool ok = fwrite(data, 1, n, f) == n;
	return !fclose(f) && ok;
}

static void clear(const char *dir)
{
	char names[24][48], path[160];
	int n = 0;
	DIR *d = opendir(dir);
	if (!d) return;
	snprintf(path, sizeof path, "%s/" READY_FILE, dir);
	remove(path); // zuerst, sonst gilt ein halb geleerter Ordner als fertig
	for (struct dirent *e; n < 24 && (e = readdir(d)); ) if (e->d_name[0] != '.' && strlen(e->d_name) < sizeof names[0]) strcpy(names[n++], e->d_name);
	closedir(d);
	while (n--) { snprintf(path, sizeof path, "%s/%s", dir, names[n]); remove(path); }
	rmdir(dir);
}

UpdateError updateUnpack(const uint8_t *zip, size_t size, const char *dir)
{
	clear(dir);
	mkdir(dir, 0777);
	size_t end = size;
	for (size_t i = size < 22 ? 0 : size - 22 + 1; i-- && size - i < 66000; ) if (rd(zip + i, 4) == 0x06054B50) { end = i; break; }
	if (end == size) return UP_BROKEN;
	size_t at = rd(zip + end + 16, 4);
	bool app = false, number = false;
	for (int left = rd(zip + end + 10, 2); left > 0; left--) {
		if (at + 46 > end || rd(zip + at, 4) != 0x02014B50) return UP_BROKEN;
		const uint8_t *c = zip + at;
		const uint32_t method = rd(c + 10, 2), crc = rd(c + 16, 4), packed = rd(c + 20, 4), full = rd(c + 24, 4), len = rd(c + 28, 2), from = rd(c + 42, 4);
		char name[48];
		if (at + 46 + len > end) return UP_BROKEN;
		at += 46 + len + rd(c + 30, 2) + rd(c + 32, 2);
		const size_t root = strlen(INSIDE);
		if (len <= root || memcmp(c + 46, INSIDE, root)) continue;
		if (len - root >= sizeof name) return UP_BROKEN;
		memcpy(name, c + 46 + root, len - root);
		name[len - root] = 0;
		if (name[0] == '.' || strpbrk(name, "/\\:") || !strcmp(name, READY_FILE)) return UP_BROKEN;
		if (from > end || end - from < 30 || rd(zip + from, 4) != 0x04034B50) return UP_BROKEN;
		const size_t data = from + 30 + rd(zip + from + 26, 2) + rd(zip + from + 28, 2);
		if (data > end || packed > end - data || full > ZIP_MAX || (method != 0 && method != 8) || (!method && packed != full)) return UP_BROKEN;
		char *out = NULL;
		if (method) {
			if (!(out = malloc(full + 1))) return UP_MEMORY;
			if (stbi_zlib_decode_noheader_buffer(out, full, (const char *)zip + data, packed) != (int)full) { free(out); return UP_BROKEN; }
		}
		const uint8_t *file = method ? (uint8_t *)out : zip + data;
		UpdateError e = crc32(file, full) != crc ? UP_BROKEN : UP_OK;
		if (!strcmp(name, APP_FILE)) { app = true; if (full < 1024 || memcmp(file, "3DSX", 4)) e = UP_BROKEN; }
		if (!strcmp(name, NUMBER_FILE)) number = true;
		if (!e && !save(dir, name, file, full)) e = UP_CARD;
		free(out);
		if (e) { clear(dir); return e; }
	}
	if (!app || !number) { clear(dir); return UP_BROKEN; }
	return save(dir, READY_FILE, "1", 1) ? UP_OK : UP_CARD;
}

static int number(const char *dir)
{
	char path[160];
	int n = 0;
	snprintf(path, sizeof path, "%s/" NUMBER_FILE, dir);
	FILE *f = fopen(path, "r");
	if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); }
	return n;
}

static bool swap(const char *dir, const char *to, const char *name) // die alte Datei verschwindet erst, wenn die neue sitzt
{
	char a[160], b[160], old[170];
	snprintf(a, sizeof a, "%s/%s", dir, name);
	snprintf(b, sizeof b, "%s/%s", to, name);
	snprintf(old, sizeof old, "%s.alt", b);
	if (access(a, F_OK)) return true; // beim letzten Mal schon getauscht
	if (!access(b, F_OK)) { remove(old); if (rename(b, old)) return false; }
	if (rename(a, b)) { rename(old, b); return false; }
	remove(old);
	return true;
}

bool updateApply(const char *dir, const char *to)
{
	char path[160], names[24][48];
	int n = 0;
	snprintf(path, sizeof path, "%s.zip", dir);
	remove(path); // Rest von einem Download, der mitten drin aufhoerte
	snprintf(path, sizeof path, "%s/" READY_FILE, dir);
	if (access(path, F_OK)) return false;
	if (number(dir) <= number(to)) { clear(dir); return false; } // inzwischen von Hand etwas Neueres kopiert
	if (!swap(dir, to, APP_FILE)) return false; // das Programm zuerst, die Nummer zuletzt: bricht es ab, geht es beim naechsten Start weiter
	DIR *d = opendir(dir);
	for (struct dirent *e; d && n < 24 && (e = readdir(d)); )
		if (e->d_name[0] != '.' && strlen(e->d_name) < sizeof names[0] && strcmp(e->d_name, READY_FILE) && strcmp(e->d_name, NUMBER_FILE)) strcpy(names[n++], e->d_name);
	if (d) closedir(d);
	while (n--) swap(dir, to, names[n]);
	if (!swap(dir, to, NUMBER_FILE)) return false;
	clear(dir);
	return true;
}

#ifdef __3DS__
#include <3ds.h>
#include <mbedtls/sha256.h>
#include "net.h"
#include "lang.h"
#ifndef GITHUB_API
#define GITHUB_API "api.github.com"
#define GITHUB_PORT 443
#define GITHUB_HOST(h) (!strcmp(h, "github.com") || (strlen(h) > 22 && !strcmp(h + strlen(h) - 22, ".githubusercontent.com")))
#endif

bool updateCheck(Update *u, int *status)
{
	size_t len;
	u8 *b = netGet(GITHUB_API, GITHUB_PORT, "/repos/Z1qwerwe/Mivuu/releases/latest", NULL, &len, status);
	const bool ok = b && *status == 200 && updateParse((char *)b, u);
	if (b && *status == 200 && !ok) *status = NET_BAD_REPLY;
	free(b);
	netNote("Update-Suche: %d, %s", *status, ok ? u->tag : "-");
	return ok;
}

static bool fetch(const char *url, FILE *f, size_t size, volatile int *percent, int *status) // GitHub leitet auf einen anderen Server weiter
{
	static char next[2048], host[64], path[2048];
	snprintf(next, sizeof next, "%s", url);
	for (int hop = 0; hop < 5; hop++) {
		int port = 443;
		path[0] = '/';
		*status = NET_BAD_REPLY;
		if (sscanf(next, "https://%63[^/]/%2046s", host, path + 1) != 2) return false;
		char *colon = strchr(host, ':');
		if (colon) { port = atoi(colon + 1); *colon = 0; }
		if (!GITHUB_HOST(host)) return false;
		if (netFile(host, port, path, f, size, percent, status)) return true;
		if ((*status != 301 && *status != 302 && *status != 307 && *status != 308) || !netMoved[0]) return false;
		snprintf(next, sizeof next, "%s", netMoved);
		rewind(f);
	}
	return false;
}

UpdateError updateLoad(const Update *u, const char *dir, volatile int *percent, volatile int *step, int *status)
{
	char tmp[80], hex[65];
	u8 sum[32], *zip = NULL;
	*percent = *step = 0;
	snprintf(tmp, sizeof tmp, "%s.zip", dir);
	FILE *f = fopen(tmp, "wb");
	if (!f) return UP_CARD;
	setvbuf(f, NULL, _IOFBF, 32 * 1024);
	const bool got = fetch(u->url, f, u->size, percent, status), wrote = !ferror(f);
	UpdateError e = fclose(f) || !wrote ? UP_CARD : got ? UP_OK : UP_NET;
	if (!e) {
		*step = 1;
		if (!(zip = malloc(u->size + 1))) e = UP_MEMORY;
		else if (!(f = fopen(tmp, "rb"))) e = UP_CARD;
		else {
			const size_t n = fread(zip, 1, u->size + 1, f);
			fclose(f);
			if (mbedtls_sha256_ret(zip, n, sum, 0)) e = UP_BROKEN;
			for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", sum[i]);
			if (!e && (n != u->size || strcmp(hex, u->sha))) e = UP_BROKEN;
			if (!e) e = updateUnpack(zip, n, dir);
		}
		free(zip);
	}
	remove(tmp);
	if (!e && netAbort) { clear(dir); e = UP_NET; } // beim Auspacken abgebrochen
	netNote("Update laden: Status %d, Fehler %d", *status, e);
	return e;
}
#endif
