// gcc -Wall -g -fsanitize=address,undefined -Isource tests/uptest.c source/update.c source/json.c -lm -o /tmp/up && /tmp/up <Mivuu-SD.zip> <latest.json>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "update.h"
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>
static uint8_t *load(const char *p, size_t *n) { struct stat s; assert(!stat(p, &s)); FILE *f = fopen(p, "rb"); uint8_t *b = malloc(s.st_size + 1); *n = fread(b, 1, s.st_size, f); b[*n] = 0; fclose(f); return b; }
static void put(const char *p, const char *t) { FILE *f = fopen(p, "w"); assert(f); fputs(t, f); fclose(f); }
static bool is(const char *p, const char *t) { size_t n; if (access(p, F_OK)) return false; char *b = (char *)load(p, &n); const bool ok = !strncmp(b, t, strlen(t)); free(b); return ok; }
#define N "/tmp/upt/neu"
#define T "/tmp/upt/ziel"
static void fresh(const char *stand) { assert(!system("rm -rf /tmp/upt; mkdir -p " T "/games")); put(T "/Mivuu.3dsx", "alt"); put(T "/stand.txt", stand); put(T "/settings.txt", "meins"); }
int main(int c, char **v)
{
	size_t n, m;
	uint8_t *zip = load(v[1], &n), *json = load(v[2], &m);
	Update u;
	assert(updateNumber("v3") == 3000 && updateNumber("3.1") == 3001 && updateNumber("v10") > updateNumber("v9.9") && !updateNumber("test") && !updateNumber("") && !updateNumber("v-3"));
	assert(updateParse((char *)json, &u) && updateNumber(u.tag) && strlen(u.sha) == 64 && u.size > 1000000 && !strncmp(u.url, "https://github.com/Z1qwerwe/Mivuu/", 34));
	assert(!updateParse("{\"tag_name\":\"v9\",\"assets\":[]}", &u) && !updateParse("{\"message\":\"Not Found\"}", &u) && !updateParse("", &u));
	assert(!updateParse("{\"tag_name\":\"v9\",\"assets\":[{\"name\":\"Mivuu-SD.zip\",\"size\":5,\"digest\":null}]}", &u)); // ohne Pruefsumme lieber gar nicht
	fresh("30");
	assert(!updateApply(N, T) && is(T "/Mivuu.3dsx", "alt"));
	assert(updateUnpack(zip, n, N) == UP_OK && updateApply(N, T));
	assert(is(T "/Mivuu.3dsx", "3DSX") && is(T "/settings.txt", "meins") && !is(T "/stand.txt", "30") && access(N, F_OK) && access(T "/Mivuu.3dsx.alt", F_OK) && is(T "/README.txt", "MIVUU"));
	assert(!updateApply(N, T));
	fresh("999"); // aelter als das, was da ist
	assert(updateUnpack(zip, n, N) == UP_OK && !updateApply(N, T) && is(T "/Mivuu.3dsx", "alt") && access(N, F_OK));
	fresh("30"); // Strom weg zwischen den Umbenennungen
	assert(updateUnpack(zip, n, N) == UP_OK && !rename(T "/Mivuu.3dsx", T "/Mivuu.3dsx.alt") && updateApply(N, T) && is(T "/Mivuu.3dsx", "3DSX"));
	fresh("30"); // Programm schon getauscht, Rest nicht
	assert(updateUnpack(zip, n, N) == UP_OK && !rename(N "/Mivuu.3dsx", T "/Mivuu.3dsx") && updateApply(N, T) && is(T "/Mivuu.3dsx", "3DSX") && !is(T "/stand.txt", "30"));
	fresh("30"); // ohne Fertig-Marke passiert nichts
	assert(updateUnpack(zip, n, N) == UP_OK && !unlink(N "/fertig.txt") && !updateApply(N, T) && is(T "/Mivuu.3dsx", "alt"));
	uint32_t r = 7; // kaputte Dateien: nie abstuerzen, nie als gut durchgehen lassen, wenn das Programm betroffen ist
	int bad = 0;
	for (int i = 0; i < 60; i++) {
		uint8_t *k = malloc(n);
		memcpy(k, zip, n);
		r = r * 1103515245 + 12345;
		if (i % 3 == 0) bad += updateUnpack(k, r % n, N) != UP_OK;
		else { const size_t at = i % 3 == 1 ? r % n : n - 1 - r % 900; k[at] ^= 1 + r / 7 % 255; const UpdateError e = updateUnpack(k, n, N); bad += e != UP_OK; }
		free(k);
	}
	printf("%d von 60 beschaedigten ZIPs erkannt\n", bad);
	assert(updateUnpack(zip, 0, N) == UP_BROKEN && updateUnpack(zip, 10, N) == UP_BROKEN);
	free(zip); free(json);
	puts("Update ok");
}
