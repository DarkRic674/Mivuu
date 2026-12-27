#include "songs.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "dr_mp3.h" // Umsetzung steht in media.c
#include "dr_wav.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#define DR_FLAC_BUFFER_SIZE 16384
#include "dr_flac.h"
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb_vorbis.h"
#undef L
#undef C
#undef R

#define MP3_BUF 16384
struct Song {
	enum { MP3, OGG, FLAC, WAV } kind;
	int rate, ch;
	uint64_t total;            // Werte je Kanal, 0: unbekannt
	drflac *flac;
	stb_vorbis *ogg;
	drwav wav;
	// MP3 lese ich selbst: dr_mp3 muesste fuer Laenge und Springen die ganze Datei dekodieren
	FILE *f;
	drmp3dec dec;
	uint8_t *buf;
	int have, at, left, leftAt;
	long start, size;
	bool toc;
	uint8_t seek[100];
	int16_t pcm[DRMP3_MAX_SAMPLES_PER_FRAME];
};

static const char *kinds[] = { ".mp3", ".ogg", ".flac", ".wav" };
static int kindOf(const char *path)
{
	const char *dot = strrchr(path, '.');
	for (int i = 0; dot && i < 4; i++) if (!strcasecmp(dot, kinds[i])) return i;
	return -1;
}

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t sync32(const uint8_t *p) { return (p[0] & 127u) << 21 | (p[1] & 127u) << 14 | (p[2] & 127u) << 7 | (p[3] & 127u); }

// ---------------------------------------------------------------- MP3
static int mp3Frame(Song *s, drmp3dec_frame_info *info) // naechster Block nach pcm, 0: Ende
{
	for (int junk = 0; junk < 64 * 1024;) {
		if (s->have - s->at < 4096) {
			memmove(s->buf, s->buf + s->at, s->have - s->at);
			s->have -= s->at;
			s->at = 0;
			s->have += fread(s->buf + s->have, 1, MP3_BUF - s->have, s->f);
		}
		if (s->have - s->at < 4) return 0;
		const int n = drmp3dec_decode_frame(&s->dec, s->buf + s->at, s->have - s->at, s->pcm, info);
		if (!info->frame_bytes) { // nichts Brauchbares im Puffer
			if (s->have < MP3_BUF) return 0;
			junk += s->have - s->at - 4;
			s->at = s->have - 4;
			continue;
		}
		s->at += info->frame_bytes;
		junk += info->frame_bytes;
		if (n > 0) return n;
	}
	return 0;
}

static void mp3Jump(Song *s, long to)
{
	fseek(s->f, to, SEEK_SET);
	drmp3dec_init(&s->dec);
	s->have = s->at = s->left = 0;
}

static bool mp3Open(Song *s, const char *path)
{
	uint8_t h[10];
	drmp3dec_frame_info info;
	if (!(s->f = fopen(path, "rb")) || !(s->buf = malloc(MP3_BUF))) return false;
	setvbuf(s->f, NULL, _IONBF, 0);
	fseek(s->f, 0, SEEK_END);
	s->size = ftell(s->f);
	fseek(s->f, 0, SEEK_SET);
	if (fread(h, 1, 10, s->f) == 10 && !memcmp(h, "ID3", 3)) s->start = 10 + sync32(h + 6);
	if (s->start >= s->size) return false;
	mp3Jump(s, s->start);
	const int n = mp3Frame(s, &info);
	if (!n || !info.sample_rate) return false;
	s->rate = info.sample_rate;
	s->ch = info.channels;
	s->start += s->at - info.frame_bytes;
	const uint8_t *head = s->buf + s->at - info.frame_bytes, *x = NULL;
	for (int i = 4; i + 120 < info.frame_bytes && i < 48 && !x; i++) if (!memcmp(head + i, "Xing", 4) || !memcmp(head + i, "Info", 4)) x = head + i;
	const uint32_t flags = x ? be32(x + 4) : 0;
	if (flags & 1) s->total = (uint64_t)be32(x + 8) * n;
	else if (info.bitrate_kbps) s->total = (uint64_t)(s->size - s->start) * 8 / info.bitrate_kbps * s->rate / 1000;
	if (flags & 4) { s->toc = true; memcpy(s->seek, x + 8 + (flags & 1 ? 4 : 0) + (flags & 2 ? 4 : 0), 100); }
	if (x) s->left = 0; // dieser Block enthaelt nur Angaben, keinen Ton
	else { s->left = n; s->leftAt = 0; }
	return true;
}

