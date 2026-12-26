// Eigene Mitteilungen: fertige Downloads, neue Spiele, Discord und selbst Geschriebenes
#pragma once
#include <stdbool.h>
#include <time.h>
#define NEWS_MAX 60
typedef struct { time_t when; char text[160]; } News;
extern News news[NEWS_MAX];   // neueste zuerst
extern int newsCount, newsUnread;
void newsLoad(const char *file);
void newsAdd(const char *text);
void newsRemove(int i);
