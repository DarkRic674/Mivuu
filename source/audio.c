#include "audio.h"
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

enum { CH_LEFT, CH_RIGHT, CH_HOVER, CH_TICK };

// Fest eingebaut: Homescreen und Einrichtung, im Format des Soundchips (DSP-ADPCM). Er dekodiert und wiederholt selbst, das
// kostet keine Rechenzeit: MP3 in Software hat den Old 3DS ausgebremst. Kopf: Rate, Werte je Kanal, dann je Kanal 32 Byte Koeffizienten und Daten.
static const struct { const char *name, *file; } songs[] = { { "Mivuu Home", "romfs:/Mivuu Home.dsp" }, { "Mivuu Hello", "romfs:/Mivuu Hello.dsp" } };

static bool ready;
static volatile bool quit, inSetup, paused, apply;
static volatile bool failed;       // die Musik liess sich nicht laden
static Thread thread;
static LightEvent wake;
static LightLock linear;           // linearAlloc ist nicht fuer mehrere Threads gedacht
static ndspWaveBuf musicBuf[2], hoverBuf, tickBuf;
static ndspAdpcmData musicStart[2];
static u8 *songMem;
static s16 *hoverMem, *tickMem;
static float musicVol = 0.7f;

void audioLock(bool on) { if (on) LightLock_Lock(&linear); else LightLock_Unlock(&linear); }

static void setVol(int ch, float v)
{
	float mix[12] = { ch == CH_RIGHT ? 0 : v, ch == CH_LEFT ? 0 : v };
	ndspChnSetMix(ch, mix);
}

static void dspFrame(void *arg) // zwischen zwei Bloecken des Soundchips: so starten und halten links und rechts genau zusammen
{
	if (!apply) return;
	apply = false;
	for (int c = 0; c < 2; c++) ndspChnSetPaused(CH_LEFT + c, paused);
}

static bool songLoad(int song)
{
	u32 head[2];
	FILE *f = fopen(songs[song].file, "rb");
	if (!f) return false;
	setvbuf(f, NULL, _IONBF, 0);
	bool ok = fread(head, sizeof head, 1, f) == 1 && head[0] >= 8000 && head[0] <= 48000 && head[1] < 8000000;
	const u32 bytes = ok ? (head[1] + 13) / 14 * 8 : 0;
	u16 coef[2][16];
	audioLock(true);
	songMem = ok ? linearAlloc(bytes * 2) : NULL;
	audioLock(false);
	ok = songMem != NULL;
	for (int c = 0; c < 2 && ok; c++) {
		ok = fread(coef[c], sizeof coef[c], 1, f) == 1;
		for (u32 at = 0; at < bytes && ok && !quit; at += 32 * 1024) { // in Haeppchen, damit andere auch an die SD-Karte kommen
			const u32 n = bytes - at < 32 * 1024 ? bytes - at : 32 * 1024;
			ok = fread(songMem + c * bytes + at, 1, n, f) == n;
			svcSleepThread(2000000);
		}
	}
	fclose(f);
	if (!ok || quit) return false;
	DSP_FlushDataCache(songMem, bytes * 2);
	for (int c = 0; c < 2; c++) {
		const int ch = CH_LEFT + c;
		ndspWaveBuf *b = &musicBuf[c];
		ndspChnWaveBufClear(ch);
		ndspChnReset(ch);
		ndspChnSetPaused(ch, true);
		ndspChnSetInterp(ch, NDSP_INTERP_POLYPHASE);
		ndspChnSetRate(ch, head[0]);
		ndspChnSetFormat(ch, NDSP_FORMAT_MONO_ADPCM);
		ndspChnSetAdpcmCoefs(ch, coef[c]);
		setVol(ch, musicVol);
		memset(b, 0, sizeof *b);
		musicStart[c] = (ndspAdpcmData){ .index = songMem[c * bytes] };
		b->data_vaddr = songMem + c * bytes;
		b->nsamples = head[1];
		b->looping = true;
		b->adpcm_data = &musicStart[c];
		ndspChnWaveBufAdd(ch, b);
	}
	apply = true;
	return true;
}

static void songFree(void)
{
	for (int c = 0; c < 2; c++) ndspChnWaveBufClear(CH_LEFT + c);
	svcSleepThread(20000000); // der Soundchip liest sonst noch daraus
	audioLock(true);
	if (songMem) linearFree(songMem);
	audioLock(false);
	songMem = NULL;
}

static void musicThread(void *arg)
{
	while (!quit) {
		const int song = inSetup;
		failed = !songLoad(song);
		while (!quit && inSetup == song) LightEvent_Wait(&wake);
		songFree();
	}
}

bool audioInit(void)
{
	LightLock_Init(&linear);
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

	ndspSetCallback(dspFrame, NULL);
	s32 prio = 0x30;
	svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
	thread = threadCreate(musicThread, NULL, 16 * 1024, prio + 1, -2, false);
	return true;
}

void audioUpdate(void)
{
	if (!ready) return;
	const float target = ndspChnIsPlaying(CH_HOVER) ? 0.22f : 0.7f;
	if (fabsf(target - musicVol) < 0.002f) return;
	musicVol += (target - musicVol) * (target < musicVol ? 0.2f : 0.04f);
	for (int c = 0; c < 2; c++) setVol(CH_LEFT + c, musicVol);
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
	audioLock(true);
	linearFree(hoverMem);
	audioLock(false);
	hoverMem = NULL;
}

void audioHover(Pcm *p)
{
	audioStopHover();
	u32 bytes = p->frames * p->ch * 2;
	if (ready) { audioLock(true); hoverMem = linearAlloc(bytes); audioLock(false); }
	if (hoverMem) {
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
	apply = true;
}

bool audioPaused(void) { return paused; }
const char *audioTrackName(void) { return ready && !failed ? songs[inSetup].name : NULL; }
void audioSetup(bool on) { inSetup = on; if (ready) LightEvent_Signal(&wake); }

void audioExit(void)
{
	if (!ready) return;
	quit = true;
	LightEvent_Signal(&wake);
	if (thread) { threadJoin(thread, U64_MAX); threadFree(thread); }
	ndspExit();
}
