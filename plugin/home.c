// Luma-Plugin: HOME im Spiel startet den 3DS neu, Lumas Autostart laedt dann Mivuu.
// Beim HOME-Druck bittet das Spiel das System mit einem festen Befehl (0x2B0000) ums HOME-Menue. Genau dort haengt sich
// das Plugin ein. Der direkte Programmwechsel (bis Version 21) blieb auf echten Geraeten schwarz.
// Lumas Plugin-Speicher wird ausgelagert, wenn ein Applet aufgeht; deshalb zieht der Code in eigene Seiten um.
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int s32;

// Gibt Mivuu beim Spielstart mit, Luma legt es in den Kopf vor dem Plugin.
static u32 real; // Luma-Version, im Emulator 0

static s32 closeHandle(u32 a) { register u32 r0 asm("r0") = a; asm volatile("svc 0x23" : "+r"(r0) :: "r1", "r2", "r3", "r12", "lr", "memory", "cc"); return r0; }
static s32 send(u32 h) { register u32 r0 asm("r0") = h; asm volatile("svc 0x32" : "+r"(r0) :: "r1", "r2", "r3", "r12", "lr", "memory", "cc"); return r0; }
static void sleepMs(u32 ms)
{
	u64 ns = ms * 1000000ULL;
	register u32 r0 asm("r0") = (u32)ns, r1 asm("r1") = (u32)(ns >> 32);
	asm volatile("svc 0x0A" : "+r"(r0), "+r"(r1) :: "r2", "r3", "r12", "lr", "memory", "cc");
}
static s32 connect(u32 *out, const char *port)
{
	register u32 r0 asm("r0") = 0, r1 asm("r1") = (u32)port;
	asm volatile("svc 0x2D" : "+r"(r0), "+r"(r1) :: "r2", "r3", "r12", "lr", "memory", "cc");
	*out = r1;
	return r0;
}
static u32 *cmd(void) { u32 t; asm("mrc p15, 0, %0, c13, c0, 3" : "=r"(t)); return (u32 *)(t + 0x80); }

static u32 srv;

#define LUMA (*(volatile u32 *)0x1FF800F0) // Zustand des Plugin-Laders: 1 geladen, 2 ausgelagert
static s32 call(u32 h, u32 *c) { s32 r = send(h); return r < 0 ? r : (s32)c[1]; }

// Wie weit es kam, steht in home-code.bin. Mivuu zeigt es in den Einstellungen an.
static const char codePath[] = "/3ds/Mivuu/home-code.bin", infoPath[] = "/3ds/Mivuu/home-info.bin"; // gleich lang
static void save(const char *path, const u32 *data, u32 size)
{
	static const char none[] = "";
	static u32 fs;
	u32 *c = cmd();
	if (!fs) {
		c[0] = 0x50100; c[1] = 'f' | 's' << 8 | ':' << 16 | (u32)'U' << 24; c[2] = 'S' | 'E' << 8 | 'R' << 16; c[3] = 7; c[4] = 0;
		if (call(srv, c) < 0) return;
		fs = c[3];
		c[0] = 0x8010002; c[1] = 0x20; c[2] = 0;   // Initialize
		if (call(fs, c) < 0) return;
	}
	c[0] = 0x8030204; c[1] = 0; c[2] = 9; c[3] = 1; c[4] = 1; c[5] = 3; c[6] = sizeof codePath; c[7] = 6; c[8] = 0; // OpenFileDirectly auf der SD-Karte
	c[9] = 1 << 14 | 2 << 10 | 2; c[10] = (u32)none; c[11] = sizeof codePath << 14 | 2; c[12] = (u32)path;
	if (call(fs, c) < 0) return;
	const u32 file = c[3];
	c[0] = 0x8030102; c[1] = c[2] = 0; c[3] = size; c[4] = 0x10001; c[5] = size << 4 | 10; c[6] = (u32)data;
	call(file, c);
	c[0] = 0x8080000;
	call(file, c);
	closeHandle(file);
}

static void note(u32 step, s32 result) { static u32 data[2]; data[0] = step; data[1] = result; save(codePath, data, sizeof data); }