// ---------------------------------------------------------------- gemeinsam
Song *songOpen(const char *path)
{
	const int kind = kindOf(path);
	Song *s = kind < 0 ? NULL : calloc(1, sizeof *s);
	bool ok = false;
	int err;
	if (!s) return NULL;
	s->kind = kind;
	if (kind == MP3) ok = mp3Open(s, path);
	else if (kind == OGG && (s->ogg = stb_vorbis_open_filename(path, &err, NULL))) {
		const stb_vorbis_info i = stb_vorbis_get_info(s->ogg);
		s->rate = i.sample_rate; s->ch = i.channels; s->total = stb_vorbis_stream_length_in_samples(s->ogg);
		ok = true;
	} else if (kind == FLAC && (s->flac = drflac_open_file(path, NULL))) {
		s->rate = s->flac->sampleRate; s->ch = s->flac->channels; s->total = s->flac->totalPCMFrameCount;
		ok = true;
	} else if (kind == WAV && drwav_init_file(&s->wav, path, NULL)) {
		s->rate = s->wav.sampleRate; s->ch = s->wav.channels; s->total = s->wav.totalPCMFrameCount;
		ok = true;
	}
	if (!ok || s->rate < 8000 || s->rate > 96000 || s->ch < 1 || s->ch > 8) { if (kind == WAV && !ok) { free(s); return NULL; } songClose(s); return NULL; }
	return s;
}

void songClose(Song *s)
{
	if (!s) return;
	if (s->f) fclose(s->f);
	if (s->ogg) stb_vorbis_close(s->ogg);
	if (s->flac) drflac_close(s->flac);
	if (s->kind == WAV) drwav_uninit(&s->wav);
	free(s->buf);
	free(s);
}

int songRate(const Song *s) { return s->rate; }
float songLength(const Song *s) { return (float)s->total / s->rate; }

size_t songRead(Song *s, int16_t *out, size_t frames)
{
	size_t done = 0;
	drmp3dec_frame_info info;
	if (s->kind == MP3) {
		while (done < frames) {
			if (!s->left) {
				if (!(s->left = mp3Frame(s, &info))) break;
				s->leftAt = 0;
				s->ch = info.channels;
			}
			size_t n = frames - done < (size_t)s->left ? frames - done : (size_t)s->left;
			const int16_t *p = s->pcm + s->leftAt * s->ch;
			for (size_t i = 0; i < n; i++, done++) { out[done * 2] = p[i * s->ch]; out[done * 2 + 1] = p[i * s->ch + s->ch - 1]; }
			s->left -= n;
			s->leftAt += n;
		}
		return done;
	}
	if (s->kind == OGG) {
		while (done < frames) {
			const int n = stb_vorbis_get_samples_short_interleaved(s->ogg, 2, out + done * 2, (frames - done) * 2);
			if (n <= 0) break;
			if (s->ch == 1) for (int i = 0; i < n; i++) out[(done + i) * 2 + 1] = out[(done + i) * 2];
			done += n;
		}
		return done;
	}
	int16_t tmp[256 * 8];
	while (done < frames) {
		const size_t want = frames - done < 256 ? frames - done : 256;
		const size_t n = s->kind == FLAC ? drflac_read_pcm_frames_s16(s->flac, want, tmp) : drwav_read_pcm_frames_s16(&s->wav, want, tmp);
		for (size_t i = 0; i < n; i++, done++) { out[done * 2] = tmp[i * s->ch]; out[done * 2 + 1] = tmp[i * s->ch + (s->ch > 1)]; }
		if (n < want) break;
	}
	return done;
}

void songSeek(Song *s, float t)
{
	uint64_t to = t <= 0 ? 0 : (uint64_t)(t * s->rate);
	if (s->total && to >= s->total) to = s->total - 1;
	if (s->kind == OGG) stb_vorbis_seek(s->ogg, to);
	else if (s->kind == FLAC) drflac_seek_to_pcm_frame(s->flac, to);
	else if (s->kind == WAV) drwav_seek_to_pcm_frame(&s->wav, to);
	else if (s->total) {
		const float part = (float)to / s->total;
		float bytes = part;
		if (s->toc) {
			const float at = part * 100;
			const int i = at > 99 ? 99 : (int)at;
			const float a = s->seek[i], b = i < 99 ? s->seek[i + 1] : 256;
			bytes = (a + (b - a) * (at - i)) / 256;
		}
		mp3Jump(s, s->start + (long)(bytes * (s->size - s->start)));
	}
}

