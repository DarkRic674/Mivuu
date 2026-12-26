// Discord mit dem eigenen Konto, nur ueber dokumentierte Schnittstellen:
// Anmeldung per Geraete-Code (OAuth2) und Lobbys, die mit einem Server-Kanal verknuepft sind (Social Layer).
#pragma once
#include <stdbool.h>
#define DC_CHANNELS 8
#define DC_MSGS 50
typedef struct { char id[24], name[48], lobby[24]; } DcChannel;
typedef struct { char id[24], author[48], text[420]; bool mine; } DcMsg;
// Eigene App aus dem Entwicklerportal und die Anmeldung. bot ist nur der Schluessel der App zum Anlegen der Lobby.
typedef struct { char app[24], secret[64], bot[128], access[1100], refresh[1100], user[24], name[48]; } DcAccount;
extern DcAccount dc;
extern DcChannel dcChannels[DC_CHANNELS];
extern int dcChannelCount;
extern char dcCode[16];            // waehrend der Anmeldung: Code fuer discord.com/activate

enum { DC_LOGIN = -20, DC_DENIED = -21, DC_EXPIRED = -22, DC_APP = -23, DC_LINK = -24 };

void dcLoad(const char *accountFile, const char *channelFile);
void dcSave(void);
static inline bool dcHasApp(void) { return dc.app[0] && dc.secret[0] && dc.bot[0]; }
static inline bool dcLoggedIn(void) { return dc.access[0]; }
int dcFind(const char *id);        // -1: nicht in der Liste
bool dcAdd(const char *id, const char *name);

bool dcLogin(volatile bool *stop, int *status);
int dcMessages(int channel, DcMsg *out, int *status); // neueste zuerst
bool dcPost(int channel, const char *text, int *status);
bool dcRemove(int channel, int *status);
const char *dcError(int status);