static void reboot(void)
{
	if (real) *(volatile u32 *)0xA0000438 = 0;     // Startauftrag im RAM (0x20000438) ungueltig machen: nur ohne ihn greift der Autostart
	register u32 r0 asm("r0") = 7, r1 asm("r1") = 0, r2 asm("r2") = 0, r3 asm("r3") = 0;
	asm volatile("svc 0x7C" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3) :: "r12", "lr", "memory", "cc"); // kommt nicht zurueck
}

#define ASK 0x2B0000 // APT:PrepareToJumpToHomeMenu
static volatile u32 ready, asked, odd;

__attribute__((used)) static void instead(u32 apt) // im Thread des Spiels, das hier schon mit APT verbunden ist
{
	u32 *c = cmd();
	if (!ready) return;
	if (c[0] != ASK) return;
	c[0] = 0x50040; c[1] = 0xFF;                   // GetAppletManInfo: nur APT kennt das HOME-Menue als 0x101
	if (call(apt, c) < 0 || (c[4] & 0xFFFF) != 0x101) { odd = c[1] ? c[1] : c[4]; c[0] = ASK; return; }
	asked = 1;
	note(7, 0);
	reboot();
	note(5, 0);
	c[0] = ASK;
}

// Jede umgebogene Stelle (svc 0x32) im Spiel springt ueber eine Luecke am Ende des Programmcodes in ihren eigenen Umweg.
// Der muss fuer jeden anderen Befehl unsichtbar sein, auch die Flags bleiben.
#define SITES 128
#define WAY 16
static u32 ways[SITES][WAY], hooks, info[40]; // info: Anfang, Groesse, alle Stellen, passende, Stellen in Thumb, dann Code der ersten beiden

static void body(void)
{
	u32 *c = cmd();
	sleepMs(5000); // das Spiel erst in Ruhe hochfahren lassen
	if (connect(&srv, "srv:") < 0) return;
	c[0] = 0x10002; c[1] = 0x20; c[2] = 0;         // RegisterClient
	s32 r = call(srv, c);
	if (r < 0) { note(1, r); return; }
	save(infoPath, info, sizeof info);
	if (!hooks) { note(2, info[2] << 16 | info[4]); return; }
	note(2, hooks << 16 | info[2]);
	ready = 1;
	while (!asked) {                               // ausgelagert ohne Anfrage: Menue oder Applet kam auf einem anderen Weg
		sleepMs(100);
		if ((LUMA & 0xFFFF) == 2) { note(odd ? 21 : 20, odd ? odd : hooks << 16 | info[2]); return; }
	}
}

void run(void) { body(); asm volatile("svc 0x09"); __builtin_unreachable(); }

static u64 stack[0x1000 / 8];
extern u32 homeAt[], homeFrom[], homeCodeEnd[], homeEnd[]; // aus home.ld

#define START __attribute__((section(".start"), used))
START static s32 thread(u32 prio)
{
	register u32 r0 asm("r0") = prio, r1 asm("r1") = (u32)run, r2 asm("r2") = 0, r3 asm("r3") = (u32)(stack + sizeof stack / 8);
	register s32 r4 asm("r4") = -2;
	asm volatile("svc 0x08" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3) : "r"(r4) : "r12", "lr", "memory", "cc");
	return r0;
}

START static u32 region(u32 at, u32 *size) // QueryMemory: Groesse und Rechte
{
	register u32 r0 asm("r0") = 0, r1 asm("r1") = 0, r2 asm("r2") = at, r3 asm("r3"), r4 asm("r4"), r5 asm("r5");
	asm volatile("svc 0x02" : "+r"(r0), "+r"(r1), "+r"(r2), "=r"(r3), "=r"(r4), "=r"(r5) :: "r12", "lr", "memory", "cc");
	*size = (s32)r0 < 0 ? 0 : r1 + r2 - at;
	return r3;
}

START static int asks(const u32 *from, const u32 *end, const u32 *p) // wird kurz vor p der Befehl 0x2B0000 geladen?
{
	for (int i = 1; i <= 40 && p - i >= from; i++) {
		const u32 w = p[-i];
		if (w == 0xEF000032) return 0;             // gehoert schon zur vorigen Anfrage
		if ((w & 0x0FFF0FFF) == 0x03A0082B) return 1; // mov rX, #0x2B0000
		if ((w & 0x0FFF0000) == 0x059F0000 && p - i + 2 + (w >> 2 & 0x3FF) < end && p[-i + 2 + (w >> 2 & 0x3FF)] == ASK) return 1; // ldr rX, =0x2B0000
	}
	return 0;
}

