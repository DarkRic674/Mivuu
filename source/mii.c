#include "mii.h"
#include <stdio.h>

static int bits(const uint8_t *p, int at, int n) // little-endian Bitfeld
{
	int v = 0;
	for (int i = 0; i < n; i++) v |= (p[(at + i) / 8] >> (at + i) % 8 & 1) << i;
	return v;
}

void miiStudioCode(const uint8_t m[MII_BYTES], char out[MII_CODE])
{
	const uint8_t *eye = m + 0x34, *brow = m + 0x38, *nose = m + 0x3C, *mouth = m + 0x3E, *lip = m + 0x40, *beard = m + 0x42, *glass = m + 0x44, *mole = m + 0x46;
	int hair = bits(m + 0x33, 0, 3), browColor = bits(brow, 5, 3), beardColor = bits(beard, 3, 3), glassColor = bits(glass, 4, 3), mouthColor = bits(mouth, 6, 3);
	const int v[46] = {
		beardColor ? beardColor : 8, bits(beard, 0, 3), m[0x2F],
		bits(eye, 13, 3), bits(eye, 6, 3) + 8, bits(eye, 16, 5), bits(eye, 9, 4), bits(eye, 0, 6), bits(eye, 21, 4), bits(eye, 25, 5),
		bits(brow, 12, 3), browColor ? browColor : 8, bits(brow, 16, 4), bits(brow, 8, 4), bits(brow, 0, 5), bits(brow, 21, 4), bits(brow, 25, 5),
		bits(m + 0x30, 5, 3), bits(m + 0x31, 4, 4), bits(m + 0x30, 1, 4), bits(m + 0x31, 0, 4), bits(m + 0x18, 10, 4), bits(m + 0x18, 0, 1),
		!glassColor ? 8 : glassColor < 6 ? glassColor + 13 : 0, bits(glass, 7, 4), bits(glass, 0, 4), bits(glass, 11, 5),
		hair ? hair : 8, bits(m + 0x33, 3, 1), m[0x32], m[0x2E],
		bits(mole, 1, 4), bits(mole, 0, 1), bits(mole, 5, 5), bits(mole, 10, 5),
		bits(mouth, 13, 3), mouthColor < 4 ? mouthColor + 19 : 0, bits(mouth, 9, 4), bits(mouth, 0, 6), bits(lip, 0, 5),
		bits(beard, 6, 4), bits(lip, 5, 3), bits(beard, 10, 5),
		bits(nose, 5, 4), bits(nose, 0, 5), bits(nose, 9, 5) };
	uint8_t prev = 0;
	out += sprintf(out, "00");
	for (int i = 0; i < 46; i++) out += sprintf(out, "%02x", prev = 7 + (v[i] ^ prev));
}
