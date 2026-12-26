#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

const char *jsonString(const char *p, char *out, size_t cap)
{
	size_t n = 0;
	if (*p != '"') return p;
	for (p++; *p && *p != '"'; p++) {
		unsigned c = (unsigned char)*p;
		if (c == '\\') {
			if (!*++p) break;
			c = *p == 'n' || *p == 't' ? ' ' : (unsigned char)*p;
			if (*p == 'u') {
				if (strspn(p + 1, "0123456789abcdefABCDEF") < 4) break;
				char hex[5] = { p[1], p[2], p[3], p[4], 0 };
				c = strtoul(hex, NULL, 16);
				p += 4;
				if (c >= 0x80) {
					if (n + 4 < cap) {
						if (c < 0x800) out[n++] = 0xC0 | c >> 6;
						else { out[n++] = 0xE0 | c >> 12; out[n++] = 0x80 | (c >> 6 & 63); }
						out[n++] = 0x80 | (c & 63);
					}
					continue;
				}
			}
		}
		if (n + 1 < cap) out[n++] = c;
	}
	out[n] = 0;
	return *p ? p + 1 : p;
}

size_t jsonQuote(char *out, size_t cap, const char *s)
{
	size_t n = 0;
	out[n++] = '"';
	for (; *s && n + 8 < cap; s++) {
		unsigned char c = *s;
		if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = c; }
		else if (c < 0x20) n += sprintf(out + n, "\\u%04x", c);
		else out[n++] = c;
	}
	out[n++] = '"';
	out[n] = 0;
	return n;
}

int jsonEach(const char *s, int max, JsonField fn, void *ctx)
{
	char key[64], parent[64] = "", full[130];
	int depth = 0, index = -1;
	bool wantKey = false, inObject = false; // inObject: Tiefe 2 ist ein benanntes Unterobjekt
	const char *p = strchr(s, '[');
	if (!p) return 0;
	for (p++; *p;) {
		if (*p == '"') {
			p = jsonString(p, key, sizeof key);
			if (!wantKey) continue;
			while (*p == ' ' || *p == ':') p++;
			if (depth == 1) { strcpy(parent, key); inObject = *p == '{'; fn(ctx, index, key, p); }
			else { snprintf(full, sizeof full, "%s.%s", parent, key); fn(ctx, index, full, p); }
			wantKey = false;
			continue;
		}
		if (*p == '{' || *p == '[') {
			if (depth++ == 0 && ++index >= max) return max;
			wantKey = *p == '{' && (depth == 1 || (depth == 2 && inObject));
		} else if (*p == '}' || *p == ']') { if (depth-- == 0) break; wantKey = false; }
		else if (*p == ',' && (depth == 1 || (depth == 2 && inObject))) wantKey = true;
		p++;
	}
	return index + 1;
}

typedef struct { const char *key; char *out; size_t cap; bool found; } Get;
static void getField(void *ctx, int i, const char *key, const char *v)
{
	Get *g = ctx;
	(void)i;
	if (g->found || strcmp(key, g->key)) return;
	if (*v == '"') jsonString(v, g->out, g->cap);
	else snprintf(g->out, g->cap, "%.*s", (int)strspn(v, "-0123456789"), v);
	g->found = g->out[0] != 0;
}

bool jsonGet(const char *object, const char *key, char *out, size_t cap)
{
	Get g = { key, out, cap, false };
	size_t n = strlen(object);
	char *list = malloc(n + 3);
	out[0] = 0;
	if (!list) return false;
	list[0] = '[';
	memcpy(list + 1, object, n);
	strcpy(list + 1 + n, "]");
	jsonEach(list, 1, getField, &g);
	free(list);
	return g.found;
}
