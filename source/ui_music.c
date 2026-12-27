// Musik-Player. Teil von main.c (wird dort eingebunden), Dateien und Alben stehen in songs.c, der Ton in audio.c.
#define COVERS 7
#define BANDS 20
#define FFT_N 512
#define ROW_H 31
#define LIST_Y 37
#define LIST_ROWS 4
typedef struct { C3D_Tex big, small; int album; bool ok, tried; u32 used, born; u8 color[3][3]; } CoverTex;
typedef enum { SHELF, SONGS } MusicView;
static struct {
	Album *al;                     // 0: die eingebaute Musik
	int n;
	bool scanned, texReady;
	Track *tracks;                 // vom geoeffneten Album
	int trackN, open;              // open: Nummer des Albums in der Liste, -1: noch keins
	bool wantTracks;
	MusicView view;
	int sel, row;
	float flow, list, listTo;
	// was laeuft
	Track *queue;
	u16 *order;
	int queueN, at, album, fails;  // at: Stelle in order; album 0: eingebaut
	bool shuffle;
	int repeat;                    // 0 aus, 1 Album, 2 ein Song
	int shown, shownSong;          // was oben gerade zu sehen ist: wechselt erst, wenn die Platte in der Huelle steckt
	u32 opened, closing, viewAt, changed;
	float spin, turn, slide, flip, words, arm, beat, bass, level[BANDS], color[3][3], button[5], swell;
	int dir;
	u32 pulse[3];
	float scrub;                   // < 0: Finger ist nicht auf der Leiste
} mu = { .open = -1, .shownSong = -1, .scrub = -1, .dir = 1 };
static CoverTex covers[COVERS];
static C2D_SpriteSheet extra;

static const char *albumName(int i) { return !i ? "Mivuu" : mu.al[i].name[0] ? mu.al[i].name : T("Einzelne Songs"); }
static const char *albumArtist(int i) { return i ? mu.al[i].artist : "Mivuu"; }
static const char *songTitle(void) { return audioOwn() && mu.queue ? mu.queue[mu.order[mu.at]].title : audioTrackName(); }

static void tinted(int idx, float x, float y, float sx, float sy, float angle, u32 color) // weisse Symbole einfaerben, x und y sind die Mitte
{
	C2D_ImageTint t;
	C2D_PlainImageTint(&t, color, 1);
	C2D_DrawImageAtRotated(C2D_SpriteSheetGetImage(extra, idx), x, y, 0, angle, &t, sx, sy);
}

static void part(int idx, float x, float y, float s, float angle, float alpha) // Bild aus demselben Satz in eigenen Farben
{
	C2D_ImageTint t;
	C2D_AlphaImageTint(&t, alpha);
	C2D_DrawImageAtRotated(C2D_SpriteSheetGetImage(extra, idx), x, y, 0, angle, &t, s, s);
}

static u32 mixed(const float *c, float r, float g, float b, float k, float a) // Farbe c, zu k mit r g b gemischt
{
	return C2D_Color32(c[0] + (r - c[0]) * k, c[1] + (g - c[1]) * k, c[2] + (b - c[2]) * k, 255 * fmaxf(0, fminf(1, a)));
}
static u32 mood(int i, float k, float a) { return lookDark ? mixed(mu.color[i], 14, 12, 26, k, a) : mixed(mu.color[i], 255, 255, 255, k, a); }
static u32 accent(float a) // kraeftig genug fuer weisse Symbole darauf
{
	const float *c = mu.color[0], light = c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f, k = light > 150 ? (light - 150) / light : 0;
	return mixed(c, 0, 0, 0, k, a);
}

static void clip(float y0, float y1) // unterer Bildschirm: nur zwischen diesen Zeilen zeichnen
{
	C2D_Flush();
	C3D_SetScissor(GPU_SCISSOR_NORMAL, 240 - (int)y1, 0, 240 - (int)y0, 320);
}
static void clipOff(void) { C2D_Flush(); C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0); }

// ---------------------------------------------------------------- Cover
static CoverTex *coverOf(int album)
{
	for (int i = 0; i < COVERS; i++) if (covers[i].tried && covers[i].album == album) { covers[i].used = frame; return &covers[i]; }
	return NULL;
}

static void coverDraw(int album, float x, float y, float size, float squeeze, float alpha)
{
	const CoverTex *c = coverOf(album);
	const Tex3DS_SubTexture sub = { TILE, TILE, 0, 1, 1, 0 };
	C2D_ImageTint t;
	if (!c || !c->ok) { // kein Bild: farbige Karte mit Note
		tinted(extra_square_idx, x, y, size / 128 * squeeze, size / 128, 0, C2D_Color32(158, 148, 222, 255 * alpha));
		tinted(extra_i_note_idx, x, y, size / 34 * squeeze, size / 34, 0, C2D_Color32(255, 255, 255, 255 * alpha));
		return;
	}
	C2D_AlphaImageTint(&t, alpha * fminf(1, (frame - c->born + 1) / 14.0f));
	C2D_DrawImageAtRotated((C2D_Image){ (C3D_Tex *)&c->big, &sub }, x, y, 0, 0, &t, size / TILE * squeeze, size / TILE);
}

