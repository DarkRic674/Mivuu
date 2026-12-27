#include "home.h"
#include "lang.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *lineOf(const char *ini, const char *key, const char **value) // Zeilenanfang und Stelle hinter dem =
{
	const size_t n = strlen(key);
	for (const char *p = ini; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : NULL) {
		if (strncmp(p, key, n)) continue;
		const char *v = p + n;
		while (*v == ' ' || *v == '\t') v++;
		if (*v++ != '=') continue;
		while (*v == ' ' || *v == '\t') v++;
		*value = v;
		return p;
	}
	return NULL;
}

bool iniGet(const char *ini, const char *key, char *out, size_t cap)
{
	const char *v;
	if (!lineOf(ini, key, &v)) return false;
	snprintf(out, cap, "%.*s", (int)strcspn(v, " \t\r\n;"), v);
	return out[0];
}

bool iniSet(char *ini, size_t cap, const char *key, const char *value)
{
	const char *v;
	if (!lineOf(ini, key, &v)) return false;
	char *at = ini + (v - ini);
	const size_t old = strcspn(at, "\r\n"), new = strlen(value);
	if (strlen(ini) - old + new >= cap) return false;
	memmove(at + new, at + old, strlen(at + old) + 1);
	memcpy(at, value, new);
	return true;
}

#ifdef __3DS__
#include <3ds.h>
#include "net.h"

#define ROOT "sdmc:/3ds/Mivuu"
#define APP ROOT "/Mivuu.3dsx"
#define BOOT "sdmc:/boot.3dsx"
#define KEPT ROOT "/boot-original.3dsx"
#define TRIES ROOT "/start-versuche.txt"
#define STATE ROOT "/autostart.txt"
#define CONFIG "sdmc:/luma/config.ini"
#define CONFIG_MAX (32 * 1024)

static bool exists(const char *path) { struct stat s; return !stat(path, &s) && s.st_size > 0; }

// Kopiert ueber eine Zwischendatei, damit bei Stromausfall nie eine halbe boot.3dsx uebrig bleibt.
static bool copy(const char *from, const char *to)
{
	char tmp[80];
	snprintf(tmp, sizeof tmp, "%s.neu", to);
	FILE *in = fopen(from, "rb"), *out = in ? fopen(tmp, "wb") : NULL;
	char *buf = malloc(64 * 1024);
	size_t n = 0, total = 0;
	bool ok = in && out && buf;
	while (ok && (n = fread(buf, 1, 64 * 1024, in)) > 0) { ok = fwrite(buf, 1, n, out) == n; total += n; }
	if (in) { ok = ok && !ferror(in); fclose(in); }
	if (out && fclose(out)) ok = false;
	free(buf);
	struct stat s;
	ok = ok && total && !stat(tmp, &s) && (size_t)s.st_size == total;
	if (ok) { remove(to); ok = !rename(tmp, to); } else remove(tmp);
	return ok;
}

static char *readConfig(void)
{
	FILE *f = fopen(CONFIG, "rb");
	char *b = f ? calloc(1, CONFIG_MAX) : NULL;
	if (b && !fread(b, 1, CONFIG_MAX - 1, f)) { free(b); b = NULL; }
	if (f) fclose(f);
	return b;
}

static bool writeConfig(const char *text)
{
	FILE *f = fopen(CONFIG ".neu", "wb");
	bool ok = f && fwrite(text, 1, strlen(text), f) == strlen(text);
	if (f && fclose(f)) ok = false;
	if (!ok) { remove(CONFIG ".neu"); return false; }
	remove(CONFIG);
	return !rename(CONFIG ".neu", CONFIG);
}

typedef struct { int version, plugins; char mode[8]; } State;
static bool readState(State *s)
{
	FILE *f = fopen(STATE, "r");
	bool ok = f && fscanf(f, "version=%d plugins=%d mode=%7s", &s->version, &s->plugins, s->mode) == 3;
	if (f) fclose(f);
	return ok;
}
static int homeKnown = -1;           // gemerkt, die Einstellungsseite fragt staendig danach
static bool writeState(const State *s)
{
	homeKnown = -1;
	FILE *f = fopen(STATE, "w");
	if (!f) return false;
	fprintf(f, "version=%d\nplugins=%d\nmode=%s\n", s->version, s->plugins, s->mode);
	return !fclose(f);
}

