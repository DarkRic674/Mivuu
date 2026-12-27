// tests/songtest.sh baut die Beispieldateien und startet das hier
#include "../source/songs.c"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#include <assert.h>
#include <math.h>

int main(int argc, char **argv)
{
	static Album al[ALBUMS];
	static Track t[ALBUM_TRACKS];
	volatile bool stop = false;
	volatile int done;
	int n = 0;
	for (int round = 0; round < 2; round++) { // beim zweiten Mal aus mivuu.txt
		n = albumsScan(argv[1], al, ALBUMS, &done, &stop);
		for (int i = 0; i < n; i++) {
			const int k = albumTracks(&al[i], t, ALBUM_TRACKS);
			assert(k == al[i].count);
			printf("%d [%s] [%s] %d:", round, al[i].name, al[i].artist, k);
			for (int j = 0; j < k; j++) printf(" %s", t[j].title);
			puts("");
		}
	}
	for (int i = 2; i < argc; i++) { // jede Datei enthaelt einen Ton, der jede Sekunde um 100 Hz steigt, ab 400 Hz
		Song *s = songOpen(argv[i]);
		printf("%s: ", strrchr(argv[i], '/') + 1);
		if (!s) { puts("nein"); continue; }
		printf("%d Hz, %.2f s", songRate(s), songLength(s));
		const float at[] = { 0.3f, 7.5f, 3.5f };
		for (int k = 0; k < 3; k++) {
			static int16_t b[96000 * 2];
			if (k) songSeek(s, at[k]);
			else songRead(s, b, songRate(s) * 0.3f);
			songRead(s, b, songRate(s) / 10);
			const size_t m = songRead(s, b, songRate(s) / 10);
			int zero = 0;
			for (size_t q = 1; q < m; q++) zero += (b[q * 2] >= 0) != (b[q * 2 - 2] >= 0);
			const float hz = zero * 5.0f;
			printf(", %.0f", hz);
			assert(fabsf(hz - (400 + 100 * floorf(at[k] + 0.15f))) < 60);
		}
		size_t all = 0, m;
		int16_t b[4096];
		songSeek(s, 0);
		while ((m = songRead(s, b, 2048))) all += m;
		printf(", ganz %.2f s\n", (float)all / songRate(s));
		assert(fabsf((float)all / songRate(s) - songLength(s)) < 0.3f);
		songClose(s);
	}
	puts("ok");
}