static void showRow(void);
// ---------------------------------------------------------------- Abspielen
static void playNow(int at, int dir)
{
	char path[300];
	const Album *a = &mu.al[mu.album];
	mu.at = at;
	mu.dir = dir;
	mu.changed = frame;
	if (mu.open == mu.album) { mu.row = mu.order[at]; showRow(); } // die Liste geht mit
	snprintf(path, sizeof path, "%s/%s", a->dir, mu.queue[mu.order[at]].file);
	audioPause(false);
	if (!audioPlay(path)) say(T("Die Musik lässt sich nicht abspielen"));
}

static void playHome(void) // zurueck zur eingebauten Musik
{
	audioPlay(NULL);
	mu.album = 0;
	mu.queueN = 0;
	mu.changed = frame;
	audioPause(cfg.quiet);
}

static void mixOrder(int first) // first: dieser Song kommt als erster dran, nur beim Mischen
{
	for (int i = 0; i < mu.queueN; i++) mu.order[i] = i;
	mu.at = first;
	if (!mu.shuffle) return;
	for (int i = mu.queueN - 1; i > 0; i--) {
		const int k = rand() % (i + 1);
		const u16 t = mu.order[i];
		mu.order[i] = mu.order[k];
		mu.order[k] = t;
	}
	for (int i = 0; i < mu.queueN; i++) if (mu.order[i] == first) { mu.order[i] = mu.order[0]; mu.order[0] = first; break; }
	mu.at = 0;
}

static void playAlbum(int album, int song)
{
	if (!album) { cfg.quiet = false; saveSettings(); playHome(); return; }
	if (album != mu.open || !mu.trackN) return;
	if (!mu.queue) mu.queue = malloc(ALBUM_TRACKS * sizeof *mu.queue);
	if (!mu.order) mu.order = malloc(ALBUM_TRACKS * sizeof *mu.order);
	if (!mu.queue || !mu.order) return;
	memcpy(mu.queue, mu.tracks, mu.trackN * sizeof *mu.queue);
	mu.queueN = mu.trackN;
	mu.album = album;
	mu.fails = 0;
	mixOrder(song);
	playNow(mu.at, 1);
}

static void playStep(int dir, bool asked) // asked: gedrueckt, nicht von selbst weitergelaufen
{
	if (!audioOwn()) return;
	float now, len;
	audioTime(&now, &len);
	if (asked && dir < 0 && now > 4) { audioSeek(0); return; } // wie ueberall: erst an den Anfang
	int to = mu.at + dir;
	if (to >= mu.queueN) {
		if (!asked && !mu.repeat) { playHome(); return; }
		to = 0;
	}
	if (to < 0) to = mu.queueN - 1;
	playNow(to, dir);
}

static void playPause(void)
{
	if (audioOwn()) audioPause(!audioPaused()); // das gilt nur fuer jetzt, die Einstellung fuer die eingebaute Musik bleibt
	else toggleMusic();
}

static volatile bool lidClosed, headphones; // im Hintergrund abgefragt
static bool playingOwn(void) { return audioOwn() && !audioPaused(); }

static void fft(float *re, float *im) // 512 Werte, an Ort und Stelle
{
	static float c[FFT_N / 2], s[FFT_N / 2];
	if (!c[0]) for (int i = 0; i < FFT_N / 2; i++) { c[i] = cosf(6.2831853f * i / FFT_N); s[i] = -sinf(6.2831853f * i / FFT_N); }
	for (int i = 1, j = 0; i < FFT_N; i++) {
		int bit = FFT_N >> 1;
		for (; j & bit; bit >>= 1) j ^= bit;
		j ^= bit;
		if (i < j) { const float a = re[i], b = im[i]; re[i] = re[j]; im[i] = im[j]; re[j] = a; im[j] = b; }
	}
	for (int len = 2; len <= FFT_N; len <<= 1)
		for (int i = 0; i < FFT_N; i += len)
			for (int k = 0, step = FFT_N / len; k < len / 2; k++) {
				const int a = i + k, b = a + len / 2;
				const float x = re[b] * c[k * step] - im[b] * s[k * step], y = re[b] * s[k * step] + im[b] * c[k * step];
				re[b] = re[a] - x; im[b] = im[a] - y;
				re[a] += x; im[a] += y;
			}
}

