#define _GNU_SOURCE // strcasestr
#include "pair.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

PairData pairData;

// Holt ein Formularfeld. Ohne text kommen nur Zeichen durch, die in Keys und Links vorkommen.
static void field(const char *body, const char *name, char *out, size_t cap, bool text)
{
	size_t n = 0, len = strlen(name);
	out[0] = 0;
	for (const char *p = body; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
		if (strncmp(p, name, len) || p[len] != '=') continue;
		for (p += len + 1; *p && *p != '&' && n + 1 < cap; p++) {
			int c = *p == '+' && text ? ' ' : (unsigned char)*p;
			if (c == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
				char hex[3] = { p[1], p[2], 0 };
				c = strtol(hex, NULL, 16);
				p += 2;
			}
			if (text ? c >= ' ' && c != 127 : c < 128 && (isalnum(c) || (c && strchr("._-/", c)))) out[n++] = c;
		}
		out[n] = 0;
		return;
	}
}

bool pairParse(const char *body, const char *pin)
{
	char got[8];
	field(body, "pin", got, sizeof got, false);
	if (strcmp(got, pin)) return false;
	char link[160];
	field(body, "sgdb", pairData.sgdb, sizeof pairData.sgdb, false);
	field(body, "app", pairData.app, sizeof pairData.app, false);
	field(body, "secret", pairData.secret, sizeof pairData.secret, false);
	field(body, "bot", pairData.bot, sizeof pairData.bot, false);
	field(body, "name", pairData.name, sizeof pairData.name, true);
	field(body, "channel", link, sizeof link, false);
	const char *id = strrchr(link, '/'); // Kanal-Link: .../channels/<Server>/<Kanal>
	id = id ? id + 1 : link;
	snprintf(pairData.channel, sizeof pairData.channel, "%.*s", (int)strspn(id, "0123456789"), id);
	return true;
}

#ifdef __3DS__
#include <3ds.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include "net.h"
#include "lang.h"

static const char page[] =
	"<!doctype html><html lang=de><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Mivuu verbinden</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>PIN vom 3DS</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>SteamGridDB API-Key</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Einstellungen &rarr; API</small>"
	"<h3>Discord</h3><small>Einmal eine eigene App anlegen, die Schritte stehen in der README. Dein Passwort oder der Token deines Kontos geh&ouml;ren hier nicht rein.</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client Secret</label><input id=c name=secret type=password>"
	"<label for=b>Bot-Token der App</label><input id=b name=bot type=password>"
	"<h3>Discord-Kanal hinzuf&uuml;gen</h3><label for=k>Link zum Kanal</label><input id=k name=channel placeholder='Rechtsklick auf den Kanal, Link kopieren'>"
	"<label for=n>Name</label><input id=n name=name maxlength=30 placeholder='zum Beispiel zocken'>"
	"<button>An den 3DS senden</button></form><p><small>Was du leer l&auml;sst, bleibt wie es ist.</small></main>";
