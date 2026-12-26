#include "play.h"
#include <stdlib.h>

// Eintragsarten wie PtmPlayEventType in libctru
enum { LAUNCH, EXIT, APPLET_LAUNCH, APPLET_EXIT, RESUME, LEAVE, APPLET_RESUME, APPLET_LEAVE, SLEEP, WAKE, SHUTDOWN, CLOCK_OLD, CLOCK_NEW };
#define NO_TITLE UINT64_MAX

typedef struct { uint32_t sum, year, last, starts; } Entry;
static const uint64_t *ids;
static Entry *entry;
static int n;
static uint64_t running, last, own; // last: zuletzt gestartet, ein DS-Spiel laeuft erst nach SHUTDOWN los
static uint32_t since, session;
static bool paused;                // Klappe zu oder Uhr wird gestellt
static PlayYear review;
static int reviewYear;
static uint8_t played[366];

static void date(uint32_t minute, int *year, int *month, int *yday) // Minuten seit 1.1.2000
{
	static const uint8_t len[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	int d = minute / 1440, y = 2000;
	for (;; y++) {
		const int days = 365 + (y % 4 == 0 && (y % 100 || y % 400 == 0));
		if (d < days) break;
		d -= days;
	}
	*year = y;
	*yday = d;
	for (*month = 0; *month < 11; ++*month) {
		const int days = len[*month] + (*month == 1 && y % 4 == 0 && (y % 100 || y % 400 == 0));
		if (d < days) break;
		d -= days;
	}
}

static int indexOf(uint64_t title)
{
	for (int i = 0; i < n; i++) if (ids[i] == title) return i;
	return -1;
}

void playBegin(const uint64_t *titles, int count, uint64_t self, int year)
{
	free(entry);
	entry = calloc(count + 1, sizeof *entry);
	ids = titles;
	n = entry ? count : 0;
	own = self;
	running = last = NO_TITLE;
	paused = false;
	session = 0;
	review = (PlayYear){ .longestItem = -1, .mostItem = -1 };
	reviewYear = year;
	for (int i = 0; i < 366; i++) played[i] = 0;
}

static bool isGame(uint64_t t) // Spiele und Programme, auch DS; keine Systemprogramme und nicht Mivuu
{
	const uint32_t high = t >> 32;
	return t != own && (high == 0x00040000 || (high & 0xFFFFFF00) == 0x00048000);
}

static void bank(uint32_t minute) // Zeit seit dem letzten Start gutschreiben
{
	if (running == NO_TITLE || paused || minute < since || minute - since > 7 * 24 * 60) return;
	const uint32_t m = minute - since;
	const int i = indexOf(running);
	if (i >= 0) { entry[i].sum += m; entry[i].last = minute; }
	int y, mon, day;
	date(since, &y, &mon, &day);
	if (y != reviewYear || !isGame(running) || !m) return;
	if (i >= 0) entry[i].year += m;
	review.total += m;
	review.month[mon] += m;
	if (!played[day]) { played[day] = 1; review.days++; }
	session += m;
	if (session > review.longest) { review.longest = session; review.longestItem = i; }
}

static void start(uint64_t title, uint32_t minute)
{
	running = title;
	since = minute;
	paused = false;
}

void playEvent(uint64_t title, int type, uint32_t minute)
{
	switch (type) {
	case LAUNCH: case RESUME:
		bank(minute);
		if (title != NO_TITLE) last = title; // ohne Titel: der DS-Modus beginnt
		if (type == LAUNCH && title != NO_TITLE) {
			int y, mon, day;
			const int i = indexOf(title);
			session = 0;
			date(minute, &y, &mon, &day);
			if (i >= 0 && y == reviewYear && isGame(title)) entry[i].starts++;
		}
		start(title != NO_TITLE ? title : last, minute);
		break;
	case EXIT: case LEAVE:
		if (title != NO_TITLE && title != running) break;
		bank(minute);
		running = NO_TITLE;
		break;
	case SLEEP: case CLOCK_OLD: bank(minute); paused = true; break;
	case WAKE: case CLOCK_NEW: since = minute; paused = false; break;
	case SHUTDOWN: bank(minute); running = NO_TITLE; paused = false; break;
	case APPLET_LAUNCH: running = NO_TITLE; paused = false; break; // Neustart nach leerem Akku: Ende unbekannt, nichts gutschreiben
	}
}

uint32_t playMinutes(int index) { return index >= 0 && index < n ? entry[index].sum : 0; }
uint32_t playYearMinutes(int index) { return index >= 0 && index < n ? entry[index].year : 0; }
uint32_t playLast(int index) { return index >= 0 && index < n ? entry[index].last : 0; }

const PlayYear *playYear(void)
{
	for (int k = 0; k < PLAY_TOP; k++) {
		int best = -1;
		for (int i = 0; i < n; i++) {
			bool taken = !entry[i].year;
			for (int j = 0; j < k; j++) taken |= review.top[j] == i;
			if (!taken && (best < 0 || entry[i].year > entry[best].year)) best = i;
		}
		review.top[k] = best;
	}
	review.starts = 0;
	for (int i = 0; i < n; i++) if (entry[i].starts > review.starts) { review.starts = entry[i].starts; review.mostItem = i; }
	return &review;
}

#ifdef __3DS__
#include <3ds.h>
#include "net.h"
#define CHUNK 2048

bool playLoad(const uint64_t *titles, int count, uint64_t self, int year)
{
	playBegin(titles, count, self, year);
	srvSetBlockingPolicy(true); // lieber keine Spielzeit als beim Start haengen
	Result r = ptmPlaysInit();
	srvSetBlockingPolicy(false);
	PtmPlayEvent *e = malloc(CHUNK * sizeof *e);
	s32 at = 0, left = 0, total = 0;
	if (R_SUCCEEDED(r)) {
		if (R_SUCCEEDED(r = PTMPLAYS_GetPlayHistoryStart(&at))) r = PTMPLAYS_GetPlayHistorySize(&left);
		if (at < 0 || at >= PLAY_MAX || left < 0 || left > PLAY_MAX || !e) left = 0;
		total = left;
		while (left > 0 && R_SUCCEEDED(r)) {
			s32 want = left < CHUNK ? left : CHUNK, end;
			if (want > PLAY_MAX - at) want = PLAY_MAX - at; // Ringpuffer nie ueber das Ende hinaus lesen
			if (R_FAILED(r = PTMPLAYS_GetPlayHistory(&end, e, at, want))) break;
			for (int i = 0; i < want; i++) playEvent(ptmGetPlayEventTitleId(e[i]), e[i].type, e[i].minutesSince2000);
			at = (at + want) % PLAY_MAX;
			left -= want;
		}
		ptmPlaysExit();
	}
	free(e);
	netNote("Spielverlauf: 0x%08lX, %ld Eintraege, %ld offen", r, total, left);
	return R_SUCCEEDED(r) && total > 0;
}
#endif