static void hear(void) // Pegel je Tonhoehe aus dem, was gerade klingt
{
	static float re[FFT_N], im[FFT_N], want[BANDS];
	if (frame % 2 == 0) {
		const int rate = audioWave(re, FFT_N);
		memset(im, 0, sizeof im);
		memset(want, 0, sizeof want);
		if (rate) {
			for (int i = 0; i < FFT_N; i++) re[i] *= 0.5f - 0.5f * cosf(6.2831853f * i / FFT_N);
			fft(re, im);
			float lo = 50;
			for (int b = 0; b < BANDS; b++) {
				const float hi = lo * 1.32f;
				int from = lo * FFT_N / rate, to = hi * FFT_N / rate;
				float sum = 0;
				from = from < 1 ? 1 : from;
				to = to <= from ? from + 1 : to;
				for (int k = from; k < to && k < FFT_N / 2; k++) { const float p = re[k] * re[k] + im[k] * im[k]; sum = p > sum ? p : sum; }
				want[b] = fmaxf(0, fminf(1, (log10f(sum + 1e-6f) * 10 + 8 + b * 0.9f) / 38)); // hohe Toene sind leiser und bekommen etwas dazu
				lo = hi;
			}
		}
		const float bass = (want[0] + want[1] + want[2] + want[3]) / 4;
		if (bass > mu.bass + 0.11f && mu.beat < 0.35f) { // Schlag
			mu.beat = 1;
			int old = 0;
			for (int i = 1; i < 3; i++) if (mu.pulse[i] < mu.pulse[old]) old = i;
			mu.pulse[old] = frame;
		}
		mu.bass += (bass - mu.bass) * 0.12f;
	}
	for (int b = 0; b < BANDS; b++) mu.level[b] += (want[b] - mu.level[b]) * (want[b] > mu.level[b] ? 0.45f : 0.13f);
	mu.beat *= 0.9f;
}

static void musicTick(void) // jedes Bild, egal welche Seite offen ist
{
	static bool awake;
	const bool stay = playingOwn() && headphones;
	if (stay != awake) { awake = stay; aptSetSleepAllowed(!stay); } // mit Kopfhoerern laeuft eigene Musik auch zugeklappt weiter, die Lautsprecher sind dann sowieso stumm
	const int end = audioOwn() ? audioOwnEnd() : 0;
	if (end < 0 && ++mu.fails >= mu.queueN) { say(T("Diese Dateien kann Mivuu nicht abspielen")); playHome(); }
	else if (end < 0) playStep(1, false);
	else if (end > 0) {
		mu.fails = 0;
		if (mu.repeat == 2) playNow(mu.at, 1); else playStep(1, false);
	}
}

// ---------------------------------------------------------------- Auftraege fuer den Hintergrund
static bool musicJob(void) // true: einer laeuft
{
	const bool here = mode == MODE_MUSIC;
	if (here && !mu.scanned && (coverOf(mu.album) || !mu.texReady || !mu.al)) { mu.scanned = true; prepJob(JOB_ALBUMS); fireJob(); return true; }
	if (here && mu.wantTracks && mu.open > 0) {
		mu.wantTracks = false;
		prepJob(JOB_TRACKS);
		job.item = mu.open;
		if (!(job.ptr = malloc(ALBUM_TRACKS * sizeof(Track)))) return false;
		job.album = mu.al[mu.open];
		fireJob();
		return true;
	}
	if (!mu.texReady || !mu.al || (!here && !audioOwn())) return false;
	int want[COVERS], n = 0;
	want[n++] = mu.album;
	if (here) {
		if (mu.open >= 0) want[n++] = mu.open;
		for (int d = 0; d < 3 && mu.view == SHELF; d++) for (int s = -1; s <= (d ? 1 : -1); s += 2) {
			const int i = mu.sel + d * s;
			if (i >= 0 && i < mu.n && n < COVERS) want[n++] = i;
		}
	}
	for (int k = 0; k < n; k++) {
		if (coverOf(want[k])) continue;
		prepJob(JOB_ACOVER);
		job.item = want[k];
		if (want[k]) job.album = mu.al[want[k]];
		fireJob();
		return true;
	}
	return false;
}

static void musicDone(void) // laeuft in finishJob
{
	if (job.type == JOB_ALBUMS) {
		Album *all = job.ptr ? realloc(mu.al, (job.count + 1) * sizeof *all) : NULL;
		if (!all) return;
		memcpy(all + 1, job.ptr, job.count * sizeof *all);
		mu.al = all;
		mu.n = job.count + 1;
		if (mu.n > 1 && mu.view == SHELF && !mu.sel) mu.sel = 1; // gleich das erste eigene Album zeigen
	} else if (job.type == JOB_TRACKS && job.item == mu.open) {
		free(mu.tracks);
		mu.tracks = job.ptr;
		job.ptr = NULL;
		mu.trackN = job.count;
		mu.viewAt = frame;
	} else if (job.type == JOB_ACOVER) {
		CoverTex *c = &covers[0];
		for (int i = 0; i < COVERS; i++) if (!covers[i].tried || (c->tried && covers[i].used < c->used)) c = &covers[i];
		c->album = job.item;
		c->tried = true;
		c->used = c->born = frame;
		memcpy(c->color, job.color, sizeof c->color);
		if ((c->ok = job.pixels != NULL)) {
			memcpy(c->big.data, job.pixels, TILE * TILE * 4);
			memcpy(c->small.data, (u32 *)job.pixels + TILE * TILE, TILE_SMALL * TILE_SMALL * 4);
			C3D_TexFlush(&c->big);
			C3D_TexFlush(&c->small);
		}
	}
}

