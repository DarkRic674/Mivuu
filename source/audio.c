#include "audio.h"
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "dr_mp3.h"
#include "loop.h"

enum { CH_MUSIC, CH_HOVER, CH_TICK };
#define BUFS 4
#define BUF_FRAMES 4096

// Fest eingebaut: Homescreen und Einrichtung. Laenge in Bildern ohne die Raender aus loop.h.
static const struct { const char *name, *file; u32 length; } songs[] = { { "Mivuu Home", "romfs:/Mivuu Home.mp3", 3016440 }, { "Mivuu Hello", "romfs:/Mivuu Hello.mp3", 3024000 } };

static bool ready;
static volatile bool quit, inSetup;
static volatile int current = -1;  // laeuft gerade, -1: nichts
static bool paused;
static Thread thread;
static LightEvent wake;
static ndspWaveBuf musicBuf[BUFS], hoverBuf, tickBuf;
static s16 *musicMem, *hoverMem, *tickMem;
static float musicVol = 0.7f;

static void setVol(int ch, float v)
{
	float mix[12] = { v, v };
	ndspChnSetMix(ch, mix);
}

static void dspFrame(void *arg) { LightEvent_Signal(&wake); }

static void musicThread(void *arg)
{
	static Loop loop;
	while (!quit) {
		const int song = inSetup;
		loop.length = songs[song].length;
		if (!drmp3_init_file(&loop.mp3, songs[song].file, NULL)) return;
		if (loop.mp3.channels == 2 && loopStart(&loop)) {
			ndspChnWaveBufClear(CH_MUSIC);
			ndspChnReset(CH_MUSIC);
			ndspChnSetInterp(CH_MUSIC, NDSP_INTERP_LINEAR);
			ndspChnSetRate(CH_MUSIC, loop.mp3.sampleRate);
			ndspChnSetFormat(CH_MUSIC, NDSP_FORMAT_STEREO_PCM16);
			setVol(CH_MUSIC, musicVol);
			memset(musicBuf, 0, sizeof musicBuf);
			ndspChnSetPaused(CH_MUSIC, paused);
			current = song;
			for (bool ok = true; ok && !quit && inSetup == song; LightEvent_Wait(&wake))
				for (int i = 0; i < BUFS && ok; i++) {
					ndspWaveBuf *b = &musicBuf[i];
					if (b->status == NDSP_WBUF_QUEUED || b->status == NDSP_WBUF_PLAYING) continue;
					s16 *mem = musicMem + i * BUF_FRAMES * 2;
					ok = loopRead(&loop, BUF_FRAMES, mem) == BUF_FRAMES;
					if (!ok) break;
					DSP_FlushDataCache(mem, BUF_FRAMES * 4);
					memset(b, 0, sizeof *b);
					b->data_vaddr = mem;
					b->nsamples = BUF_FRAMES;
					ndspChnWaveBufAdd(CH_MUSIC, b);
				}
		}
		current = -1;
		drmp3_uninit(&loop.mp3);
		while (!quit && inSetup == song) LightEvent_Wait(&wake); // nach einem Lesefehler bleibt es still
	}
}

bool audioInit(void)
{
	if (R_FAILED(ndspInit())) return false;
	ready = true;
	ndspSetOutputMode(NDSP_OUTPUT_STEREO);
	LightEvent_Init(&wake, RESET_ONESHOT);

	// Klick-Sounds: zwei kurze, selbst erzeugte Glas-Toene hintereinander im Puffer
	const int n = 2646;
	tickMem = linearAlloc(n * 2 * 2);
	if (tickMem) {
		for (int i = 0; i < n * 2; i++) {
			float t = (i % n) / 22050.0f, f = i < n ? 1320 : 990 + (t > 0.045f ? 495 : 0);
			tickMem[i] = 9000 * expf(-t * (i < n ? 70 : 32)) * (sinf(6.2832f * f * t) + 0.35f * sinf(6.2832f * f * 2.76f * t));
		}
		DSP_FlushDataCache(tickMem, n * 4);
	}

	musicMem = linearAlloc(BUFS * BUF_FRAMES * 4);
	if (musicMem) {
		ndspSetCallback(dspFrame, NULL);
		s32 prio = 0x30;
		svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
		thread = threadCreate(musicThread, NULL, 64 * 1024, prio - 1, -2, false);
	}
	return true;
}

void audioUpdate(void)
{
	if (!ready) return;
	float target = ndspChnIsPlaying(CH_HOVER) ? 0.22f : 0.7f;
	musicVol += (target - musicVol) * (target < musicVol ? 0.2f : 0.04f);
	setVol(CH_MUSIC, musicVol);
}

static void play(int ch, ndspWaveBuf *b, s16 *mem, u32 frames, u32 rate, int channels, float vol)
{
	ndspChnWaveBufClear(ch);
	ndspChnReset(ch);
	ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
	ndspChnSetRate(ch, rate);
	ndspChnSetFormat(ch, channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
	setVol(ch, vol);
	memset(b, 0, sizeof *b);
	b->data_vaddr = mem;
	b->nsamples = frames;
	ndspChnWaveBufAdd(ch, b);
}

void audioStopHover(void)
{
	if (!ready || !hoverMem) return;
	ndspChnWaveBufClear(CH_HOVER);
	linearFree(hoverMem);
	hoverMem = NULL;
}

void audioHover(Pcm *p)
{
	audioStopHover();
	u32 bytes = p->frames * p->ch * 2;
	if (ready && (hoverMem = linearAlloc(bytes))) {
		memcpy(hoverMem, p->data, bytes);
		DSP_FlushDataCache(hoverMem, bytes);
		play(CH_HOVER, &hoverBuf, hoverMem, p->frames, p->rate, p->ch, 0.9f);
	}
	free(p->data);
	p->data = NULL;
}

void audioTick(bool confirm)
{
	if (ready && tickMem) play(CH_TICK, &tickBuf, tickMem + (confirm ? 2646 : 0), 2646, 22050, 1, confirm ? 0.6f : 0.35f);
}

void audioPause(bool on)
{
	paused = on;
	if (ready) ndspChnSetPaused(CH_MUSIC, on);
}

bool audioPaused(void) { return paused; }
const char *audioTrackName(void) { const int c = current; return c < 0 ? NULL : songs[c].name; }
void audioSetup(bool on) { inSetup = on; }

void audioExit(void)
{
	if (!ready) return;
	quit = true;
	LightEvent_Signal(&wake);
	if (thread) { threadJoin(thread, U64_MAX); threadFree(thread); }
	ndspExit();
}
