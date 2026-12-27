#pragma once
#include "media.h"
bool audioInit(void); // false: kein DSP (dspfirm.cdc fehlt)
void audioUpdate(void);               // einmal pro Frame, blendet Musik unter Hover-Sounds ab
void audioHover(Pcm *pcm);            // uebernimmt den Puffer
void audioStopHover(void);
void audioTick(bool confirm);
void audioSetup(bool on);              // die Einrichtung hat ihre eigene Musik; darf auch vor audioInit kommen
void audioPause(bool on);              // ebenso
bool audioPaused(void);
const char *audioTrackName(void);     // NULL: laeuft nicht
void audioLock(bool on);               // um jedes linearAlloc und linearFree herum
void audioExit(void);
