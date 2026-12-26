// gcc -Wall -Itests -Isource tests/langtest.c -o /tmp/ln && /tmp/ln
#include "../source/lang.c"
#include <assert.h>
static void specs(const char *s, char *out) { for (; *s; s++) if (*s == '%') { do *out++ = *s++; while (*s && !strchr("%dsuXcf", *s)); *out++ = *s; } *out = 0; }
int main(void)
{
	char a[200], b[200], t[60] = "Ordner";
	for (int i = 0; i < WORDS; i++) {
		assert(!i || strcmp(words[i - 1].de, words[i].de) < 0);
		specs(words[i].de, a); specs(words[i].en, b);
		if (strcmp(a, b)) { printf("Platzhalter: %s\n", words[i].de); return 1; }
		assert(!strstr(words[i].en, "ä") && !strstr(words[i].en, "ü") && !strstr(words[i].en, "ß"));
	}
	assert(!strcmp(T("Neu"), "Neu"));
	english = true;
	for (int i = 0; i < WORDS; i++) assert(T(words[i].de) == words[i].en);
	assert(!strcmp(T("Zelda"), "Zelda"));
	langSwap(t, sizeof t); assert(!strcmp(t, "Folder"));
	english = false; langSwap(t, sizeof t); assert(!strcmp(t, "Ordner"));
	printf("%d Texte ok\n", WORDS);
	return 0;
}