// An ist es nur, wenn auch Luma so eingestellt ist: nach einem Luma-Update sind dessen Einstellungen zurueckgesetzt.
bool homeOn(void)
{
	if (homeKnown >= 0) return homeKnown;
	char mode[8] = "", plugins[4] = "";
	char *ini = exists(STATE) ? readConfig() : NULL;
	const bool on = ini && iniGet(ini, "autoboot_mode", mode, sizeof mode) && !strcmp(mode, "3ds") && iniGet(ini, "plugin_loader_enabled", plugins, sizeof plugins) && plugins[0] == '1';
	free(ini);
	return homeKnown = on;
}

static bool isOurs(const char *path) // steht unser Name als Titel in der .3dsx?
{
	static const char now[] = "M\0i\0v\0u\0u\0\0";
	char name[16] = "";
	u32 smdh = 0;
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	const bool ok = !fseek(f, 0x20, SEEK_SET) && fread(&smdh, 4, 1, f) == 1 && !fseek(f, smdh + 8, SEEK_SET) && fread(name, 1, 16, f) == 16 && !memcmp(name, now, 12);
	fclose(f);
	return ok;
}

// boot.3dsx durch Mivuu ersetzen. Was dort vorher lag (Homebrew Launcher, auch ein neuerer aus einem Luma-Paket), wird gesichert.
static bool takeBoot(void) { return (!exists(BOOT) || isOurs(BOOT) || copy(BOOT, KEPT)) && copy(APP, BOOT); }

#define CODE ROOT "/home-code.bin"
static void setCode(u32 step, Result r) { u32 d[2] = { step, r }; FILE *f = fopen(CODE, "wb"); if (f) { fwrite(d, 4, 2, f); fclose(f); } }

// Wie weit der letzte Start kam. 9: bis zum ersten Bild, oder beim letzten Mal lief Mivuu gar nicht erst an.
static int before = -1;
static bool stepsOn;               // nur beim Autostart: jedes Schreiben kostet auf langsamen Karten Zeit
void homeStep(int step)
{
	FILE *f;
	if (!stepsOn) return;
	if (before < 0) {
		before = 9;
		if ((f = fopen(ROOT "/start-schritt.txt", "r"))) { if (fscanf(f, "%d", &before) != 1) before = 0; fclose(f); }
	}
	if ((f = fopen(ROOT "/start-schritt.txt", "w"))) { fprintf(f, "%d", step); fclose(f); }
}

const char *homeCode(void)
{
	static char code[32];
	u32 d[2];
	FILE *f = fopen(CODE, "rb");
	const bool ok = f && fread(d, 4, 2, f) == 2;
	if (f) fclose(f);
	if (!ok) return NULL;
	snprintf(code, sizeof code, "%lu-%08lX-%d", d[0], d[1], before);
	return code;
}

bool homeMenuUp(void)
{
	bool up = false;
	return R_FAILED(APT_IsRegistered(aptGetMenuAppID(), &up)) || up;
}

// Lumas Plugin-Lader, Kommandos wie in plgldr.c
static Result loader(u32 *in, int n, u32 *out)
{
	Handle h;
	Result r = -1;
	// Luma laesst nur eine Verbindung zu und braucht nach dem Schliessen einen Moment (sonst 0xD0401834).
	for (int i = 0; i < 200 && R_FAILED(r = svcConnectToPort(&h, "plg:ldr")); i++) svcSleepThread(10000000LL);
	if (R_FAILED(r)) return r;
	u32 *c = getThreadCommandBuffer();
	memcpy(c, in, n * 4);
	if (R_SUCCEEDED(r = svcSendSyncRequest(h))) { r = c[1]; if (out) *out = c[2]; }
	svcCloseHandle(h);
	return r;
}

static bool isBoot(const char *self) { return self && !strcmp(self, BOOT); }