// ---------------------------------------------------------------- Seite oeffnen und schliessen
static void openMusic(void)
{
	mode = MODE_MUSIC;
	mu.opened = mu.viewAt = frame;
	mu.closing = 0;
	mu.slide = mu.words = 0;
	mu.flip = 1;
	mu.shown = mu.album;
	mu.shownSong = -1;
	mu.scrub = -1;
	hoverTime = 0;
	audioStopHover();
	audioTick(true);
	if (audioOwn() && mu.open == mu.album && mu.trackN) { mu.view = SONGS; mu.row = mu.order[mu.at]; }
	else mu.view = SHELF;
	if (audioOwn()) mu.sel = mu.album;
	mu.flow = mu.sel;
}

static void openAlbum(int i)
{
	if (!i) { mu.open = 0; playAlbum(0, 0); return; }
	if (mu.open != i) { mu.trackN = 0; mu.open = i; mu.wantTracks = true; }
	mu.view = SONGS;
	mu.viewAt = frame;
	mu.row = audioOwn() && mu.album == i ? mu.order[mu.at] : 0;
	mu.list = mu.listTo = 0;
}

static float listMax(void) { return fmaxf(0, (mu.trackN - LIST_ROWS) * ROW_H); }
static void showRow(void)
{
	if (mu.row * ROW_H < mu.listTo) mu.listTo = mu.row * ROW_H;
	if ((mu.row + 1 - LIST_ROWS) * ROW_H > mu.listTo) mu.listTo = (mu.row + 1 - LIST_ROWS) * ROW_H;
	mu.listTo = fmaxf(0, fminf(listMax(), mu.listTo));
}

// ---------------------------------------------------------------- Oben: Platte, Huelle und Lichter
static void musicMove(void) // einmal pro Bild
{
	hear();
	const CoverTex *c = coverOf(mu.shown);
	for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) {
		static const u8 calm[3][3] = { { 128, 118, 214 }, { 96, 148, 226 }, { 206, 128, 206 } };
		const float to = c && c->ok ? c->color[i][k] : calm[i][k];
		mu.color[i][k] += (to - mu.color[i][k]) * (mu.color[i][k] ? 0.05f : 1);
	}
	const int song = audioOwn() ? mu.order[mu.at] : -2;
	const bool same = mu.shown == mu.album && mu.shownSong == song, in = frame - mu.opened > 16 && !mu.closing;
	mu.slide += ((same && in) - mu.slide) * (same ? 0.09f : 0.24f);
	mu.words += ((same && in) - mu.words) * (same ? 0.12f : 0.3f);
	if (!same && mu.slide < 0.06f) { // Platte steckt in der Huelle: jetzt unbemerkt tauschen
		if (mu.shown != mu.album) mu.flip = -1;
		mu.shown = mu.album;
		mu.shownSong = song;
	}
	mu.flip = fminf(1, mu.flip + 0.08f);
	const bool run = songTitle() && !audioPaused();
	mu.turn += ((run && same ? 0.058f : 0) - mu.turn) * 0.05f; // laeuft an und laeuft aus wie eine echte Platte
	mu.spin = fmodf(mu.spin + mu.turn, 6.2831853f);
	float now, len;
	audioTime(&now, &len);
	const float to = run && same && mu.slide > 0.8f ? 0.35f + 0.41f * (len > 0 ? now / len : 0) : 0.03f;
	mu.arm += (to - mu.arm) * 0.07f;
	if (mu.closing && frame - mu.closing > 11) { mode = MODE_GRID; mu.closing = 0; hoverTime = 0; sceneFade = 0; }
}