static const char done[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Fertig!</h2>Schau auf deinen 3DS.";
static const char wrong[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Falsche PIN</h2><a href=/>Nochmal</a>";

static const char pageEn[] =
	"<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Connect Mivuu</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>PIN from the 3DS</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>SteamGridDB API key</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Preferences &rarr; API</small>"
	"<h3>Discord</h3><small>Create your own app once, the steps are in the README. Never enter your password or your account token here.</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client secret</label><input id=c name=secret type=password>"
	"<label for=b>Bot token of the app</label><input id=b name=bot type=password>"
	"<h3>Add a Discord channel</h3><label for=k>Link to the channel</label><input id=k name=channel placeholder='Right-click the channel, Copy Link'>"
	"<label for=n>Name</label><input id=n name=name maxlength=30 placeholder='for example gaming'>"
	"<button>Send to the 3DS</button></form><p><small>Anything you leave empty stays as it is.</small></main>";
static const char doneEn[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Done!</h2>Look at your 3DS.";
static const char wrongEn[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Wrong PIN</h2><a href=/>Try again</a>";

static const char pageFr[] =
	"<!doctype html><html lang=fr><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Connecter Mivuu</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>PIN affich&eacute; par la 3DS</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>Cl&eacute; API SteamGridDB</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Preferences &rarr; API</small>"
	"<h3>Discord</h3><small>Cr&eacute;e une fois ta propre application, les &eacute;tapes sont dans le README. Ne saisis jamais ici ton mot de passe ni le token de ton compte.</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client secret</label><input id=c name=secret type=password>"
	"<label for=b>Token du bot de l&#39;application</label><input id=b name=bot type=password>"
	"<h3>Ajouter un salon Discord</h3><label for=k>Lien du salon</label><input id=k name=channel placeholder='Clic droit sur le salon, Copier le lien'>"
	"<label for=n>Nom</label><input id=n name=name maxlength=30 placeholder='par exemple jeux'>"
	"<button>Envoyer &agrave; la 3DS</button></form><p><small>Ce que tu laisses vide reste inchang&eacute;.</small></main>";
static const char doneFr[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>Termin&eacute; !</h2>Regarde ta 3DS.";
static const char wrongFr[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>PIN incorrect</h2><a href=/>R&eacute;essayer</a>";

static const char pageEs[] =
	"<!doctype html><html lang=es><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Conectar Mivuu</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>PIN que muestra la 3DS</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>Clave API de SteamGridDB</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Preferences &rarr; API</small>"
	"<h3>Discord</h3><small>Crea una vez tu propia app, los pasos est&#225;n en el README. Nunca escribas aqu&#237; tu contrase&#241;a ni el token de tu cuenta.</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client secret</label><input id=c name=secret type=password>"
	"<label for=b>Token del bot de la app</label><input id=b name=bot type=password>"
	"<h3>A&#241;adir un canal de Discord</h3><label for=k>Enlace del canal</label><input id=k name=channel placeholder='Clic derecho en el canal, Copiar enlace'>"
	"<label for=n>Nombre</label><input id=n name=name maxlength=30 placeholder='por ejemplo juegos'>"
	"<button>Enviar a la 3DS</button></form><p><small>Lo que dejes vac&#237;o no cambia.</small></main>";
static const char doneEs[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>&#161;Listo!</h2>Mira tu 3DS.";
static const char wrongEs[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>PIN incorrecto</h2><a href=/>Reintentar</a>";

static const char pageJa[] =
	"<!doctype html><html lang=ja><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Mivuu</title>"
	"<style>body{font:17px system-ui;background:#f1f1f8;color:#4a4a56;margin:0;padding:24px}main{max-width:460px;margin:auto;background:#fff;border-radius:24px;padding:28px;box-shadow:0 8px 30px #7876a533}"
	"label{display:block;margin:18px 0 6px;font-weight:700}input{width:100%;box-sizing:border-box;font:inherit;padding:12px;border:2px solid #dddcea;border-radius:12px}small{color:#77768c}"
	"button{margin-top:22px;width:100%;padding:14px;border:0;border-radius:14px;font:inherit;font-weight:700;background:linear-gradient(90deg,#8fd9ff,#c3b2ff,#ffb3dc)}</style>"
	"<main><h2>Mivuu&#12395;&#25509;&#32154;</h2><form method=post action=/ autocomplete=off>"
	"<label for=p>3DS&#12395;&#34920;&#31034;&#12373;&#12428;&#12383;PIN</label><input id=p name=pin inputmode=numeric required maxlength=4>"
	"<label for=s>SteamGridDB&#12398;API&#12461;&#12540;</label><input id=s name=sgdb type=password><small>steamgriddb.com &rarr; Preferences &rarr; API</small>"
	"<h3>Discord</h3><small>&#26368;&#21021;&#12395;&#33258;&#20998;&#12398;&#12450;&#12503;&#12522;&#12434;&#20316;&#25104;&#12375;&#12390;&#12367;&#12384;&#12373;&#12356;&#12290;&#25163;&#38918;&#12399;README&#12395;&#12354;&#12426;&#12414;&#12377;&#12290;&#12497;&#12473;&#12527;&#12540;&#12489;&#12420;&#12450;&#12459;&#12454;&#12531;&#12488;&#12398;&#12488;&#12540;&#12463;&#12531;&#12399;&#32118;&#23550;&#12395;&#20837;&#21147;&#12375;&#12394;&#12356;&#12391;&#12367;&#12384;&#12373;&#12356;&#12290;</small>"
	"<label for=a>Client ID</label><input id=a name=app inputmode=numeric>"
	"<label for=c>Client secret</label><input id=c name=secret type=password>"
	"<label for=b>&#12450;&#12503;&#12522;&#12398;Bot&#12488;&#12540;&#12463;&#12531;</label><input id=b name=bot type=password>"
	"<h3>Discord&#12481;&#12515;&#12531;&#12493;&#12523;&#12434;&#36861;&#21152;</h3><label for=k>&#12481;&#12515;&#12531;&#12493;&#12523;&#12398;&#12522;&#12531;&#12463;</label><input id=k name=channel placeholder='&#12481;&#12515;&#12531;&#12493;&#12523;&#12434;&#21491;&#12463;&#12522;&#12483;&#12463;&#12375;&#12390;&#12300;&#12522;&#12531;&#12463;&#12434;&#12467;&#12500;&#12540;&#12301;'>"
	"<label for=n>&#21517;&#21069;</label><input id=n name=name maxlength=30 placeholder='&#20363;: &#12466;&#12540;&#12512;'>"
	"<button>3DS&#12395;&#36865;&#20449;</button></form><p><small>&#31354;&#27396;&#12398;&#38917;&#30446;&#12399;&#22793;&#26356;&#12373;&#12428;&#12414;&#12379;&#12435;&#12290;</small></main>";
static const char doneJa[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>&#23436;&#20102;&#65281;</h2>3DS&#12434;&#35211;&#12390;&#12367;&#12384;&#12373;&#12356;&#12290;";
static const char wrongJa[] = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:20px system-ui;text-align:center;padding:60px;color:#4a4a56'><h2>PIN&#12364;&#36949;&#12356;&#12414;&#12377;</h2><a href=/>&#12418;&#12358;&#19968;&#24230;</a>";

static bool ready(int s, int events, int ms, volatile bool *stop)
{
	struct pollfd p = { s, events, 0 };
	for (int t = 0; t < ms && !*stop && !netAbort; t += 20) {
		int r = poll(&p, 1, 0);
		if (r) return r > 0;
		svcSleepThread(20000000LL);
	}
	return false;
}

static void reply(int c, const char *html, volatile bool *stop)
{
	char head[160];
	int len = strlen(html), n = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: %d\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", len);
	send(c, head, n, 0);
	for (int off = 0; off < len;) {
		int w = ready(c, POLLOUT, 3000, stop) ? send(c, html + off, len - off > 1024 ? 1024 : len - off, 0) : -1;
		if (w <= 0) break;
		off += w;
	}
}

void pairAddress(char *out, int cap)
{
	struct in_addr a = { gethostid() };
	snprintf(out, cap, "http://%s:%d", inet_ntoa(a), PAIR_PORT);
}

bool pairRun(const char *pin, volatile bool *stop)
{
	static char req[4097];
	bool got = false;
	if (!netReady()) return false;
	int s = socket(AF_INET, SOCK_STREAM, 0), wrongPins = 0;
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PAIR_PORT), .sin_addr.s_addr = gethostid() };
	if (s < 0) return false;
	if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 4)) { close(s); return false; }
	while (!got && !*stop && !netAbort && wrongPins < 5) { // nach fuenf falschen PINs ist Schluss
		if (!ready(s, POLLIN, 500, stop)) continue;
		int c = accept(s, NULL, NULL), n = 0, need = -1;
		if (c < 0) continue;
		while (n < (int)sizeof req - 1 && ready(c, POLLIN, 3000, stop)) {
			int r = recv(c, req + n, sizeof req - 1 - n, 0);
			if (r <= 0) break;
			req[n += r] = 0;
			char *body = strstr(req, "\r\n\r\n"), *cl = strcasestr(req, "Content-Length:");
			if (!body) continue;
			need = (int)(body + 4 - req) + (cl && cl < body ? atoi(cl + 15) : 0);
			if (n >= need) break;
		}
		req[n] = 0;
		char *body = strstr(req, "\r\n\r\n");
		if (body && !strncmp(req, "POST ", 5) && n >= need) {
			got = pairParse(body + 4, pin);
			if (!got) wrongPins++;
			reply(c, got ? byLang(done, doneEn, doneFr, doneEs, doneJa) : byLang(wrong, wrongEn, wrongFr, wrongEs, wrongJa), stop);
		} else if (body) reply(c, byLang(page, pageEn, pageFr, pageEs, pageJa), stop);
		svcSleepThread(100000000LL); // Rest noch rausschicken
		close(c);
	}
	memset(req, 0, sizeof req);
	close(s);
	return got;
}
#endif