// ---------------------------------------------------------------- Angaben in der Datei
static void trim(char *s)
{
	size_t n = strlen(s);
	while (n && (unsigned char)s[n - 1] <= ' ') s[--n] = 0;
	size_t lead = strspn(s, " \t\r\n");
	if (lead) memmove(s, s + lead, n - lead + 1);
	for (; *s; s++) if (*s == '\t' || *s == '\n' || *s == '\r') *s = ' '; // Tabs trennen in mivuu.txt die Spalten
}

static void addUtf8(char *out, size_t cap, size_t *n, unsigned c)
{
	if (c >= 0xD800 && c < 0xE000) return; // Emojis hat keine Schrift auf dem 3DS
	const int len = c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
	if (*n + len >= cap) { *n = cap; return; }
	if (len == 1) out[(*n)++] = c;
	else if (len == 2) { out[(*n)++] = 0xC0 | c >> 6; out[(*n)++] = 0x80 | (c & 63); }
	else { out[(*n)++] = 0xE0 | c >> 12; out[(*n)++] = 0x80 | (c >> 6 & 63); out[(*n)++] = 0x80 | (c & 63); }
	out[*n] = 0;
}

static void id3Text(const uint8_t *p, size_t len, char *out, size_t cap)
{
	size_t n = 0;
	out[0] = 0;
	if (len < 2) return;
	const int enc = *p++;
	len--;
	if (enc == 1 || enc == 2) {
		bool big = enc == 2;
		if (len >= 2 && p[0] == 0xFF && p[1] == 0xFE) { p += 2; len -= 2; }
		else if (len >= 2 && p[0] == 0xFE && p[1] == 0xFF) { big = true; p += 2; len -= 2; }
		for (size_t i = 0; i + 1 < len && n < cap; i += 2) {
			const unsigned c = big ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i];
			if (!c) break;
			addUtf8(out, cap, &n, c);
		}
	} else if (enc == 3) {
		n = len < cap - 1 ? len : cap - 1;
		if (n < len) while (n && (p[n] & 0xC0) == 0x80) n--; // nicht mitten im Zeichen abschneiden
		memcpy(out, p, n);
		out[n] = 0;
	} else for (size_t i = 0; i < len && p[i] && n < cap; i++) addUtf8(out, cap, &n, p[i]);
	trim(out);
}

static void id3Read(const char *path, SongTag *t, uint8_t **cover, size_t *coverLen)
{
	uint8_t h[10], b[600];
	bool band = false;
	FILE *f = fopen(path, "rb");
	if (!f) return;
	if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4) { fclose(f); return; }
	const int v = h[3], hl = v == 2 ? 6 : 10;
	long at = 10, end = 10 + sync32(h + 6);
	if (h[5] & 0x40 && v > 2 && fread(b, 1, 4, f) == 4) at += v == 4 ? sync32(b) : be32(b) + 4;
	while (at + hl < end) {
		if (fseek(f, at, SEEK_SET) || fread(h, 1, hl, f) != (size_t)hl || !h[0]) break;
		const long size = v == 2 ? h[3] << 16 | h[4] << 8 | h[5] : v == 4 ? sync32(h + 4) : be32(h + 4);
		at += hl;
		if (size <= 0 || at + size > end) break;
#define IS(a, b3) (v == 2 ? !memcmp(h, a, 3) : !memcmp(h, b3, 4))
		char *to = NULL, part[16];
		size_t cap = 0;
		if (IS("TT2", "TIT2")) { to = t->title; cap = sizeof t->title; }
		else if (IS("TAL", "TALB")) { to = t->album; cap = sizeof t->album; }
		else if (IS("TP2", "TPE2")) { to = t->artist; cap = sizeof t->artist; band = true; } // Album-Interpret geht vor
		else if (IS("TP1", "TPE1") && !band) { to = t->artist; cap = sizeof t->artist; }
		else if (IS("TRK", "TRCK")) { to = part; cap = sizeof part; }
		if (to) {
			const size_t n = fread(b, 1, size < (long)sizeof b ? size : (long)sizeof b, f);
			id3Text(b, n, to, cap);
			if (to == part) t->track = atoi(part);
			if (to == t->artist && !*to) band = false;
		} else if (cover && !*cover && IS("PIC", "APIC") && size > 20 && size < 4 << 20 && (*cover = malloc(size))) {
			const size_t n = fread(*cover, 1, size, f);
			size_t i = 0;
			while (i + 4 < n && i < 400 && memcmp(*cover + i, "\x89PNG", 4) && memcmp(*cover + i, "\xFF\xD8\xFF", 3)) i++;
			if (i + 4 < n && i < 400) { memmove(*cover, *cover + i, n - i); *coverLen = n - i; }
			else { free(*cover); *cover = NULL; }
		}
		at += size;
	}
	fclose(f);
}