static void drawMusicTop(bool first)
{
	if (first) musicMove();
	const float open = easeBack((frame - mu.opened - 2) / 26.0f), gone = mu.closing ? ease((frame - mu.closing) / 11.0f) : 0;
	const float w = 400, cx = 152, vy = 96 + (1 - open) * 230 + gone * 260, kick = 1 + 0.03f * mu.beat;
	const float base = lookDark ? 0.66f : 0.52f;
	layer(0);
	C2D_DrawRectangle(0, 0, 0, w, 240, mood(0, base, 1), mood(1, base, 1), mood(2, base + 0.1f, 1), mood(0, base + 0.16f, 1));
	layer(-7);
	for (int i = 0; i < 2; i++) { // langsam ziehende Lichtflecken, der Bass laesst sie atmen
		const float t = frame * (0.006f + i * 0.0023f) + i * 2.4f, s = 2.9f + 0.5f * mu.bass + 0.25f * mu.beat;
		tinted(extra_glow_idx, 200 + 150 * cosf(t), 110 + 70 * sinf(t * 1.37f), s, s, 0, mood(1 + i, lookDark ? 0.1f : 0.25f, 0.42f));
	}
	const float out = ease(mu.slide), vx = cx + 76 * out, show = open * (1 - gone);

	layer(-3);
	for (int i = 0; i < 3; i++) { // Ringe laufen bei jedem Schlag nach aussen
		const float t = (frame - mu.pulse[i]) / 34.0f;
		if (!mu.pulse[i] || t >= 1) continue;
		const float s = 0.86f + 0.75f * ease(t);
		tinted(extra_pulse_idx, vx, vy, s, s, 0, mood(2, lookDark ? 0 : 0.1f, 0.5f * (1 - t) * (1 - t) * out));
	}
	if (out > 0.05f) for (int i = 0; i < BANDS * 2; i++) { // Pegel rund um die Platte, links und rechts gespiegelt
		const int b = i < BANDS ? i : BANDS * 2 - 1 - i;
		const float a = (i + 0.5f) * 6.2831853f / (BANDS * 2) + 3.1415927f, len = (3 + 25 * mu.level[b]) * out, r = 70 + len / 2;
		const float x = vx - sinf(a) * r, y = vy + cosf(a) * r;
		if (x < cx + 40) continue; // liegt hinter der Huelle
		tinted(extra_bar_idx, x, y, 0.62f, (len + 2) / 36, a, mixed(mu.color[b * 3 / BANDS], 255, 255, 255, lookDark ? 0.35f : 0.05f, out));
	}

	layer(1);
	part(extra_vinyl_idx, vx, vy, 0.86f, mu.spin, show);
	const CoverTex *c = coverOf(mu.shown);
	const Tex3DS_SubTexture sub = { TILE_SMALL, TILE_SMALL, 0, 1, 1, 0 };
	if (c && c->ok) C2D_DrawImageAtRotated((C2D_Image){ (C3D_Tex *)&c->small, &sub }, vx, vy, 0, mu.spin, NULL, 0.8f, 0.8f);
	else tinted(extra_big_idx, vx, vy, 1.08f, 1.08f, 0, accent(1));
	tinted(extra_dot_idx, vx, vy, 1.2f, 1.2f, 0, C2D_Color32(20, 18, 30, 255));
	part(extra_shine_idx, vx, vy, 0.86f, 0, show);

	layer(3);
	const float ak = 0.85f, at = mu.arm, ox = -2 * ak, oy = 46 * ak, ax = 318, ay = 40 - 90 * (1 - show);
	part(extra_arm_idx, ax + ox * cosf(at) - oy * sinf(at), ay + ox * sinf(at) + oy * cosf(at), ak, at, 1);

	layer(5);
	const float size = 114 * kick, squeeze = mu.flip >= 1 ? 1 : fmaxf(0.03f, fabsf(cosf((1 - mu.flip) * 1.5707963f))); // neues Album: Huelle dreht sich um
	part(extra_shadow_idx, cx, vy + 1, size / 128 * (0.4f + 0.6f * squeeze), 0, 1);
	coverDraw(mu.shown, cx, vy, size, squeeze, 1);

	layer(8);
	for (int i = 0; i < 12; i++) { // Funken steigen auf, bei lauter Musik mehr
		const float life = fmodf(frame * (0.0032f + i * 0.00037f) + i * 0.618f, 1), x = fmodf(i * 73.7f, 400) + 14 * sinf(frame * 0.013f + i * 2);
		tinted(extra_dot_idx, x, 246 - life * 256, 0.5f + 0.09f * (i % 5), 0.5f + 0.09f * (i % 5), 0, C2D_Color32(255, 255, 255, 255 * sinf(life * 3.14159f) * (0.16f + 0.7f * mu.bass) * show));
	}

	layer(4);
	const char *title = songTitle(), *artist = albumArtist(mu.shown);
	const float k = ease(mu.words), slip = (1 - k) * 70 * mu.dir * (mu.shown == mu.album && mu.shownSong >= -2 ? 1 : -1);
	const u32 ink = (INK & 0xFFFFFF) | (u32)(255 * k * (1 - gone)) << 24, soft = (INK & 0xFFFFFF) | (u32)(180 * k * (1 - gone)) << 24;
	char line[180];
	snprintf(line, sizeof line, "%s%s%s", artist, artist[0] ? "  ·  " : "", albumName(mu.shown));
	const bool big = title && textWidth(title, TITLE) < 372;
	zoom = big ? 1 : 1.35f;
	text(title ? title : T("Kein Ton"), 200 + slip, 196, big ? TITLE : NORMAL, 372, 1, ink);
	zoom = 1;
	text(line, 200 + slip * 1.7f, 222, SMALL, 372, 1, soft);

	layer(1);
	clockText(line, sizeof line, "%H:%M");
	text(line, 346, 18, NORMAL, 60, 2, INK);
	battery(373, 18);
	const float flash = 1 - ease((frame - mu.opened) / 14.0f);
	if (flash > 0.01f) C2D_DrawRectSolid(0, 0, 0, 400, 240, lookDark ? C2D_Color32(20, 20, 32, 255 * flash) : C2D_Color32(250, 249, 255, 255 * flash));
	if (gone > 0) C2D_DrawRectSolid(0, 0, 0, 400, 240, lookDark ? C2D_Color32(20, 20, 32, 255 * gone) : C2D_Color32(250, 249, 255, 255 * gone));
}