START static void patch(void) // laeuft, bevor das Spiel seinen ersten Befehl ausfuehrt
{
	u32 *const from = (u32 *)0x100000, *end = from, size;
	do { const u32 perm = region((u32)end, &size); if (!size || (end != from && !(perm & 4))) break; end += size / 4; } while (end < from + 0xF00000);
	u32 total = 0, exact = 0;
	for (u32 *p = from; p < end; p++) {
		if (*p == 0xEF000032) {
			if (total < 2) for (int k = 0; k < 16; k++) info[8 + total * 16 + k] = p - 10 >= from && p + 6 < end ? p[k - 10] : 0;
			total++;
			exact += asks(from, end, p);
		}
		if ((*p & 0xFFFF) == 0xDF32 || *p >> 16 == 0xDF32) info[4]++;
	}
	info[0] = (u32)from; info[1] = (u32)(end - from) * 4; info[2] = total; info[3] = exact;
	const int all = !exact || total <= 8;          // aeltere Spiele haben nur eine gemeinsame Stelle, neuere viele hundert
	u32 *gap = end;                                // je Stelle zwei leere Worte am Ende
	for (u32 *p = from; p < end && hooks < SITES; p++) {
		if (*p != 0xEF000032 || !(all || asks(from, end, p))) continue;
		if (gap - 2 <= p || gap[-1] || gap[-2] || gap[-3] || gap[-4]) break;
		static const u32 way[] = {
			0xE92D500F,                            // push {r0-r3, r12, lr}
			0xE10F1000, 0xE92D0006,                // mrs r1, cpsr; push {r1, r2}
			0xEE1DCF70, 0xE59CC080, 0xE35C082B,    // Befehl aus dem TLS lesen; cmp r12, #0x2B0000
			0x059FC01C, 0x012FFF3C,                // ldreq r12, [Wort 15]; blxeq r12
			0xE8BD0006, 0xE128F001,                // pop {r1, r2}; msr cpsr_f, r1
			0xE8BD500F, 0xEF000032,                // pop; svc 0x32
			0xE51FF004 };                          // ldr pc, [naechstes Wort]
		u32 *w = ways[hooks++];
		for (u32 k = 0; k < sizeof way / 4; k++) w[k] = way[k];
		w[13] = (u32)(p + 1);
		w[15] = (u32)instead;
		gap -= 2;
		gap[0] = 0xE51FF004; gap[1] = (u32)w;
		*p = 0xEA000000 | ((gap - p - 2) & 0xFFFFFF); // b gap
	}
}

START static s32 pages(u32 size) // Lumas ControlMemoryUnsafe aus dem Bereich BASE oder SYSTEM, sonst (Emulator) normaler Spielspeicher
{
	for (int i = 0; i < 3; i++) {
		volatile u32 got = 0;
		register u32 r0 asm("r0") = i < 2 ? (u32)&got : i ? 3 : 0, r1 asm("r1") = (u32)homeAt, r2 asm("r2") = i < 2 ? size : 0, r3 asm("r3") = i < 2 ? 0x10003 | (3 - i) << 8 : size, r4 asm("r4") = i < 2 ? 7 : 3;
		if (i < 2) asm volatile("svc 0xA3" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3), "+r"(r4) :: "r5", "r6", "r7", "r8", "r12", "lr", "memory", "cc");
		else { asm volatile("svc 0x01" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3), "+r"(r4) :: "r12", "lr", "memory", "cc"); got = r1; }
		if ((s32)r0 >= 0 && got == (u32)homeAt) return 0;
	}
	return -1;
}

__attribute__((section(".start.first"), used)) void _start(void) // kommt aus dem Startcode des Spiels
{
	if (pages(((u32)homeEnd - (u32)homeAt + 0xFFF) & ~0xFFFu) < 0) return;
	u32 *to = homeAt, *from = homeFrom;
	while (to < homeCodeEnd) *to++ = *from++;
	while (to < homeEnd) *to++ = 0;
	real = *(volatile u32 *)0x07000080;
	patch();
	asm volatile("svc 0x92\nsvc 0x94" ::: "r0", "r1", "r2", "r3", "r12", "lr", "memory", "cc");
	if (thread(0x1C) < 0) thread(0x30); // moeglichst vor dem Spiel dran sein
}
