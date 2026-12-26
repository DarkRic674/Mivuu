// Freundesliste: Freunde der Konsole (vom gerade aktiven Konto, Nintendo oder Pretendo) plus selbst eingetragene
#pragma once
#include <3ds.h>
#include "mii.h"
#define FRIENDS_MAX 160
typedef struct { char name[48]; bool own, online, hasMii; u64 game; u8 mii[MII_BYTES]; } Friend;
typedef enum { SERVER_UNKNOWN, SERVER_NINTENDO, SERVER_PRETENDO } Server;
Server friendsServer(void); // auf welchen Servern das aktive Freunde-Konto ist
int friendsLoad(Friend *out, const char *file); // blockiert kurz, daher aus dem Netzwerk-Thread
void friendsAddOwn(const char *file, const char *name);
void friendsRemoveOwn(const char *file, const char *name);