// ---------------------------------------------------------------- Unten: Regal, Songs, Knoepfe
static void clockTime(char *out, size_t cap, float s) { const int n = s > 0 ? s : 0; snprintf(out, cap, "%d:%02d", n / 60, n % 60); }

static void eqBars(float x, float y, float h, u32 color) // drei kleine Balken neben dem laufenden Song
{
	for (int i = 0; i < 3; i++) {
		const float v = audioPaused() ? 0.15f : 0.2f + 0.8f * mu.level[2 + i * 5];
		C2D_DrawRectSolid(x + i * 5, y + h / 2 - h * v, 0, 3.2f, h * v, color);
	}
}

static const float buttonX[5] = { 42, 96, 160, 224, 278 };
#define BUTTON_Y 212
#define BAR_X 48
#define BAR_W 224
#define BAR_Y 175

static void drawShelf(void)
{
	mu.flow += (mu.sel - mu.flow) * 0.17f;
	const float in = ease((frame - mu.viewAt) / 20.0f);
	clip(33, 163);
	for (int far = 3; far >= 0; far--) // von aussen nach innen, die Mitte liegt vorn
		for (int side = -1; side <= 1; side += 2) {
			const int i = (int)roundf(mu.flow) + far * side;
			if (i < 0 || i >= mu.n || (!far && side > 0)) continue;
			const float d = i - mu.flow, near = fmaxf(-1, fminf(1, d)), a = fabsf(near);
			const float size = (90 - 26 * a) * (1 + (i == mu.sel ? 0.02f * mu.beat : 0)), x = 160 + d * 46 + near * 40, y = 88 + (1 - in) * (60 + 40 * fabsf(d)) - 4 * (1 - a);
			part(extra_shadow_idx, x, y + 2, size / 128, 0, 0.55f * in);
			coverDraw(i, x, y, size, 1 - 0.2f * a, in * (1 - 0.18f * fabsf(d)));
			if (i == mu.album && audioOwn()) { C2D_DrawCircleSolid(x + size * 0.36f, y - size * 0.4f, 0, 11, accent(1)); eqBars(x + size * 0.36f - 6.5f, y - size * 0.4f, 11, WHITE); }
		}
	clipOff();
	char line[120];
	text(albumName(mu.sel), 160, 143, NORMAL, 290, 1, INK);
	if (!mu.scanned || (job.state == BUSY && job.type == JOB_ALBUMS)) snprintf(line, sizeof line, T("Alben werden gelesen ... %d"), albumsFound);
	else if (mu.n < 2) snprintf(line, sizeof line, "%s", T("Eigene Alben: Ordner nach 3ds/Mivuu/music"));
	else if (!mu.sel) snprintf(line, sizeof line, "%s", T("Eingebaute Musik"));
	else snprintf(line, sizeof line, mu.al[mu.sel].count == 1 ? T("%s%s1 Song") : T("%s%s%d Songs"), mu.al[mu.sel].artist, mu.al[mu.sel].artist[0] ? "  ·  " : "", mu.al[mu.sel].count);
	text(line, 160, 157, SMALL, 296, 1, SOFT);
}

static void drawSongs(void)
{
	mu.list += (mu.listTo - mu.list) * 0.24f;
	clip(LIST_Y - 3, LIST_Y + LIST_ROWS * ROW_H + 1);
	for (int i = 0; i < mu.trackN; i++) {
		const float y = LIST_Y + i * ROW_H - mu.list + ROW_H / 2.0f;
		if (y < LIST_Y - 20 || y > LIST_Y + LIST_ROWS * ROW_H + 20) continue;
		const float late = (y - LIST_Y) / ROW_H * 2.5f, x = (1 - ease((frame - mu.viewAt - late) / 18.0f)) * 330;
		const bool on = audioOwn() && mu.album == mu.open && mu.order[mu.at] == i;
		C2D_ImageTint t;
		C2D_AlphaImageTint(&t, 1);
		const C2D_Image im = C2D_SpriteSheetGetImage(sheet, i == mu.row ? sheet_rowsel_idx : sheet_row_idx);
		C2D_DrawImageAt(im, 160 - im.subtex->width / 2 + x, y - im.subtex->height * 0.43f, 0, &t, 1, 0.86f);
		char no[8];
		snprintf(no, sizeof no, "%d", i + 1);
		if (on) eqBars(28 + x, y - 1, 13, accent(1)); else text(no, 35 + x, y - 1, SMALL, 24, 1, SOFT);
		text(mu.tracks[i].title, 54 + x, y - 1, NORMAL, 236, 0, INK);
	}
	if (!mu.trackN) for (int d = 0; d < 3; d++) C2D_DrawCircleSolid(151 + d * 9, 98, 0, 2 + sinf(frame * 0.14f - d), C2D_Color32(170, 160, 225, 255));
	clipOff();
	if (mu.trackN > LIST_ROWS) {
		const float all = LIST_ROWS * ROW_H - 4, h = fmaxf(14, all * LIST_ROWS / mu.trackN);
		C2D_DrawRectSolid(311, LIST_Y + 2 + (all - h) * mu.list / listMax(), 0, 3, h, accent(0.7f));
	}
}

