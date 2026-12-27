#include "disk.h"
#include <3ds.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct Job { struct Job *next; char path[96]; char *data; size_t size; } Job;
static Job *first;                 // Reihenfolge bleibt, dieselbe Datei nur einmal
static LightLock lock = 1;         // entspricht LightLock_Init
static LightEvent wake, idle;
static bool running, busy;
static volatile bool quit;
static Thread thread;
static void (*pollFn)(unsigned);
static char log1[3000];
static size_t logLen;
static bool logAppend;
static char logPath[96];

static void put(const char *path, const char *data, size_t size)
{
	char tmp[104];
	snprintf(tmp, sizeof tmp, "%s.neu", path);
	FILE *f = fopen(tmp, "wb");
	if (!f) { // der Ordner fehlt noch
		char *slash = strrchr(tmp, '/');
		if (slash) { *slash = 0; mkdir(tmp, 0777); *slash = '/'; }
		if (!(f = fopen(tmp, "wb"))) return;
	}
	setvbuf(f, NULL, _IONBF, 0);
	const bool ok = !size || fwrite(data, 1, size, f) == size;
	if (fclose(f) || !ok) { remove(tmp); return; } // SD-Karte voll: lieber das Alte behalten
	remove(path);
	rename(tmp, path);
}

void diskRescue(const char *path)
{
	char tmp[104];
	struct stat s;
	snprintf(tmp, sizeof tmp, "%s.neu", path);
	if (stat(path, &s) && !stat(tmp, &s)) rename(tmp, path);
}

static void writeLog(void)
{
	static char copy[sizeof log1];
	LightLock_Lock(&lock);
	const size_t n = logLen;
	memcpy(copy, log1, n);
	logLen = 0;
	LightLock_Unlock(&lock);
	if (!n) return;
	FILE *f = fopen(logPath, logAppend ? "a" : "w");
	if (!f) return;
	logAppend = true;
	fwrite(copy, 1, n, f);
	fclose(f);
}

static bool writeNext(void)
{
	LightLock_Lock(&lock);
	Job *j = first;
	if (j) first = j->next;
	busy = j != NULL;
	LightLock_Unlock(&lock);
	if (!j) { LightEvent_Signal(&idle); return false; }
	put(j->path, j->data, j->size);
	free(j->data);
	free(j);
	return true;
}

void diskIdle(void) { while (writeNext()); }

static void run(void *arg)
{
	for (unsigned tick = 0; !quit; tick++) {
		while (writeNext());
		writeLog();
		if (pollFn && !quit) pollFn(tick);
		LightEvent_WaitTimeout(&wake, 300000000LL);
	}
}

static void add(const char *path, char *data, size_t size)
{
	Job *j = calloc(1, sizeof *j);
	if (!j || !running) { put(path, data, size); free(data); free(j); return; } // vor dem Start und nach dem Ende direkt
	snprintf(j->path, sizeof j->path, "%s", path);
	j->data = data;
	j->size = size;
	LightLock_Lock(&lock);
	Job **at = &first;
	while (*at && strcmp((*at)->path, path)) at = &(*at)->next;
	Job *old = *at;
	if (old) { j->next = old->next; free(old->data); free(old); }
	*at = j;
	busy = true;
	LightEvent_Clear(&idle);
	LightLock_Unlock(&lock);
	LightEvent_Signal(&wake);
}

FILE *diskBegin(DiskFile *d) { *d = (DiskFile){ 0 }; return d->f = open_memstream(&d->data, &d->size); }

void diskEnd(DiskFile *d, const char *path)
{
	const bool ok = !ferror(d->f);
	if (fclose(d->f) || !ok || !d->data) { free(d->data); return; }
	add(path, d->data, d->size);
}

void diskText(const char *path, const char *text)
{
	char *copy = strdup(text);
	if (copy) add(path, copy, strlen(copy));
}

void diskFlush(void)
{
	while (running) {
		LightLock_Lock(&lock);
		const bool wait = busy || first;
		LightLock_Unlock(&lock);
		if (!wait) return;
		LightEvent_Signal(&wake);
		LightEvent_WaitTimeout(&idle, 50000000LL);
	}
}

void diskLog(const char *path, const char *line)
{
	const size_t n = strlen(line);
	LightLock_Lock(&lock);
	if (logLen + n <= sizeof log1) { memcpy(log1 + logLen, line, n); logLen += n; }
	strncpy(logPath, path, sizeof logPath - 1);
	LightLock_Unlock(&lock);
	if (!running) writeLog();
}

void diskStart(void (*poll)(unsigned))
{
	s32 prio = 0x30;
	pollFn = poll;
	LightEvent_Init(&wake, RESET_ONESHOT);
	LightEvent_Init(&idle, RESET_STICKY);
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	thread = threadCreate(run, NULL, 32 * 1024, prio + 1, -2, false);
	running = thread != NULL;
}

void diskExit(void)
{
	if (!running) return;
	quit = true;
	LightEvent_Signal(&wake);
	threadJoin(thread, U64_MAX);
	threadFree(thread);
	while (writeNext());
	writeLog();
	running = false;
}