const char *homeEnable(const char *self)
{
	State s = { .version = VERSION }, old;
	u32 plugins = 0;
	if (homeOn()) return NULL;
	s64 luma = 0; // aeltere Versionen starten ohne HOME-Menue im Hintergrund, dann laesst sich kein Spiel oeffnen
	svcGetSystemInfo(&luma, 0x10000, 0);
	if ((u32)luma < SYSTEM_VERSION(13, 5, 0)) return T("Braucht Luma3DS 13.5 oder neuer");
	if (!exists(APP)) return T("Mivuu.3dsx fehlt in 3ds/Mivuu");
	if (R_FAILED(loader((u32[]){ IPC_MakeHeader(2, 0, 0) }, 1, &plugins))) return T("Dein Luma3DS ist zu alt");
	s.plugins = plugins != 0;
	if (!plugins) { // speichert Lumas Einstellungen, deshalb vor unserer Aenderung und mit etwas Zeit
		loader((u32[]){ IPC_MakeHeader(3, 1, 0), 1 }, 2, NULL);
		svcSleepThread(1500000000LL);
	}
	const char *why = NULL;
	char *ini = readConfig();
	if (!ini || !iniGet(ini, "autoboot_mode", s.mode, sizeof s.mode)) why = T("Luma-Einstellungen nicht gefunden");
	else if (!readState(&old) && !writeState(&s)) why = T("SD-Karte voll?"); // beim erneuten Einschalten bleibt der urspruengliche Zustand gemerkt
	else if (!(isBoot(self) && isOurs(BOOT)) && !takeBoot()) why = T("Kopieren klappt nicht, SD-Karte voll?");
	else if (!iniSet(ini, CONFIG_MAX, "autoboot_mode", "3ds") || !iniSet(ini, CONFIG_MAX, "plugin_loader_enabled", "1") || !writeConfig(ini)) why = T("Luma-Einstellungen nicht änderbar");
	free(ini);
	remove(ROOT "/home.3gx");
	netNote("Autostart: %s, Luma %08lX", why ? why : "an", (u32)luma);
	if (why) homeDisable();
	return why;
}

const char *homeDisable(void)
{
	State s;
	const char *why = NULL;
	if (readState(&s)) {
		if (!s.plugins) { loader((u32[]){ IPC_MakeHeader(3, 1, 0), 0 }, 2, NULL); svcSleepThread(1500000000LL); }
		char *ini = readConfig();
		if (!ini || !iniSet(ini, CONFIG_MAX, "autoboot_mode", s.mode) || !iniSet(ini, CONFIG_MAX, "plugin_loader_enabled", s.plugins ? "1" : "0") || !writeConfig(ini)) why = T("Luma-Einstellungen nicht änderbar");
		free(ini);
	}
	if (exists(KEPT)) {
		if (!copy(KEPT, BOOT)) why = T("boot.3dsx nicht wiederhergestellt"); // die Sicherung bleibt dann liegen
		else remove(KEPT);
	}
	if (!why) remove(STATE);
	homeKnown = -1;
	netNote("Autostart: %s", why ? why : "aus");
	return why;
}

// Laeuft als boot.3dsx, und im Ordner liegt schon eine andere Version. Die Nummer steht in stand.txt; version.txt
// bleibt auf 0, denn Kopien bis Version 12 starten sich sonst beim Einschalten selbst neu und bleiben dabei schwarz.
bool homeOutdated(const char *self)
{
	int v = 0;
	FILE *f = isBoot(self) ? fopen(ROOT "/stand.txt", "r") : NULL;
	if (f) { if (fscanf(f, "%d", &v) != 1) v = 0; fclose(f); }
	return v > VERSION && isOurs(APP);
}

// Ganz zuletzt beim Beenden: vorher ist boot.3dsx als romfs offen und laesst sich nicht ersetzen.
void homeLeave(const char *self)
{
	if (homeOutdated(self) && copy(APP, BOOT)) netNote("boot.3dsx erneuert");
}

void homeNew(void) { if (homeOn() && isOurs(BOOT) && copy(APP, BOOT)) netNote("boot.3dsx erneuert"); }

// Beim Autostart mitzaehlen: Kam Mivuu zweimal nicht bis zum ersten Bild, Autostart abschalten.
bool homeStuck(const char *self)
{
	int n = 0;
	if (!isBoot(self) || !homeOn()) return false;
	stepsOn = true;
	FILE *f = fopen(TRIES, "r");
	if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); }
	if (n >= 2) { homeDisable(); remove(TRIES); return true; }
	if ((f = fopen(TRIES, "w"))) { fprintf(f, "%d", n + 1); fclose(f); }
	return false;
}