static void comment(SongTag *t, const char *c, size_t len) // "ARTIST=..." aus OGG und FLAC
{
	static const struct { const char *key; size_t at, cap; } keys[] = { { "TITLE=", offsetof(SongTag, title), 96 }, { "ALBUM=", offsetof(SongTag, album), 96 },
		{ "ARTIST=", offsetof(SongTag, artist), 64 }, { "ALBUMARTIST=", offsetof(SongTag, artist), 64 } };
	if (len > 12 && !strncasecmp(c, "TRACKNUMBER=", 12)) { char n[8] = ""; memcpy(n, c + 12, len - 12 < 7 ? len - 12 : 7); t->track = atoi(n); }
	for (int i = 0; i < 4; i++) {
		const size_t k = strlen(keys[i].key);
		char *to = (char *)t + keys[i].at;
		if (len <= k || strncasecmp(c, keys[i].key, k) || (i == 2 && *to)) continue;
		size_t n = len - k < keys[i].cap - 1 ? len - k : keys[i].cap - 1;
		if (n < len - k) while (n && (c[k + n] & 0xC0) == 0x80) n--;
		memcpy(to, c + k, n);
		to[n] = 0;
		trim(to);
	}
}

typedef struct { SongTag *t; uint8_t **cover; size_t *len; } FlacCtx;
static void flacMeta(void *ctx, drflac_metadata *m)
{
	FlacCtx *x = ctx;
	if (m->type == DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) {
		drflac_vorbis_comment_iterator it;
		drflac_uint32 len;
		const char *c;
		drflac_init_vorbis_comment_iterator(&it, m->data.vorbis_comment.commentCount, m->data.vorbis_comment.pComments);
		while ((c = drflac_next_vorbis_comment(&it, &len))) comment(x->t, c, len);
	} else if (m->type == DRFLAC_METADATA_BLOCK_TYPE_PICTURE && x->cover && !*x->cover && m->data.picture.pictureDataSize < 4 << 20 && m->data.picture.pPictureData && (*x->cover = malloc(m->data.picture.pictureDataSize)))
		memcpy(*x->cover, m->data.picture.pPictureData, *x->len = m->data.picture.pictureDataSize);
}

void songTag(const char *path, SongTag *t, uint8_t **cover, size_t *coverLen)
{
	memset(t, 0, sizeof *t);
	if (cover) *cover = NULL;
	switch (kindOf(path)) {
	case MP3: id3Read(path, t, cover, coverLen); break;
	case OGG: {
		int err;
		stb_vorbis *v = stb_vorbis_open_filename(path, &err, NULL);
		if (!v) break;
		const stb_vorbis_comment c = stb_vorbis_get_comment(v);
		for (int i = 0; i < c.comment_list_length; i++) comment(t, c.comment_list[i], strlen(c.comment_list[i]));
		stb_vorbis_close(v);
		break; }
	case FLAC: {
		FlacCtx x = { t, cover, coverLen };
		drflac *f = drflac_open_file_with_metadata(path, flacMeta, &x, NULL);
		if (f) drflac_close(f);
		break; }
	}
}

