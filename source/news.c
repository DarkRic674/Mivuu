#include "news.h"
#include "disk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

News news[NEWS_MAX];
int newsCount, newsUnread;
static char path[128];

static void save(void)
{
	DiskFile d;
	FILE *f = diskBegin(&d);
	if (!f) return;
	for (int i = 0; i < newsCount; i++) fprintf(f, "%lld\t%s\n", (long long)news[i].when, news[i].text);
	diskEnd(&d, path);
}

// Eigene Zeilen darf man auch am PC eintragen, dann ohne Zeitangabe.
void newsLoad(const char *file)
{
	char line[256];
	snprintf(path, sizeof path, "%s", file);
	FILE *f = fopen(path, "r");
	newsCount = 0;
	while (f && newsCount < NEWS_MAX && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		char *tab = strchr(line, '\t'), *text = tab && strspn(line, "0123456789") == (size_t)(tab - line) ? tab + 1 : line;
		if (!text[0]) continue;
		news[newsCount].when = text != line ? (time_t)atoll(line) : 0;
		snprintf(news[newsCount++].text, sizeof news[0].text, "%s", text);
	}
	if (f) fclose(f);
}

void newsAdd(const char *text)
{
	if (newsCount == NEWS_MAX) newsCount--;
	memmove(&news[1], &news[0], newsCount * sizeof *news);
	news[0].when = time(NULL);
	snprintf(news[0].text, sizeof news[0].text, "%s", text);
	for (char *p = news[0].text; *p; p++) if (*p == '\n' || *p == '\r') *p = ' ';
	newsCount++;
	newsUnread++;
	save();
}

void newsRemove(int i)
{
	if (i < 0 || i >= newsCount) return;
	memmove(&news[i], &news[i + 1], (newsCount - i - 1) * sizeof *news);
	newsCount--;
	save();
}