static void drawMusicBottom(void)
{
	const u32 a = mood(0, 0.2f, lookDark ? 0.26f : 0.2f), b = mood(1, 0.2f, lookDark ? 0.22f : 0.16f);
	C2D_DrawRectangle(0, 0, 0, 320, 240, a, b, b, a);
	sprite(sheet_keyB_idx, 16, 17, 1, 1);
	text(T("Zurück"), 28, 17, SMALL, 60, 0, INK);
	text(mu.view == SHELF ? T("Musik") : albumName(mu.open), 208, 17, NORMAL, 200, 1, INK);
	if (mu.view == SHELF) drawShelf(); else drawSongs();

	// Fortschritt: kleine Balken wie eine Tonspur, unter dem Finger schwellen sie an
	float now, len;
	char t[12];
	audioTime(&now, &len);
	const bool own = audioOwn();
	const float done = mu.scrub >= 0 ? mu.scrub : len > 0 ? now / len : 0;
	mu.swell += ((mu.scrub >= 0) - mu.swell) * 0.2f;
	const u32 seed = own ? mu.order[mu.at] * 2654435761u + mu.album * 97 : 12345;
	for (int i = 0; i < 56; i++) {
		const float at = (i + 0.5f) / 56, d = (at - done) * 14;
		float h = 3 + 9 * fabsf(sinf(i * 0.71f + seed % 97) * cosf(i * 0.23f + seed % 31)) + 5 * mu.level[i * BANDS / 56] * (at < done);
		h *= 1 + 0.9f * mu.swell / (1 + d * d);
		C2D_DrawRectSolid(BAR_X + i * 4, BAR_Y - h / 2, 0, 2.6f, h, at < done ? accent(1) : (INK & 0xFFFFFF) | 0x38000000);
	}
	C2D_DrawCircleSolid(BAR_X + done * BAR_W, BAR_Y, 0, 5 + 3 * mu.swell, WHITE);
	C2D_DrawCircleSolid(BAR_X + done * BAR_W, BAR_Y, 0, 3.4f + 2.4f * mu.swell, accent(1));
	clockTime(t, sizeof t, done * len);
	text(t, 25, BAR_Y, SMALL, 44, 1, SOFT);
	clockTime(t, sizeof t, len);
	text(t, 295, BAR_Y, SMALL, 44, 1, SOFT);

	for (int i = 0; i < 5; i++) {
		mu.button[i] *= 0.86f;
		const float s = 1 - 0.2f * sinf(mu.button[i] * 3.14159f), x = buttonX[i], y = BUTTON_Y + 60 * (1 - easeBack((frame - mu.opened - 6 - abs(i - 2) * 3) / 20.0f));
		if (i == 2) {
			const float big = s * (1 + 0.035f * mu.beat);
			part(extra_bigsh_idx, x, y + 1, big, 0, 1);
			tinted(extra_big_idx, x, y, big, big, 0, accent(1));
			tinted(songTitle() && !audioPaused() ? extra_i_pause_idx : extra_i_play_idx, x, y - 1, s, s, 0, WHITE);
			continue;
		}
		static const int icon[5] = { extra_i_shuffle_idx, extra_i_prev_idx, 0, extra_i_next_idx, extra_i_repeat_idx };
		const bool on = i == 0 ? mu.shuffle : i == 4 && mu.repeat, step = i == 1 || i == 3;
		const u32 c = on ? accent(1) : step && !own ? (INK & 0xFFFFFF) | 0x50000000 : step ? INK : SOFT;
		tinted(i == 4 && mu.repeat == 2 ? extra_i_one_idx : icon[i], x, y, s * (step ? 1.15f : 1), s * (step ? 1.15f : 1), 0, c);
		if (on) C2D_DrawCircleSolid(x, y + 15, 0, 2, c);
	}
	text("Y", buttonX[0] - 18, BUTTON_Y - 9, SMALL, 20, 1, SOFT);
	text("L", buttonX[1] - 18, BUTTON_Y - 9, SMALL, 20, 1, SOFT);
	text("R", buttonX[3] + 18, BUTTON_Y - 9, SMALL, 20, 1, SOFT);
	text("X", buttonX[4] + 18, BUTTON_Y - 9, SMALL, 20, 1, SOFT);
}

