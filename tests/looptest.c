// gcc -O2 -Isource tests/looptest.c -lm -o /tmp/lt && /tmp/lt "romfs/Mivuu Home.mp3" <Bilder> soll.wav
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#include <stdbool.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "loop.h"
int main(int c, char **v)
{
	static Loop l;
	unsigned ch, rate;
	drwav_uint64 n;
	short *want = drwav_open_file_and_read_pcm_frames_s16(v[3], &ch, &rate, &n, NULL), *got = malloc(4096 * 4);
	l.length = atoi(v[2]);
	if (!want || n != l.length || !drmp3_init_file(&l.mp3, v[1], NULL) || l.mp3.channels != 2 || !loopStart(&l)) return puts("Start fehlgeschlagen"), 1;
	double err = 0, sig = 0, seam = 0, seamSig = 0;
	for (drmp3_uint32 at = 0; at < l.length * 5 / 2; at += 4096) { // zweieinhalb Durchlaeufe, wie im Launcher
		if (loopRead(&l, 4096, got) != 4096) return puts("zu wenig gelesen"), 1;
		for (int i = 0; i < 8192; i++) {
			const drmp3_uint32 p = (at + i / 2) % l.length;
			const double w = want[p * 2 + i % 2], d = got[i] - w;
			err += d * d; sig += w * w;
			if (at > 4096 && (p < 1000 || p > l.length - 1000)) { seam += d * d; seamSig += w * w; }
		}
	}
	printf("Fehler gesamt %.1f %%, an der Naht %.1f %%\n", 100 * sqrt(err / sig), 100 * sqrt(seam / seamSig));
	return err / sig > 0.01 || seam / seamSig > 0.02;
}
