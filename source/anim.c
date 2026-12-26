// Animiertes WebP und APNG: Datei stueckweise lesen, Bilder zusammensetzen, als Texturen ablegen.
#include "media.h"
#include "stb_image.h"
#include "webp/src/webp/decode.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FRAMES 1200
#define OUT_FRAMES 96
#define OUT_MS 12000     // laengere Animationen werden hier abgeschnitten
#define STEP_MS 83       // 12 Bilder pro Sekunde
#define MAX_CHUNK (6 * 1024 * 1024)

typedef struct { uint32_t at, end; int x, y, w, h, ms; uint8_t dispose; bool blend, key; } Frame; // dispose: 0 stehen lassen, 1 leeren, 2 zurueck; key: braucht keine Vorgaenger
typedef struct { FILE *f; bool webp; int w, h, n; Frame *fr; uint8_t ihdr[13], pal[1200]; int palLen; } Anim;

static uint32_t le24(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16; }
static uint32_t le32(const uint8_t *p) { return le24(p) | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static bool readAt(FILE *f, uint32_t at, void *p, size_t n) { return !fseek(f, at, SEEK_SET) && fread(p, 1, n, f) == n; }

static bool addFrame(Anim *a, Frame f)
{
	if (a->n == MAX_FRAMES || f.w < 1 || f.h < 1 || f.x < 0 || f.y < 0 || f.w > a->w - f.x || f.h > a->h - f.y) return false;
	if (f.ms < 11) f.ms = 100; // so machen es auch die Browser
	f.key = (f.w == a->w && f.h == a->h && !f.blend) || !a->n;
	a->fr[a->n++] = f;
	return true;
}

static void indexWebp(Anim *a, uint32_t size)
{
	uint8_t h[24];
	for (uint32_t at = 12; at + 8 <= size && readAt(a->f, at, h, 8);) {
		const uint32_t len = le32(h + 4), data = at + 8;
		if (len > size - data) return; // abgeschnitten
		if (!memcmp(h, "VP8X", 4) && len >= 10 && readAt(a->f, data, h, 10)) { a->w = le24(h + 4) + 1; a->h = le24(h + 7) + 1; }
		else if (!memcmp(h, "ANMF", 4) && len > 24) {
			if (!readAt(a->f, data, h, 20)) return;
			const Frame f = { .at = data + 16, .end = data + len, .x = le24(h) * 2, .y = le24(h + 3) * 2, .w = le24(h + 6) + 1, .h = le24(h + 9) + 1,
				.ms = le24(h + 12), .dispose = h[15] & 1, .blend = !(h[15] & 2) && memcmp(h + 16, "VP8 ", 4) }; // ohne Alpha gibt es nichts zu mischen
			if (!addFrame(a, f)) return;
		}
		at = data + len + (len & 1);
	}
}

static void indexPng(Anim *a, uint32_t size)
{
	uint8_t h[26];
	Frame f = { 0 };
	bool open = false;
	for (uint32_t at = 8; at + 12 <= size && readAt(a->f, at, h, 8);) {
		const uint32_t len = be32(h), data = at + 8;
		const bool image = !memcmp(h + 4, "IDAT", 4) || !memcmp(h + 4, "fdAT", 4), control = !memcmp(h + 4, "fcTL", 4), end = !memcmp(h + 4, "IEND", 4);
		if (open && f.at && (control || end)) { f.end = at; if (!addFrame(a, f)) return; open = false; }
		if (end || len > size - data - 4) return;
		if (!memcmp(h + 4, "IHDR", 4)) {
			if (len != 13 || !readAt(a->f, data, a->ihdr, 13)) return;
			a->w = be32(a->ihdr); a->h = be32(a->ihdr + 4);
		} else if ((!memcmp(h + 4, "PLTE", 4) || !memcmp(h + 4, "tRNS", 4)) && len + 12 <= sizeof a->pal - a->palLen) {
			if (!readAt(a->f, at, a->pal + a->palLen, len + 12)) return;
			a->palLen += len + 12;
		} else if (control) {
			if (len != 26 || !readAt(a->f, data, h, 26)) return;
			const int den = (h[22] << 8 | h[23]) ? h[22] << 8 | h[23] : 100;
			f = (Frame){ .w = be32(h + 4), .h = be32(h + 8), .x = be32(h + 12), .y = be32(h + 16), .ms = (h[20] << 8 | h[21]) * 1000 / den, .dispose = h[24], .blend = h[25] };
			open = true;
		} else if (image && open && !f.at) f.at = at; // ein IDAT vor dem ersten fcTL ist nur das Standbild
		at = data + len + 4;
	}
}

static bool animOpen(Anim *a, FILE *f)
{
	uint8_t h[12];
	memset(a, 0, sizeof *a);
	a->f = f;
	if (fseek(f, 0, SEEK_END)) return false;
	const long size = ftell(f);
	if (size < 40 || !readAt(f, 0, h, 12)) return false;
	a->webp = !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WEBP", 4);
	if (!a->webp && memcmp(h, "\x89PNG\r\n\x1a\n", 8)) return false;
	if (!(a->fr = malloc(MAX_FRAMES * sizeof *a->fr))) return false;
	if (a->webp) indexWebp(a, size); else indexPng(a, size);
	return a->n > 0;
}

static uint8_t *decode(const Anim *a, const Frame *f)
{
	const uint32_t len = f->end - f->at;
	int w = 0, h = 0, n;
	uint8_t *px = NULL, *raw = len <= MAX_CHUNK ? malloc(len + a->palLen + 64) : NULL;
	if (!raw) return NULL;
	if (a->webp) {
		if (readAt(a->f, f->at, raw, len) && WebPGetInfo(raw, len, &w, &h) && w == f->w && h == f->h) px = WebPDecodeRGBA(raw, len, &w, &h);
	} else { // aus den Stuecken ein normales PNG bauen; die Pruefsummen liest stb_image nicht
		uint8_t *p = raw, c[8];
		memcpy(p, "\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
		memcpy(p + 16, a->ihdr, 13);
		put32(p + 16, f->w);
		put32(p + 20, f->h);
		memcpy(p + 33, a->pal, a->palLen);
		p += 33 + a->palLen;
		uint8_t *idat = p;
		p += 8;
		for (uint32_t at = f->at; at < f->end && readAt(a->f, at, c, 8); at += be32(c) + 12) {
			const bool fd = !memcmp(c + 4, "fdAT", 4);
			const uint32_t k = be32(c) - (fd ? 4 : 0);
			if ((!fd && memcmp(c + 4, "IDAT", 4)) || k > len) continue;
			if (!readAt(a->f, at + (fd ? 12 : 8), p, k)) break;
			p += k;
		}
		put32(idat, p - idat - 8);
		memcpy(idat + 4, "IDAT", 4);
		memcpy(p, "\0\0\0\0\0\0\0\0IEND\0\0\0\0", 16);
		px = stbi_load_from_memory(raw, p + 16 - raw, &w, &h, &n, 4);
		if (px && (w != f->w || h != f->h)) { free(px); px = NULL; }
	}
	free(raw);
	return px;
}

static void rectCopy(const Anim *a, const Frame *f, uint8_t *canvas, uint8_t *rect, bool back)
{
	for (int y = 0; y < f->h; y++) {
		uint8_t *c = canvas + ((f->y + y) * a->w + f->x) * 4, *r = rect + y * f->w * 4;
		memcpy(back ? c : r, back ? r : c, f->w * 4);
	}
}

static void paint(const Anim *a, const Frame *f, uint8_t *canvas, uint8_t *px)
{
	if (!f->blend) { rectCopy(a, f, canvas, px, true); return; }
	for (int y = 0; y < f->h; y++) {
		uint8_t *d = canvas + ((f->y + y) * a->w + f->x) * 4;
		const uint8_t *s = px + y * f->w * 4;
		for (int x = 0; x < f->w; x++, d += 4, s += 4) {
			if (!s[3]) continue;
			if (s[3] == 255 || !d[3]) { memcpy(d, s, 4); continue; }
			const int da = d[3] * (255 - s[3]) / 255, o = s[3] + da;
			for (int k = 0; k < 3; k++) d[k] = (s[k] * s[3] + d[k] * da) / o;
			d[3] = o;
		}
	}
}

uint8_t *animFirst(const uint8_t *data, size_t len, int *w, int *h)
{
	Anim a;
	if (len < 40 || (memcmp(data, "RIFF", 4) && memcmp(data + 37, "acTL", 4) && !memmem(data, len < 4096 ? len : 4096, "acTL", 4))) return NULL;
	FILE *f = fmemopen((void *)data, len, "rb");
	if (!f) return NULL;
	uint8_t *canvas = NULL, *px = animOpen(&a, f) && (long long)a.w * a.h <= MAX_PIXELS ? decode(&a, &a.fr[0]) : NULL;
	if (px && (canvas = calloc(a.w * a.h, 4))) paint(&a, &a.fr[0], canvas, px);
	*w = a.w;
	*h = a.h;
	free(px);
	free(a.fr);
	fclose(f);
	return canvas;
}

AnimError animConvert(const char *src, const char *base, int kind, bool wide, volatile int *percent, const volatile bool *stop)
{
	Anim a = { 0 };
	AnimError e = ANIM_NONE;
	char tmp[256], final[256];
	snprintf(tmp, sizeof tmp, "%s.anim.new", base);
	snprintf(final, sizeof final, "%s.anim", base);
	FILE *in = fopen(src, "rb"), *to = NULL;
	uint8_t *canvas = NULL, *saved = NULL, *png = NULL;
	uint16_t *tex = NULL;
	int pngLen = 0;
	if (!in || !animOpen(&a, in) || a.n < 2) goto done;
	e = ANIM_BIG;
	if ((long long)a.w * a.h > MAX_PIXELS || !(canvas = calloc(a.w * a.h, 4)) || !(tex = malloc(ANIM_BYTES))) goto done;
	e = ANIM_CARD;
	if (!(to = fopen(tmp, "wb"))) goto done;
	long total = 0;
	for (int i = 0; i < a.n; i++) total += a.fr[i].ms;
	if (total > OUT_MS) total = OUT_MS;
	int n = (total + STEP_MS - 1) / STEP_MS, dw, dh;
	n = n < 2 ? 2 : n > OUT_FRAMES ? OUT_FRAMES : n;
	mediaSize(kind, wide, a.w, a.h, &dw, &dh);
	const AnimHead head = { ANIM_MAGIC, n, total / n, dw, dh };
	if (fwrite(&head, sizeof head, 1, to) != 1) goto done;
	int at = -1, want = 0; // at: letztes gezeichnetes Quellbild
	long end = a.fr[0].ms;
	for (int k = 0; k < n; k++) {
		if (*stop) { e = ANIM_STOP; goto done; }
		while (want < a.n - 1 && end <= k * total / n) end += a.fr[++want].ms;
		bool drawn = at < want;
		for (int i = want; i > at + 1; i--) if (a.fr[i].key) { at = i - 1; free(saved); saved = NULL; break; } // alles davor wird ganz uebermalt
		for (; at < want; at++) {
			const Frame *f = &a.fr[at + 1], *old = at >= 0 ? &a.fr[at] : NULL;
			if (*stop) { e = ANIM_STOP; goto done; }
			if (f->key) memset(canvas, 0, a.w * a.h * 4);
			else if (old && old->dispose == 2 && saved) rectCopy(&a, old, canvas, saved, true);
			else if (old && old->dispose == 1) for (int y = 0; y < old->h; y++) memset(canvas + ((old->y + y) * a.w + old->x) * 4, 0, old->w * 4);
			free(saved);
			saved = f->dispose == 2 ? malloc(f->w * f->h * 4) : NULL;
			if (saved) rectCopy(&a, f, canvas, saved, false);
			uint8_t *px = decode(&a, f);
			if (!px) { e = ANIM_NONE; goto done; }
			paint(&a, f, canvas, px);
			free(px);
		}
		if (drawn) mediaFrame(canvas, a.w, a.h, kind, wide, tex);
		if (!k && !(png = mediaPng(canvas, a.w, a.h, kind, wide, &pngLen))) goto done;
		if (fwrite(tex, kind ? ANIM_BYTES : ANIM_BYTES / 2, 1, to) != 1) goto done;
		*percent = (k + 1) * 100 / n;
	}
	const bool closed = !fclose(to);
	to = NULL;
	if (artBusy) artBusy(true); // die alte Animation darf beim Ersetzen nicht offen sein
	if (closed && artSave(base, png, pngLen) && !rename(tmp, final)) e = ANIM_OK;
	if (artBusy) artBusy(false);
done:
	if (to) fclose(to);
	if (e) remove(tmp);
	if (in) fclose(in);
	free(a.fr); free(canvas); free(saved); free(tex); free(png);
	return e;
}