// ---------------------------------------------------------------- Eingabe
static void musicButton(int i)
{
	mu.button[i] = 1;
	audioTick(i == 2);
	if (i == 2) playPause();
	else if (i == 1 || i == 3) playStep(i - 2, true);
	else if (i == 4) mu.repeat = (mu.repeat + 1) % 3;
	else {
		mu.shuffle = !mu.shuffle;
		if (audioOwn()) mixOrder(mu.order[mu.at]); // der laufende Song bleibt
	}
}

static void musicBack(void)
{
	audioTick(false);
	if (mu.view == SONGS) { mu.view = SHELF; mu.viewAt = frame; mu.sel = mu.open > 0 ? mu.open : 0; mu.flow = mu.sel; }
	else mu.closing = frame;
}

static void musicInput(u32 rep, u32 down, u32 up)
{
	static float sx, sy, from, speed, last;
	static bool moved, began;
	static touchPosition t;
	const u32 held = hidKeysHeld();
	if (mu.closing) return;
	if (held & KEY_TOUCH) hidTouchRead(&t);
	const bool body = sy > 33 && sy < 163;
	if (down & KEY_TOUCH) { began = true; sx = last = t.px; sy = t.py; moved = false; speed = 0; from = mu.view == SHELF ? mu.flow : mu.listTo; if (mu.view == SONGS) last = t.py; }
	if (held & KEY_TOUCH && began) {
		if (fabsf(t.px - sx) > 6 || fabsf(t.py - sy) > 6) moved = true;
		if (sy > BAR_Y - 10 && sy < BAR_Y + 11) { if (audioOwn()) mu.scrub = fmaxf(0, fminf(1, (t.px - BAR_X) / (float)BAR_W)); }
		else if (body && moved && mu.view == SHELF) {
			mu.flow = fmaxf(-0.3f, fminf(mu.n - 0.7f, from - (t.px - sx) / 62));
			const int to = roundf(mu.flow);
			if (to != mu.sel && to >= 0 && to < mu.n) { mu.sel = to; audioTick(false); }
		} else if (body && moved) {
			mu.listTo = mu.list = fmaxf(0, fminf(listMax(), from - (t.py - sy)));
			speed = speed * 0.6f + (last - t.py) * 0.4f;
			last = t.py;
		}
	}
	if (up & KEY_TOUCH && began) {
		began = false;
		if (mu.scrub >= 0) {
			float now, len;
			audioTime(&now, &len);
			audioSeek(mu.scrub * len);
			mu.scrub = -1;
		} else if (moved) { if (body && mu.view == SONGS) mu.listTo = fmaxf(0, fminf(listMax(), mu.listTo + speed * 9)); }
		else if (sy < 33) { if (sx < 100) musicBack(); }
		else if (body && mu.view == SHELF) {
			const int to = mu.sel + (sx < 112 ? -1 : sx > 208 ? 1 : 0);
			if (to == mu.sel) { audioTick(true); openAlbum(to); }
			else if (to >= 0 && to < mu.n) { mu.sel = to; audioTick(false); }
		} else if (body) {
			const int i = (sy - LIST_Y + mu.list) / ROW_H;
			if (i >= 0 && i < mu.trackN) { mu.row = i; audioTick(true); playAlbum(mu.open, i); }
		} else for (int i = 0; i < 5; i++) if (fabsf(sx - buttonX[i]) < 27) musicButton(i);
		return;
	}
	if (mu.view == SHELF) {
		const int to = mu.sel + !!(rep & KEY_RIGHT) - !!(rep & KEY_LEFT);
		if (to != mu.sel && to >= 0 && to < mu.n) { mu.sel = to; audioTick(false); }
		if (down & KEY_A) { audioTick(true); openAlbum(mu.sel); return; }
	} else if (mu.trackN) {
		int to = mu.row + !!(rep & KEY_DOWN) - !!(rep & KEY_UP) + LIST_ROWS * (!!(rep & KEY_RIGHT) - !!(rep & KEY_LEFT));
		to = to < 0 ? 0 : to >= mu.trackN ? mu.trackN - 1 : to;
		if (to != mu.row) { mu.row = to; showRow(); audioTick(false); }
		if (down & KEY_A) {
			if (audioOwn() && mu.album == mu.open && mu.order[mu.at] == mu.row) musicButton(2);
			else { audioTick(true); playAlbum(mu.open, mu.row); }
		}
	}
	if (down & KEY_L) musicButton(1);
	if (down & KEY_R) musicButton(3);
	if (down & KEY_Y) musicButton(0);
	if (down & KEY_X) musicButton(4);
	if (down & KEY_START) musicButton(2);
	if (down & KEY_B) musicBack();
}
