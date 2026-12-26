// Endlos-Musik ohne Luecke: Im Stueck stehen vorn und hinten LOOP_PAD Bilder vom jeweils anderen Ende, die beim Abspielen
// uebersprungen werden. So liegt der MP3-Anlauf nie an der Nahtstelle. Einbindende Datei laedt vorher dr_mp3.h.
#pragma once
#define LOOP_PAD 4410
typedef struct { drmp3 mp3; drmp3_uint32 length, at; } Loop; // Laenge ohne die Raender

static inline bool loopStart(Loop *l) { l->at = 0; return drmp3_seek_to_pcm_frame(&l->mp3, LOOP_PAD); }

// Immer Stereo. Liefert weniger als n nur bei einem Lesefehler.
static inline drmp3_uint32 loopRead(Loop *l, drmp3_uint32 n, drmp3_int16 *out)
{
	drmp3_uint32 done = 0;
	while (done < n) {
		drmp3_uint32 want = n - done < l->length - l->at ? n - done : l->length - l->at;
		const drmp3_uint32 got = drmp3_read_pcm_frames_s16(&l->mp3, want, out + done * 2);
		done += got;
		l->at += got;
		if (got < want || (l->at == l->length && !loopStart(l))) break;
	}
	return done;
}