void homeStarted(void) { if (stepsOn) { remove(TRIES); homeStep(9); } }

void homeRefresh(const char *self)
{
	State s;
	if (!readState(&s) || (s.version == VERSION && (isBoot(self) || isOurs(BOOT)))) return;
	s.version = VERSION;
	remove(ROOT "/home.3gx"); // wird beim naechsten Spielstart neu ausgepackt
	if (isBoot(self) || takeBoot()) writeState(&s);
}

static bool ownPlugin(u64 title) // Spiele mit eigenem Plugin (Cheats) nicht anfassen
{
	char dir[60];
	snprintf(dir, sizeof dir, "/luma/plugins/%016llX", title);
	FS_Archive sd;
	Handle h;
	u32 n = 0;
	bool found = false;
	FS_DirectoryEntry e;
	if (R_FAILED(FSUSER_OpenArchive(&sd, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")))) return false;
	if (R_SUCCEEDED(FSUSER_OpenDirectory(&h, sd, fsMakePath(PATH_ASCII, dir)))) {
		while (!found && R_SUCCEEDED(FSDIR_Read(h, &n, 1, &e)) && n) {
			size_t len = 0;
			while (len < 0x106 && e.name[len]) len++;
			found = len > 4 && e.name[len - 4] == '.' && e.name[len - 3] == '3' && (e.name[len - 2] | 32) == 'g' && (e.name[len - 1] | 32) == 'x';
		}
		FSDIR_Close(h);
	}
	FSUSER_CloseArchive(sd);
	return found;
}

void homeWatch(u64 title)
{
	static char path[256] = "/3ds/Mivuu/home.3gx";
	static u32 config[32];
	if (!homeOn()) { setCode(90, 0); return; }
	if (ownPlugin(title)) { setCode(91, 0); return; }
	if (!exists(ROOT "/home.3gx") && !copy("romfs:/home.3gx", ROOT "/home.3gx")) { setCode(92, 0); return; }
	mkdir("sdmc:/luma/plugins", 0777); // dorthin lagert Luma das Plugin aus, bevor das HOME-Menue aufwacht
	s64 luma = 0; // im Emulator 0
	svcGetSystemInfo(&luma, 0x10000, 0);
	config[0] = luma;
	u32 on = 0;
	loader((u32[]){ IPC_MakeHeader(2, 0, 0) }, 1, &on);
	Result r = loader((u32[]){ IPC_MakeHeader(4, 2, 4), 1, title, IPC_Desc_Buffer(256, IPC_BUFFER_R), (u32)path, IPC_Desc_Buffer(sizeof config, IPC_BUFFER_R), (u32)config }, 7, NULL);
	setCode(on ? 0 : 93, r); // 0 bleibt stehen, wenn das Plugin im Spiel nie anlief
	netNote("HOME-Taste: 0x%08lX", r);
}

void hbStart(const char *path)
{
	static u32 argv[0x400 / 4];
	Handle h;
	if (R_FAILED(srvGetServiceHandle(&h, "hb:ldr"))) return;
	const char *plain = !strncmp(path, "sdmc:", 5) ? path + 5 : path;
	u32 *c = getThreadCommandBuffer();
	c[0] = IPC_MakeHeader(2, 0, 2);
	c[1] = IPC_Desc_StaticBuffer(strlen(plain) + 1, 0);
	c[2] = (u32)plain;
	Result r = svcSendSyncRequest(h);
	if (R_SUCCEEDED(r)) r = c[1];
	if (R_SUCCEEDED(r)) {
		argv[0] = 1;
		snprintf((char *)&argv[1], sizeof argv - 4, "sdmc:%s", plain);
		c[0] = IPC_MakeHeader(3, 0, 2);
		c[1] = IPC_Desc_StaticBuffer(sizeof argv, 1);
		c[2] = (u32)argv;
		svcSendSyncRequest(h);
		aptSetChainloaderToSelf();
	}
	svcCloseHandle(h);
}

// ---------- Erfolge in Spielen: das Hintergrundmodul von "3DS Achievements". Es laeuft nur bis zum Ausschalten, und die
// HOME-Taste startet neu. Darum startet Mivuu es jedes Mal selbst.
#define TRACK_ID 0x0004013000AC4102ULL
#define TRACK_FILE "0004013000AC4102.cxi"
#define TRACK_OFF_FILE "sdmc:/achievements/tracker_off"
#define TRACK_TRY ROOT "/modul-start.txt"
#define MODULES "enable_external_firm_and_modules"

static bool trackRuns(void)
{
	u32 pids[64];
	s32 n = 0;
	bool found = false;
	if (R_FAILED(svcGetProcessList(&n, pids, 64))) return false;
	for (int i = 0; i < n && !found; i++) {
		Handle p;
		s64 id = 0;
		if (R_FAILED(svcOpenProcess(&p, pids[i]))) continue;
		found = R_SUCCEEDED(svcGetProcessInfo(&id, p, 0x10001)) && (u64)id == TRACK_ID; // 0x10001: Title-ID, nur mit Luma
		svcCloseHandle(p);
	}
	return found;
}

static bool there(const char *path) { struct stat s; return !stat(path, &s); } // auch leere Dateien

static volatile int trackKnown = -1; // gemerkt, die Einstellungsseite fragt staendig danach
TrackState trackState(void)
{
	char on[4] = "";
	if (trackKnown >= 0) return trackKnown;
	if (!exists("sdmc:/luma/sysmodules/" TRACK_FILE)) return trackKnown = TRACK_MISSING;
	char *ini = readConfig();
	const bool allowed = ini && iniGet(ini, MODULES, on, sizeof on) && on[0] == '1';
	free(ini);
	return trackKnown = !allowed ? TRACK_LUMA : there(TRACK_OFF_FILE) ? TRACK_OFF : trackRuns() ? TRACK_ON : TRACK_FAILED;
}

void trackStart(void)
{
	static bool asked;
	s64 luma = 0;
	if (asked) return;
	asked = true;
	svcGetSystemInfo(&luma, 0x10000, 0); // im Emulator 0
	if (!luma || trackState() != TRACK_FAILED) return;
	if (there(TRACK_TRY)) { netNote("Erfolge: Modul blieb beim letzten Start haengen, aus"); return; }
	FILE *f = fopen(TRACK_TRY, "w");
	if (f) fclose(f);
	FS_ProgramInfo program = { TRACK_ID, MEDIATYPE_NAND };
	Result r = pmAppInit();
	if (R_SUCCEEDED(r)) { r = PMAPP_LaunchTitle(&program, 0); pmAppExit(); }
	remove(TRACK_TRY);
	trackKnown = -1;
	netNote("Erfolge: Modul gestartet 0x%08lX", r);
}

const char *trackAllow(void)
{
	static const char *firms[] = { "native", "twl", "agb", "safe", "sysupdater" };
	char path[48];
	remove(TRACK_TRY);
	remove(TRACK_OFF_FILE);
	trackKnown = -1;
	if (trackState() != TRACK_LUMA) return NULL;
	// Der Schalter gilt fuer alles, was dort liegt. Fremde Dateien schaltet Mivuu nicht ungefragt mit ein.
	for (int i = 0; i < 5; i++) { snprintf(path, sizeof path, "sdmc:/luma/%s.firm", firms[i]); if (there(path)) return T("Eigene Firmware in /luma: siehe README"); }
	DIR *d = opendir("sdmc:/luma/sysmodules");
	bool other = false;
	for (struct dirent *e; d && (e = readdir(d)); ) other |= e->d_name[0] != '.' && strcasecmp(e->d_name, TRACK_FILE);
	if (d) closedir(d);
	if (other) return T("Andere Module in /luma: siehe README");
	char *ini = readConfig();
	const bool ok = ini && iniSet(ini, CONFIG_MAX, MODULES, "1") && writeConfig(ini);
	free(ini);
	trackKnown = -1;
	return ok ? NULL : T("Luma-Einstellungen nicht änderbar");
}

const char *hbMenuPath(void) { return exists(KEPT) ? KEPT : BOOT; }
#endif