// ---------------------------------------------------------------- Alben
static int byFile(const void *a, const void *b) // "2 ..." kommt vor "10 ..."
{
	const unsigned char *x = (const unsigned char *)((const Track *)a)->file, *y = (const unsigned char *)((const Track *)b)->file;
	while (*x && *y) {
		if (isdigit(*x) && isdigit(*y)) {
			char *ex, *ey;
			const unsigned long nx = strtoul((const char *)x, &ex, 10), ny = strtoul((const char *)y, &ey, 10);
			if (nx != ny) return nx < ny ? -1 : 1;
			x = (const unsigned char *)ex;
			y = (const unsigned char *)ey;
		} else {
			if (tolower(*x) != tolower(*y)) return tolower(*x) - tolower(*y);
			x++; y++;
		}
	}
	return *x - *y;
}

static uint32_t listFiles(const char *dir, Track *out, int max, int *count) // liefert eine Kennung aus allen Namen
{
	DIR *d = opendir(dir);
	uint32_t key = 0;
	*count = 0;
	for (struct dirent *e; d && *count < max && (e = readdir(d)); ) {
		if (e->d_name[0] == '.' || kindOf(e->d_name) < 0 || strlen(e->d_name) >= sizeof out->file) continue;
		uint32_t h = 2166136261u;
		for (const char *p = e->d_name; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
		key += h; // die Reihenfolge im Ordner ist egal
		strcpy(out[(*count)++].file, e->d_name);
	}
	if (d) closedir(d);
	return key;
}

static void nameFromFile(const char *file, char *out, size_t cap) // "03 - Your Best Friend.mp3" -> "Your Best Friend"
{
	const char *p = file;
	while (isdigit((unsigned char)*p)) p++;
	if (p > file && p - file < 4 && strchr(" .-_)", *p)) p += strspn(p, " .-_)"); else p = file;
	const char *end = strrchr(file, '.');
	if (!*p || !end || p >= end) p = file; // die Datei heisst nur "1.mp3"
	snprintf(out, cap, "%s", p);
	char *dot = strrchr(out, '.');
	if (dot && dot > out) *dot = 0;
	for (char *c = out; *c; c++) if (*c == '_') *c = ' ';
	trim(out);
}

static bool readKnown(const char *dir, uint32_t key, Album *a, Track *t, int max)
{
	char path[200], line[300];
	unsigned k = 0;
	int n = 0;
	snprintf(path, sizeof path, "%s/mivuu.txt", dir);
	FILE *f = fopen(path, "r");
	bool ok = f && fgets(line, sizeof line, f) && sscanf(line, "mivuu1 %x", &k) == 1 && k == key;
	if ((ok = ok && fgets(line, sizeof line, f))) { trim(line); snprintf(a->name, sizeof a->name, "%s", line); }
	if ((ok = ok && fgets(line, sizeof line, f))) { trim(line); snprintf(a->artist, sizeof a->artist, "%s", line); }
	while (ok && fgets(line, sizeof line, f)) {
		char *tab = strchr(line, '\t');
		line[strcspn(line, "\r\n")] = 0;
		if (!tab) continue;
		*tab++ = 0;
		if (t && n < max) { snprintf(t[n].file, sizeof t->file, "%s", line); snprintf(t[n].title, sizeof t->title, "%s", tab); }
		n++;
	}
	if (f) fclose(f);
	a->count = n;
	return ok && n;
}

static bool there(const char *dir, const char *name)
{
	char path[220];
	struct stat s;
	snprintf(path, sizeof path, "%s/%s", dir, name);
	return !stat(path, &s);
}

static void readAlbum(const char *dir, uint32_t key, Album *a, Track *t, int n, const volatile bool *stop)
{
	char path[300];
	static const char *covers[] = { "cover.png", "cover.jpg", "cover.jpeg", "folder.jpg", "folder.png", "folder.jpeg" };
	bool need = true;
	int *no = calloc(n, sizeof *no), order = 0;
	for (int i = 0; i < 6; i++) if (there(dir, covers[i])) need = false;
	for (int i = 0; i < n && !*stop; i++) {
		SongTag tag;
		uint8_t *pic = NULL;
		size_t len = 0;
		snprintf(path, sizeof path, "%s/%s", dir, t[i].file);
		songTag(path, &tag, need ? &pic : NULL, &len);
		if (tag.title[0]) strcpy(t[i].title, tag.title); else nameFromFile(t[i].file, t[i].title, sizeof t->title);
		if (!a->artist[0]) strcpy(a->artist, tag.artist);
		if (!a->name[0]) strcpy(a->name, tag.album);
		if (no && tag.track > 0) { no[i] = tag.track; order++; }
		if (pic) {
			snprintf(path, sizeof path, "%s/cover.%s", dir, pic[0] == 0x89 ? "png" : "jpg");
			FILE *f = fopen(path, "wb");
			if (f) { const bool ok = fwrite(pic, 1, len, f) == len; if (fclose(f) || !ok) remove(path); else need = false; }
			free(pic);
		}
	}
	// Nur nach Nummern ordnen, wenn jeder Song eine eigene hat: bei zwei CDs gaebe es jede doppelt.
	bool own = no && order == n;
	for (int i = 0; own && i < n; i++) for (int k = 0; k < i; k++) if (no[i] == no[k]) { own = false; break; }
	for (int i = 1; own && i < n; i++) { // wenige Eintraege und fast sortiert
		const Track x = t[i];
		const int v = no[i];
		int k = i;
		for (; k && no[k - 1] > v; k--) { t[k] = t[k - 1]; no[k] = no[k - 1]; }
		t[k] = x;
		no[k] = v;
	}
	free(no);
	if (*stop) return;
	if (!a->name[0]) { const char *s = strrchr(dir, '/'); snprintf(a->name, sizeof a->name, "%s", s ? s + 1 : dir); }
	snprintf(path, sizeof path, "%s/mivuu.txt", dir);
	FILE *f = fopen(path, "w");
	if (!f) return;
	fprintf(f, "mivuu1 %08x\n%s\n%s\n", (unsigned)key, a->name, a->artist);
	for (int i = 0; i < n; i++) fprintf(f, "%s\t%s\n", t[i].file, t[i].title);
	const bool ok = !ferror(f);
	if (fclose(f) || !ok) remove(path);
}

static int byName(const void *a, const void *b) {
	const Album *x = a, *y = b;
	return !x->name[0] - !y->name[0] ? !x->name[0] - !y->name[0] : strcasecmp(x->name, y->name); // lose Songs ganz hinten
}

int albumsScan(const char *root, Album *out, int max, volatile int *done, const volatile bool *stop)
{
	Track *t = malloc(ALBUM_TRACKS * sizeof *t);
	DIR *d = opendir(root);
	int n = 0;
	if (done) *done = 0;
	for (struct dirent *e; t && d && n < max && !*stop; ) {
		Album *a = &out[n];
		memset(a, 0, sizeof *a);
		if (!(e = readdir(d))) break;
		if (e->d_name[0] == '.' || kindOf(e->d_name) >= 0 || strlen(root) + strlen(e->d_name) + 2 > sizeof a->dir) continue;
		snprintf(a->dir, sizeof a->dir, "%s/%s", root, e->d_name);
		const uint32_t key = listFiles(a->dir, t, ALBUM_TRACKS, &a->count);
		if (!a->count) continue;
		const int count = a->count;
		if (!readKnown(a->dir, key, a, NULL, 0)) {
			a->name[0] = a->artist[0] = 0;
			a->count = count;
			qsort(t, count, sizeof *t, byFile);
			readAlbum(a->dir, key, a, t, count, stop);
		}
		if (*stop) break;
		n++;
		if (done) *done = n;
	}
	if (d) closedir(d);
	if (t && n < max && !*stop) { // lose Songs direkt in music/
		Album *a = &out[n];
		memset(a, 0, sizeof *a);
		snprintf(a->dir, sizeof a->dir, "%s", root);
		listFiles(root, t, ALBUM_TRACKS, &a->count);
		if (a->count) n++; // ohne Namen, den setzt die Oberflaeche
	}
	free(t);
	qsort(out, n, sizeof *out, byName);
	return n;
}

int albumTracks(const Album *a, Track *out, int max)
{
	Album x;
	int n;
	const uint32_t key = listFiles(a->dir, out, max, &n);
	const int files = n;
	if (readKnown(a->dir, key, &x, out, max)) return x.count < max ? x.count : max;
	n = files; // lose Songs oder eine Karte, auf die man nicht schreiben kann
	listFiles(a->dir, out, max, &n);
	qsort(out, n, sizeof *out, byFile);
	for (int i = 0; i < n; i++) nameFromFile(out[i].file, out[i].title, sizeof out->title);
	return n;
}
