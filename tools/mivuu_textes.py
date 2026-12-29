#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Éditeur des textes de Mivuu (3DS) : français, anglais, allemand, espagnol et japonais.

Lancement : double-clic, ou « python mivuu_textes.py ». Python 3.8+ avec Tkinter, rien à installer.
Les changements vont dans 3ds/Mivuu/lang.txt sur la carte SD. Mivuu les lit au démarrage, sans recompilation.
"""
import os
import re
import string
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

LANGS = (("fr", "Français"), ("en", "Anglais"), ("de", "Allemand"), ("es", "Espagnol"), ("ja", "Japonais"))
COLUMN = {"de": 1, "en": 2, "fr": 3, "es": 4, "ja": 5}
MAX_BYTES = 200          # Mivuu ignore les textes plus longs
HEADER = "# Textes de Mivuu, écrits par mivuu_textes.py : langue <tab> texte allemand d'origine <tab> nouveau texte\n"
# Même découpage que spec() dans source/lang.c
SPEC = re.compile(r"%[ #+\-.0-9lhz]*[\s\S]?")


# ------------------------------------------------------------------ données
def original(row, lang):
    return row[COLUMN[lang]]


def check(base, new):
    """Erreur qui empêcherait Mivuu d'utiliser ce texte, ou None."""
    if "\t" in new or "\n" in new or "\r" in new:
        return "Pas de tabulation ni de retour à la ligne."
    if len(new.encode("utf-8")) > MAX_BYTES:
        return "Texte trop long (%d octets au maximum)." % MAX_BYTES
    if new and SPEC.findall(base) != SPEC.findall(new):
        wanted = SPEC.findall(base)
        if wanted:
            return "Il faut garder exactement, dans cet ordre : " + "   ".join(wanted)
        return "Le signe % n'est pas possible dans ce texte."
    return None


def width(text):
    """Largeur en pixels sur la 3DS (police normale)."""
    return sum(WIDTHS.get(c, 9) for c in SPEC.sub("88", text))


def warn(row, new):
    """Remarques qui n'empêchent pas l'enregistrement."""
    out = []
    odd = sorted({c for c in SPEC.sub("", new) if c not in WIDTHS})
    if odd:
        out.append("absent de la police de Mivuu : " + " ".join(odd))
    room = max(width(original(row, l)) for l, _ in LANGS)
    if width(new) > room * 1.05 + 4:
        out.append("plus large que l'original, il sera peut-être coupé par « ... »")
    return out


def parse(text):
    """Contenu de lang.txt -> ({(langue, clé): texte}, lignes inconnues à conserver)."""
    keys = {row[1]: row for row in BASE}
    changes, other = {}, []
    for line in text.lstrip("\ufeff").replace("\r\n", "\n").split("\n"):
        part = line.split("\t", 2)
        if not line or line == HEADER.strip():
            continue
        if len(part) == 3 and part[0] in COLUMN and part[1] in keys:
            if part[2] != original(keys[part[1]], part[0]):
                changes[part[0], part[1]] = part[2]
        else:
            other.append(line)
    return changes, other


def dump(changes, other=()):
    lines = ["%s\t%s\t%s\n" % (l, k, changes[l, k]) for l, k in sorted(changes)]
    return HEADER + "".join(o + "\n" for o in other) + "".join(lines)


def save_file(path, text):
    """Écrit à côté puis remplace ; l'ancienne version reste en .bak."""
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
        f.flush()
        os.fsync(f.fileno())
    if os.path.exists(path):
        os.replace(path, path + ".bak")
    os.replace(tmp, path)


def mivuu_folder(root):
    """Dossier Mivuu à partir de la carte SD, du dossier 3ds ou du dossier Mivuu lui-même."""
    for sub in ("", "Mivuu", os.path.join("3ds", "Mivuu")):
        p = os.path.join(root, sub) if sub else root
        if os.path.isfile(os.path.join(p, "Mivuu.3dsx")):
            return p
    return None


def guess_folder():
    home = os.path.expanduser("~")
    roots = [os.path.dirname(os.path.abspath(__file__))]
    if os.name == "nt":
        roots += [d + ":\\" for d in string.ascii_uppercase[3:]]
        appdata = os.environ.get("APPDATA", "")
        roots += [os.path.join(appdata, n, "sdmc") for n in ("Azahar", "Citra", "Lime3DS")]
    else:
        for base in ("/Volumes", "/media/" + os.path.basename(home), "/run/media/" + os.path.basename(home)):
            if os.path.isdir(base):
                roots += [os.path.join(base, d) for d in sorted(os.listdir(base))]
        roots += [os.path.join(home, ".local/share/azahar-emu/sdmc"), os.path.join(home, "Library/Application Support/Azahar/sdmc")]
    for r in roots:
        try:
            found = mivuu_folder(r)
        except OSError:
            continue
        if found:
            return found
    return None


# ------------------------------------------------------------------ interface
BG, PANEL, FIELD, INK, SOFT = "#1e1e28", "#282836", "#333346", "#ececf6", "#a0a0b8"
ACCENT, CHANGED, BAD, WARN = "#7a68e0", "#ffc06a", "#ff7a86", "#ffc06a"


class App:
    def __init__(self, root):
        self.root = root
        self.path, self.changes, self.other = None, {}, []
        self.saved = dump({})
        self.row, self.loading = None, False
        root.title("Textes de Mivuu")
        root.geometry("1180x800")
        root.minsize(820, 620)
        root.configure(bg=BG)
        self.style()
        self.build()
        root.protocol("WM_DELETE_WINDOW", self.close)
        root.bind("<Control-s>", lambda e: self.save())
        root.bind("<Control-o>", lambda e: self.choose())
        root.bind("<Control-f>", lambda e: self.search.focus_set())
        folder = guess_folder()
        if folder:
            self.open(folder)
        self.refresh()

    def style(self):
        s = ttk.Style()
        s.theme_use("clam")
        font = ("Segoe UI", 10)
        s.configure(".", background=BG, foreground=INK, fieldbackground=FIELD, font=font, bordercolor=PANEL, lightcolor=PANEL, darkcolor=PANEL)
        s.configure("Soft.TLabel", foreground=SOFT)
        s.configure("TButton", background=FIELD, padding=(12, 6), borderwidth=0)
        s.map("TButton", background=[("active", ACCENT)], foreground=[("disabled", SOFT)])
        s.configure("Main.TButton", background=ACCENT, foreground="#ffffff")
        s.configure("TEntry", insertcolor=INK, padding=6)
        s.configure("TCheckbutton", background=BG, indicatorbackground=FIELD, indicatorforeground=INK)
        s.map("TCheckbutton", background=[("active", BG)])
        s.map("TCombobox", fieldbackground=[("readonly", FIELD)], foreground=[("readonly", INK)])
        s.configure("TCombobox", arrowcolor=INK, background=FIELD, padding=5)
        self.root.option_add("*TCombobox*Listbox.background", FIELD)
        self.root.option_add("*TCombobox*Listbox.foreground", INK)
        s.configure("Treeview", background=PANEL, fieldbackground=PANEL, foreground=INK, rowheight=26, borderwidth=0)
        s.configure("Treeview.Heading", background=FIELD, foreground=SOFT, relief="flat", padding=5)
        s.map("Treeview.Heading", background=[("active", FIELD)])
        s.map("Treeview", background=[("selected", ACCENT)], foreground=[("selected", "#ffffff")])
        s.configure("Vertical.TScrollbar", background=FIELD, troughcolor=BG, arrowcolor=SOFT)

    def build(self):
        bar = ttk.Frame(self.root, padding=(12, 12, 12, 6))
        bar.pack(fill="x")
        ttk.Button(bar, text="Ouvrir la carte SD ...", command=self.choose).pack(side="left")
        ttk.Button(bar, text="Enregistrer", style="Main.TButton", command=self.save).pack(side="left", padx=8)
        self.where = ttk.Label(bar, style="Soft.TLabel")
        self.where.pack(side="left", padx=6)

        bar = ttk.Frame(self.root, padding=(12, 0, 12, 8))
        bar.pack(fill="x")
        ttk.Label(bar, text="Rechercher").pack(side="left")
        self.query = tk.StringVar()
        self.query.trace_add("write", lambda *a: self.refresh())
        self.search = ttk.Entry(bar, textvariable=self.query, width=34)
        self.search.pack(side="left", padx=8)
        self.group = ttk.Combobox(bar, state="readonly", width=20, values=["Toutes les parties"] + sorted({r[0] for r in BASE}))
        self.group.current(0)
        self.group.bind("<<ComboboxSelected>>", lambda e: self.refresh())
        self.group.pack(side="left", padx=8)
        self.only = tk.BooleanVar()
        ttk.Checkbutton(bar, text="Modifiés seulement", variable=self.only, command=self.refresh).pack(side="left", padx=8)
        self.count = ttk.Label(bar, style="Soft.TLabel")
        self.count.pack(side="right")

        edit = ttk.Frame(self.root, padding=(12, 8, 12, 12))   # placé avant la liste : reste visible si la fenêtre est petite
        edit.pack(side="bottom", fill="x")
        edit.columnconfigure(1, weight=1)
        self.vars, self.entries, self.notes = {}, {}, {}
        for i, (lang, name) in enumerate(LANGS):
            ttk.Label(edit, text=name).grid(row=i * 2, column=0, sticky="w", padx=(0, 10))
            v = tk.StringVar()
            v.trace_add("write", lambda *a, l=lang: self.typed(l))
            e = ttk.Entry(edit, textvariable=v, font=("Segoe UI", 11))
            e.grid(row=i * 2, column=1, sticky="ew")
            ttk.Button(edit, text="Masquer", command=lambda l=lang: self.vars[l].set("")).grid(row=i * 2, column=2, padx=(8, 0))
            ttk.Button(edit, text="Original", command=lambda l=lang: self.reset(l)).grid(row=i * 2, column=3, padx=(6, 0))
            n = ttk.Label(edit, style="Soft.TLabel")
            n.grid(row=i * 2 + 1, column=1, columnspan=3, sticky="w", pady=(0, 3))
            self.vars[lang], self.entries[lang], self.notes[lang] = v, e, n

        box = ttk.Frame(self.root, padding=(12, 0))
        box.pack(fill="both", expand=True)
        self.tree = ttk.Treeview(box, columns=[l for l, _ in LANGS] + ["group"], show="headings", selectmode="browse")
        for c, t, w in [(l, n, 200) for l, n in LANGS] + [("group", "Partie", 110)]:
            self.tree.heading(c, text=t, anchor="w")
            self.tree.column(c, width=w, minwidth=80, stretch=c != "group")
        self.tree.tag_configure("changed", foreground=CHANGED)
        scroll = ttk.Scrollbar(box, command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)
        self.tree.bind("<<TreeviewSelect>>", lambda e: self.select())

    # -------------------------------------------------------------- liste
    def now(self, row, lang):
        return self.changes.get((lang, row[1]), original(row, lang))

    def touched(self, row):
        return any((l, row[1]) in self.changes for l, _ in LANGS)

    def values(self, row):
        return [self.now(row, l) or "(masqué)" for l, _ in LANGS] + [row[0]]

    def refresh(self):
        q, group = self.query.get().casefold().strip(), self.group.get()
        keep = self.row
        self.tree.delete(*self.tree.get_children())
        shown = 0
        for i, row in enumerate(BASE):
            if self.group.current() > 0 and row[0] != group:
                continue
            if self.only.get() and not self.touched(row):
                continue
            if q and not any(q in t.casefold() for l, _ in LANGS for t in (self.now(row, l), original(row, l))):
                continue
            self.tree.insert("", "end", iid=str(i), values=self.values(row), tags=("changed",) if self.touched(row) else ())
            shown += 1
        iid = str(BASE.index(keep)) if keep else ""
        if not (iid and self.tree.exists(iid)):
            iid = next(iter(self.tree.get_children()), "")
        if iid:
            self.tree.selection_set(iid)
            self.tree.update_idletasks()
            self.tree.see(iid)
        else:
            self.show(None)
        self.found = shown
        self.status()

    def status(self):
        n = len(self.changes)
        self.count.configure(text="%d textes affichés, %d modifié%s" % (self.found, n, "s" if n > 1 else ""))
        self.where.configure(text=self.path or "Aucune carte SD ouverte")
        self.root.title(("● " if self.dirty() else "") + "Textes de Mivuu")

    def select(self):
        sel = self.tree.selection()
        if sel:
            self.show(BASE[int(sel[0])])

    def show(self, row):
        self.row, self.loading = row, True
        for l, _ in LANGS:
            self.vars[l].set(self.now(row, l) if row else "")
            self.entries[l].configure(state="normal" if row else "disabled")
        self.loading = False
        for l, _ in LANGS:
            self.note(l)

    # -------------------------------------------------------------- édition
    def note(self, lang):
        label = self.notes[lang]
        if not self.row:
            label.configure(text="")
            return
        base, new = original(self.row, lang), self.vars[lang].get()
        error = check(base, new)
        hints = [] if error or new == base else warn(self.row, new)
        if error:
            label.configure(text="Non retenu. " + error, foreground=BAD)
        elif hints:
            label.configure(text="Attention : " + " ; ".join(hints), foreground=WARN)
        elif not new:
            label.configure(text="Masqué dans Mivuu. Original : " + base, foreground=SOFT)
        else:
            label.configure(text="%d px%s" % (width(new), "" if new == base else ". Original : " + base), foreground=SOFT)

    def typed(self, lang):
        if self.loading or not self.row:
            return
        base, new, key = original(self.row, lang), self.vars[lang].get(), (lang, self.row[1])
        if check(base, new) is None:            # sinon la dernière version valable reste
            if new == base:
                self.changes.pop(key, None)
            else:
                self.changes[key] = new
            iid = str(BASE.index(self.row))
            if self.tree.exists(iid):
                self.tree.item(iid, values=self.values(self.row), tags=("changed",) if self.touched(self.row) else ())
        self.note(lang)
        self.status()

    def reset(self, lang):
        if self.row:
            self.vars[lang].set(original(self.row, lang))

    # -------------------------------------------------------------- fichier
    def dirty(self):
        return dump(self.changes, self.other) != self.saved

    def invalid(self):
        return [n for l, n in LANGS if self.row and check(original(self.row, l), self.vars[l].get())]

    def may_leave(self):
        if not self.dirty() and not self.invalid():
            return True
        answer = messagebox.askyesnocancel("Textes de Mivuu", "Enregistrer les modifications ?")
        return self.save() if answer else answer is False

    def choose(self):
        if not self.may_leave():
            return
        root = filedialog.askdirectory(title="Carte SD, ou dossier 3ds/Mivuu")
        if not root:
            return
        folder = mivuu_folder(root)
        if folder:
            self.open(folder)
            self.refresh()
        else:
            messagebox.showerror("Textes de Mivuu", "Mivuu.3dsx est introuvable ici.\nChoisis la carte SD ou son dossier 3ds/Mivuu.")

    def open(self, folder):
        path, text = os.path.join(folder, "lang.txt"), ""
        if os.path.exists(path):
            try:
                with open(path, encoding="utf-8") as f:
                    text = f.read()
            except (OSError, UnicodeDecodeError) as e:
                messagebox.showerror("Textes de Mivuu", "Impossible de lire lang.txt :\n%s" % e)
                return
        self.path = path
        self.changes, self.other = parse(text)
        self.saved = dump(self.changes, self.other)
        self.row = None

    def save(self):
        bad = self.invalid()
        if bad:
            messagebox.showerror("Textes de Mivuu", "Corrige d'abord le texte en rouge (%s)." % ", ".join(bad))
            return False
        path = self.path
        if not path:
            path = filedialog.asksaveasfilename(title="Enregistrer dans 3ds/Mivuu", initialfile="lang.txt", defaultextension=".txt")
            if not path:
                return False
        text = dump(self.changes, self.other)
        try:
            save_file(path, text)
        except OSError as e:
            messagebox.showerror("Textes de Mivuu", "Enregistrement impossible :\n%s" % e)
            return False
        self.path, self.saved = path, text
        self.status()
        self.count.configure(text="Enregistré. Relance Mivuu pour voir le résultat.")
        return True

    def close(self):
        if self.may_leave():
            self.root.destroy()


# ------------------------------------------------------------------ textes et police, générés par tools/generer.py
BASE = [  # partie, allemand (sert de clé), anglais, français, espagnol, japonais
    ('Général', '"Link kopieren" und hier einfügen.', 'choose "Copy Link" and paste it here.', '« Copier le lien » et colle-le ici.', '"Copiar enlace" y pégalo aquí.', '「リンクをコピー」してここに貼り付け。'),
    ('Général', '%d Punkte%s', '%d points%s', '%d points%s', '%d puntos%s', '%dポイント%s'),
    ('Général', '%d Spiele', '%d games', '%d jeux', '%d juegos', '%d本'),
    ('Carduu / Pulsuu', '%d spielen gerade', '%d playing now', '%d en train de jouer', '%d jugando ahora', '%d人がプレイ中'),
    ('Général', '%d von %d Erfolgen', '%d of %d achievements', '%d succès sur %d', '%d de %d logros', '実績 %d / %d'),
    ('Général', '%d von %d Erfolgen, %d von %d Punkten', '%d of %d achievements, %d of %d points', '%d succès sur %d, %d points sur %d', '%d de %d logros, %d de %d puntos', '実績 %d / %d、%d / %dポイント'),
    ('Général', '%d von %d Teilen, %d Punkte', '%d of %d parts, %d points', '%d éléments sur %d, %d points', '%d de %d partes, %d puntos', '%d / %dパーツ、%dポイント'),
    ('Général', '%lu mal', '%lu times', '%lu fois', '%lu veces', '%lu回'),
    ('Musique', '%s%s%d Songs', '%s%s%d songs', '%s%s%d titres', '%s%s%d canciones', '%s%s%d曲'),
    ('Musique', '%s%s1 Song', '%s%s1 song', '%s%s1 titre', '%s%s1 canción', '%s%s1曲'),
    ('Carduu / Pulsuu', '%u Erfolge', '%u achievements', '%u succès', '%u logros', '実績 %u個'),
    ('Général', '%u Min.', '%u min', '%u min', '%u min', '%u分'),
    ('Général', '%u Std. %u Min.', '%u h %u min', '%u h %u min', '%u h %u min', '%u時間%u分'),
    ('Carduu / Pulsuu', '%u Std. gespielt', '%u h played', '%u h de jeu', '%u h jugadas', 'プレイ時間 %u時間'),
    ('Général', '(Bild oder Datei)', '(picture or file)', '(image ou fichier)', '(imagen o archivo)', '（画像またはファイル）'),
    ('Général', ', lädt', ', charging', ', en charge', ', cargando', '、充電中'),
    ('Général', ', verpassbar', ', missable', ', manquable', ', se puede perder', '、取り逃し注意'),
    ('Général', '1 Spiel', '1 game', '1 jeu', '1 juego', '1本'),
    ('Général', '1 Treffer', '1 result', '1 résultat', '1 resultado', '1件'),
    ('Carduu / Pulsuu', '1 spielt gerade', '1 playing now', '1 en train de jouer', '1 jugando ahora', '1人がプレイ中'),
    ('Général', '3DS neu starten', 'Restart the 3DS', 'Redémarrer la 3DS', 'Reiniciar la 3DS', '3DSを再起動'),
    ('Général', 'API-Key von SteamGridDB', 'API key from SteamGridDB', 'Clé API de SteamGridDB', 'Clave API de SteamGridDB', 'SteamGridDBのAPIキー'),
    ('Général', 'API-Key von steamgriddb.com', 'API key from steamgriddb.com', 'Clé API de steamgriddb.com', 'Clave API de steamgriddb.com', 'steamgriddb.comのAPIキー'),
    ('Général', 'API-Key wird nicht akzeptiert', 'API key not accepted', 'Clé API refusée', 'Clave API rechazada', 'APIキーが正しくありません'),
    ('Général', 'Abbrechen', 'Cancel', 'Annuler', 'Cancelar', 'キャンセル'),
    ('Général', 'Abgebrochen', 'Cancelled', 'Annulé', 'Cancelado', 'キャンセルしました'),
    ('Général', 'Abgemeldet', 'Signed out', 'Déconnecté', 'Sesión cerrada', 'ログアウトしました'),
    ('Général', 'Akku', 'Battery', 'Batterie', 'Batería', 'バッテリー'),
    ('Général', 'Aktiv', 'Active', 'Actif', 'Activo', '有効'),
    ('Général', 'Aktiv ab dem nächsten Neustart.', 'Active after the next restart.', 'Actif après le prochain redémarrage.', 'Activo tras el próximo reinicio.', '次の再起動から有効になります。'),
    ('Général', 'Aktualisieren', 'Refresh', 'Actualiser', 'Actualizar', '更新'),
    ('Musique', 'Alben werden gelesen ... %d', 'Reading albums ... %d', 'Lecture des albums ... %d', 'Leyendo álbumes ... %d', 'アルバムを読み込み中 ... %d'),
    ('Général', 'Alle Bilder holen', 'Get all images', 'Récupérer toutes les images', 'Obtener todas las imágenes', 'すべての画像を取得'),
    ('Notuu', 'Alle Plätze sind voll, lösch erst eine Notiz', 'All slots are full, delete a note first', "Tout est plein, supprime d'abord une note", 'Todo lleno, borra antes una nota', 'いっぱいです。先にメモを消してください'),
    ('Général', 'Alles bereit!', 'All set!', 'Tout est prêt !', '¡Todo listo!', '準備完了！'),
    ('Général', 'Alles wie vorher', 'Everything as before', 'Tout redevient comme avant', 'Todo como antes', '元どおりになりました'),
    ('Général', 'Am PC oder Handy einfügen', 'Paste on a PC or phone', 'Coller depuis un PC ou téléphone', 'Pegar desde un PC o móvil', 'PCやスマホから貼り付け'),
    ('Général', 'Am PC oder Handy: discord.com/activate', 'On a PC or phone: discord.com/activate', 'Sur PC ou téléphone : discord.com/activate', 'En PC o móvil: discord.com/activate', 'PCやスマホで: discord.com/activate'),
    ('Général', 'Am einfachsten, gleiches WLAN nötig', 'Easiest, needs the same Wi-Fi', 'Le plus simple, même Wi-Fi requis', 'Lo más fácil, requiere el mismo Wi-Fi', '一番簡単。同じWi-Fiが必要です'),
    ('Général', 'Am öftesten gestartet', 'Most launched', 'Le plus souvent lancé', 'Más iniciado', '起動回数が最多'),
    ('Général', 'An', 'On', 'Activé', 'Activado', 'オン'),
    ('Général', 'An ab dem nächsten Neustart', 'On after the next restart', 'Actif au prochain redémarrage', 'Activo tras el próximo reinicio', '次の再起動から有効'),
    ('Général', 'Andere Module in /luma: siehe README', 'Other modules in /luma: see README', 'Autres modules dans /luma : voir README', 'Otros módulos en /luma: ver README', '/lumaに他のモジュール: README参照'),
    ('Général', 'Andere sehen Mii, Name, Land, 3 Spiele,', 'Others see your Mii, name, country, 3 games,', 'Les autres voient Mii, nom, pays, 3 jeux,', 'Los demás ven tu Mii, nombre, país,', 'Mii、名前、国、遊んだソフト3本、'),
    ('Général', 'Anderer Kanal', 'Other channel', 'Autre salon', 'Otro canal', '別のチャンネル'),
    ('Général', 'Anderes Mii aussuchen', 'Pick another Mii', 'Choisir un autre Mii', 'Elegir otro Mii', '別のMiiを選ぶ'),
    ('Général', 'Anderes Spiel', 'Other game', 'Autre jeu', 'Otro juego', '別のソフト'),
    ('Général', 'Anderes Spiel (%d/%d)', 'Other game (%d/%d)', 'Autre jeu (%d/%d)', 'Otro juego (%d/%d)', '別のソフト（%d/%d）'),
    ('Général', 'Angemeldet!', 'Signed in!', 'Connecté !', '¡Sesión iniciada!', 'ログインしました！'),
    ('Général', 'Animation gespeichert!', 'Animation saved!', 'Animation enregistrée !', '¡Animación guardada!', 'アニメを保存しました！'),
    ('Général', 'Animiert', 'Animated', 'Animées', 'Animadas', 'アニメ'),
    ('Général', 'Anleitung in der README', 'Instructions in the README', 'Instructions dans le README', 'Instrucciones en el README', '手順はREADMEにあります'),
    ('Général', 'Anmelden', 'Sign in', 'Connexion', 'Iniciar sesión', 'ログイン'),
    ('Discord', 'Anmeldung abgelehnt', 'Sign-in was declined', 'Connexion refusée', 'Inicio de sesión rechazado', 'ログインが拒否されました'),
    ('Notuu', 'Anpinnen', 'Pin to HOME', 'Épingler', 'Fijar', 'ピン留め'),
    ('Général', 'Antippen zum Aktualisieren', 'Tap to update', 'Toucher pour mettre à jour', 'Toca para actualizar', 'タップして更新'),
    ('Général', 'Antippen zum Einschalten', 'Tap to turn on', 'Toucher pour activer', 'Toca para activar', 'タップしてオンにする'),
    ('Général', 'Antippen zum Umschalten', 'Tap to switch', 'Toucher pour basculer', 'Toca para cambiar', 'タップして切り替え'),
    ('Général', 'Antippen zum Ändern', 'Tap to change', 'Toucher pour modifier', 'Toca para modificar', 'タップして変更'),
    ('Général', 'April', 'April', 'Avril', 'Abril', '4月'),
    ('Carduu / Pulsuu', 'Argentinien', 'Argentina', 'Argentine', 'Argentina', 'アルゼンチン'),
    ('Notuu', 'Auf die Karte', 'Use this one', 'Utiliser', 'Usar esta', 'カードにのせる'),
    ('Général', 'August', 'August', 'Août', 'Agosto', '8月'),
    ('Général', 'Aus', 'Off', 'Désactivé', 'Desactivado', 'オフ'),
    ('Général', 'Aus dem Ordner nehmen', 'Take out of folder', 'Sortir du dossier', 'Sacar de la carpeta', 'フォルダから出す'),
    ('Général', 'Aus der Freundesliste', 'From the Friend List', "Depuis la liste d'amis", 'De la lista de amigos', 'フレンドリストから選ぶ'),
    ('Général', 'Aus, antippen zum Einschalten', 'Off, tap to turn on', 'Désactivé, toucher pour activer', 'Desactivado, toca para activar', 'オフ。タップしてオンにする'),
    ('Carduu / Pulsuu', 'Ausgeschaltet', 'Switched off', 'Désactivé', 'Desactivado', 'オフ'),
    ('Général', 'Ausschalten', 'Turn off', 'Désactiver', 'Desactivar', 'オフにする'),
    ('Général', 'Aussehen', 'Look', 'Apparence', 'Aspecto', '外観'),
    ('Carduu / Pulsuu', 'Aussuchen', 'Pick', 'Choisir', 'Elegir', '選ぶ'),
    ('Carduu / Pulsuu', 'Australien', 'Australia', 'Australie', 'Australia', 'オーストラリア'),
    ('Général', 'Auswählen', 'Select', 'Choisir', 'Elegir', '決定'),
    ('Général', 'Autostart', 'Autostart', 'Démarrage auto', 'Inicio automático', '自動起動'),
    ('Général', 'Autostart ausschalten', 'Turn autostart off', 'Désactiver le démarrage auto', 'Desactivar inicio automático', '自動起動をオフにする'),
    ('Général', 'Autostart und HOME-Taste', 'Autostart and HOME Button', 'Démarrage auto et bouton HOME', 'Inicio automático y botón HOME', '自動起動とHOMEボタン'),
    ('Notuu', 'Bearbeiten', 'Edit', 'Modifier', 'Editar', '編集'),
    ('Général', 'Bei Discord anmelden', 'Sign in to Discord', 'Se connecter à Discord', 'Iniciar sesión en Discord', 'Discordにログイン'),
    ('Carduu / Pulsuu', 'Belgien', 'Belgium', 'Belgique', 'Bélgica', 'ベルギー'),
    ('Général', 'Bild', 'Picture', 'Image', 'Imagen', '画像'),
    ('Général', 'Bild auswählen', 'Choose picture', 'Choisir une image', 'Elegir imagen', '画像を選ぶ'),
    ('Général', 'Bild von SteamGridDB', 'Image from SteamGridDB', 'Image de SteamGridDB', 'Imagen de SteamGridDB', 'SteamGridDBの画像'),
    ('Général', 'Bild zu einem Spiel von SteamGridDB', 'Image for a game from SteamGridDB', "Image d'un jeu depuis SteamGridDB", 'Imagen de un juego de SteamGridDB', 'SteamGridDBのゲーム画像'),
    ('Général', 'Bilder zurücksetzen', 'Reset images', 'Réinitialiser les images', 'Restablecer imágenes', '画像をリセット'),
    ('Discord', 'Bitte neu bei Discord anmelden', 'Please sign in to Discord again', 'Reconnecte-toi à Discord', 'Vuelve a iniciar sesión en Discord', 'Discordにもう一度ログインしてください'),
    ('Général', 'Bitte nicht ausschalten', 'Please do not turn off', 'Ne pas éteindre', 'No apagues la consola', '電源を切らないでください'),
    ('Général', 'Blatt', 'Leaf', 'Feuille', 'Hoja', '葉っぱ'),
    ('Général', 'Blitz', 'Lightning', 'Éclair', 'Rayo', 'かみなり'),
    ('Général', 'Bot-Token der App', 'Bot token of the app', "Token du bot de l'application", 'Token del bot de la app', 'アプリのBotトークン'),
    ('Carduu / Pulsuu', 'Brasilien', 'Brazil', 'Brésil', 'Brasil', 'ブラジル'),
    ('Général', 'Braucht Luma3DS 13.5 oder neuer', 'Needs Luma3DS 13.5 or newer', 'Nécessite Luma3DS 13.5 ou plus récent', 'Requiere Luma3DS 13.5 o posterior', 'Luma3DS 13.5以降が必要です'),
    ('Carduu / Pulsuu', 'Bulgarien', 'Bulgaria', 'Bulgarie', 'Bulgaria', 'ブルガリア'),
    ('Carduu / Pulsuu', 'Carduu  ·  %d Karten', 'Carduu  ·  %d cards', 'Carduu  ·  %d cartes', 'Carduu  ·  %d cartas', 'Carduu  ·  %d枚'),
    ('Carduu / Pulsuu', 'Carduu  ·  1 Karte', 'Carduu  ·  1 card', 'Carduu  ·  1 carte', 'Carduu  ·  1 carta', 'Carduu  ·  1枚'),
    ('Général', 'Carduu und Pulsuu', 'Carduu and Pulsuu', 'Carduu et Pulsuu', 'Carduu y Pulsuu', 'CarduuとPulsuu'),
    ('Général', 'Carduu und Pulsuu starten', 'Start Carduu and Pulsuu', 'Démarrer Carduu et Pulsuu', 'Iniciar Carduu y Pulsuu', 'CarduuとPulsuuを始める'),
    ('Général', 'Chatte mit deinem eigenen Konto.', 'Chat with your own account.', 'Discute avec ton propre compte.', 'Chatea con tu propia cuenta.', '自分のアカウントでチャットできます。'),
    ('Carduu / Pulsuu', 'Chile', 'Chile', 'Chili', 'Chile', 'チリ'),
    ('Carduu / Pulsuu', 'China', 'China', 'Chine', 'China', '中国'),
    ('Général', 'Client ID der App', 'Client ID of the app', "Client ID de l'application", 'Client ID de la app', 'アプリのClient ID'),
    ('Général', 'Client ID, Secret und Bot-Token fehlen noch', 'Client ID, secret and bot token are still missing', 'Client ID, secret ou token manquant', 'Falta client ID, secret o token', 'Client ID、Secret、トークンが未設定'),
    ('Général', 'Client Secret der App', 'Client secret of the app', "Client secret de l'application", 'Client secret de la app', 'アプリのClient Secret'),
    ('Général', 'Controller', 'Controller', 'Manette', 'Mando', 'コントローラー'),
    ('Carduu / Pulsuu', 'Costa Rica', 'Costa Rica', 'Costa Rica', 'Costa Rica', 'コスタリカ'),
    ('Général', 'Cover', 'Cover', 'Jaquettes', 'Carátula', 'カバー'),
    ('Général', 'Cover ändern', 'Change cover', 'Changer la jaquette', 'Cambiar carátula', 'カバーを変更'),
    ('Général', 'Cover, Hintergründe und Logos', 'Covers, backgrounds and logos', 'Jaquettes, fonds et logos', 'Carátulas, fondos y logos', 'カバー、背景、ロゴ'),
    ('Général', 'Cover, Ordner und Einstellungen bleiben.', 'Covers, folders and settings stay.', 'Jaquettes, dossiers et réglages restent.', 'Carátulas, carpetas y ajustes se quedan.', 'カバー、フォルダ、設定は残ります。'),
    ('Général', 'Dafür gibt es keine Bilder', 'There are no images for this', 'Aucune image pour cela', 'No hay imágenes para esto', '画像がありません'),
    ('Général', 'Danach ist alles aktiv', 'Then everything is active', 'Ensuite, tout sera actif', 'Después todo estará activo', 'そのあとすべて有効になります'),
    ('Général', 'Danach startet Mivuu neu', 'Mivuu restarts afterwards', 'Mivuu redémarre ensuite', 'Mivuu se reinicia después', 'そのあとMivuuが再起動します'),
    ('Général', 'Dann starten Spiele sofort wieder', 'Then games will launch again', 'Les jeux se lanceront à nouveau', 'Los juegos volverán a arrancar', 'ソフトがまた起動できます'),
    ('Général', 'Dark Mode', 'Dark Mode', 'Mode sombre', 'Modo oscuro', 'ダークモード'),
    ('Général', 'Dark Mode ist an', 'Dark Mode is on', 'Le mode sombre est activé', 'Modo oscuro activado', 'ダークモード: オン'),
    ('Général', 'Das Bild ist nicht animiert oder defekt', 'This image is not animated or is broken', 'Image non animée ou endommagée', 'La imagen no es animada o está dañada', '動かない画像か、壊れています'),
    ('Général', 'Das Bild ist zu groß für den 3DS', 'This image is too big for the 3DS', 'Image trop grande pour la 3DS', 'Imagen demasiado grande para la 3DS', '画像が3DSには大きすぎます'),
    ('Général', 'Das Bild kommt von Pretendo oder Nintendo.', 'The image comes from Pretendo or Nintendo.', "L'image vient de Pretendo ou Nintendo.", 'La imagen viene de Pretendo o Nintendo.', 'Pretendoまたは任天堂の画像です。'),
    ('Général', 'Das Mii konnte nicht gelesen werden', 'Could not read this Mii', 'Impossible de lire ce Mii', 'No se pudo leer este Mii', 'Miiを読み込めませんでした'),
    ('Discord', 'Das erlaubt Discord hier nicht', 'Discord does not allow this here', "Discord ne l'autorise pas ici", 'Discord no lo permite aquí', 'Discordで許可されていません'),
    ('Général', 'Das hat nicht geklappt, WLAN an?', 'That did not work, is Wi-Fi on?', 'Échec, le Wi-Fi est-il activé ?', 'No ha funcionado, ¿hay Wi-Fi?', '失敗しました。Wi-Fiはオンですか？'),
    ('Général', 'Das ist keine gültige Kanal-ID', 'That is not a valid channel ID', 'ID de salon non valide', 'Ese ID de canal no es válido', '正しいチャンネルIDではありません'),
    ('Général', 'Datei ist zu groß', 'File is too big', 'Fichier trop volumineux', 'Archivo demasiado grande', 'ファイルが大きすぎます'),
    ('Général', 'Dauert zwei Minuten', 'Takes two minutes', 'Prend deux minutes', 'Tarda dos minutos', '2分ほどかかります'),
    ('Général', 'Defekt', 'Broken', 'Illisible', 'Dañada', '破損'),
    ('Général', 'Dein %d', 'Your %d', 'Ton année %d', 'Tu %d', '%d年のまとめ'),
    ('Général', 'Dein Luma3DS ist zu alt', 'Your Luma3DS is too old', 'Ton Luma3DS est trop ancien', 'Tu Luma3DS es demasiado antiguo', 'Luma3DSが古すぎます'),
    ('Général', 'Dein Mii', 'Your Mii', 'Ton Mii', 'Tu Mii', 'あなたのMii'),
    ('Général', 'Deine Freunde und eigene Einträge', 'Your friends and your own entries', 'Tes amis et tes propres entrées', 'Tus amigos y tus propias entradas', 'フレンドと自分で追加した人'),
    ('Carduu / Pulsuu', 'Deine Karte', 'Your card', 'Ta carte', 'Tu carta', '自分のカード'),
    ('Carduu / Pulsuu', 'Deine Karte ist gelöscht', 'Your card is deleted', 'Ta carte est supprimée', 'Tu carta se ha borrado', 'カードを削除しました'),
    ('Général', 'Deine Karte wird gelöscht ...', 'Deleting your card ...', 'Suppression de ta carte ...', 'Borrando tu carta ...', 'カードを削除中 ...'),
    ('Carduu / Pulsuu', 'Deine Notiz ist auf der Karte', 'Your note is on the card', 'Ta note est sur la carte', 'Tu nota está en la carta', 'メモをカードにのせました'),
    ('Général', 'Deine Reihenfolge ist zurück', 'Your order is back', 'Ton ordre est rétabli', 'Tu orden ha vuelto', '自分の並び順に戻しました'),
    ('Général', 'Deine alte Karte wird noch gelöscht', 'Your old card is still being deleted', 'Ancienne carte en cours de suppression', 'Aún se está borrando tu carta antigua', '前のカードを削除中です'),
    ('Général', 'Der 3DS gibt den Spielverlauf nicht her', 'The 3DS will not share the play history', "La 3DS ne donne pas l'historique de jeu", 'La 3DS no comparte el historial de juego', 'プレイ履歴を取得できません'),
    ('Général', 'Der 3DS startet jetzt neu.', 'The 3DS will now restart.', 'La 3DS va redémarrer.', 'La 3DS se reiniciará ahora.', '3DSを再起動します。'),
    ('Général', 'Der Autostart braucht Luma3DS 13.5,', 'Autostart needs Luma3DS 13.5,', 'Le démarrage auto exige Luma3DS 13.5,', 'El inicio automático pide Luma3DS 13.5,', '自動起動にはLuma3DS 13.5が必要です。'),
    ('Discord', 'Der Code ist abgelaufen', 'The code has expired', 'Le code a expiré', 'El código ha caducado', 'コードの期限が切れました'),
    ('Général', 'Der Ordner ist leer', 'This folder is empty', 'Le dossier est vide', 'La carpeta está vacía', 'フォルダは空です'),
    ('Carduu / Pulsuu', 'Deutschland', 'Germany', 'Allemagne', 'Alemania', 'ドイツ'),
    ('Général', 'Dezember', 'December', 'Décembre', 'Diciembre', '12月'),
    ('Général', 'Diamant', 'Diamond', 'Diamant', 'Diamante', 'ダイヤ'),
    ('Général', 'Die Datei kam beschädigt an', 'The file arrived damaged', 'Le fichier reçu est endommagé', 'El archivo llegó dañado', 'ファイルが壊れています'),
    ('Musique', 'Die Musik lässt sich nicht abspielen', "This music can't be played", 'Impossible de lire cette musique', 'No se puede reproducir esta música', 'この曲は再生できません'),
    ('Carduu / Pulsuu', 'Die Notiz lädt gerade nicht', "The note can't be loaded right now", 'Impossible de charger la note', 'Ahora no se puede cargar la nota', 'メモを読み込めません'),
    ('Général', 'Die Spielkarte fehlt', 'The game card is missing', 'La carte de jeu est absente', 'Falta la tarjeta de juego', 'ゲームカードがありません'),
    ('Carduu / Pulsuu', 'Die Zeichnung ist dafür zu voll', 'That drawing has too much detail', 'Ce dessin est trop détaillé', 'Ese dibujo tiene demasiado detalle', '絵が細かすぎます'),
    ('Notuu', 'Die Zeichnung lässt sich nicht öffnen', "This drawing can't be opened", "Impossible d'ouvrir ce dessin", 'No se puede abrir este dibujo', 'この絵は開けません'),
    ('Général', 'Dienstag', 'Tuesday', 'Mardi', 'Martes', '火曜日'),
    ('Musique', 'Diese Dateien kann Mivuu nicht abspielen', "Mivuu can't play these files", 'Mivuu ne peut pas lire ces fichiers', 'Mivuu no puede reproducir estos archivos', 'Mivuuで再生できないファイルです'),
    ('Général', 'Diese Freunde bitte im Original löschen', 'Please delete these friends in the original app', "Supprime ces amis dans l'app d'origine", 'Borra estos amigos en la app original', '元のアプリで削除してください'),
    ('Carduu / Pulsuu', 'Dieser Name geht leider nicht', "That name isn't allowed", "Ce nom n'est pas autorisé", 'Ese nombre no está permitido', 'この名前は使えません'),
    ('Discord', 'Discord antwortet nicht', 'Discord is not responding', 'Discord ne répond pas', 'Discord no responde', 'Discordが応答しません'),
    ('Discord', 'Discord nimmt die App-Daten nicht an', 'Discord rejects the app details', "Discord refuse les données de l'application", 'Discord rechaza los datos de la app', 'アプリ情報が拒否されました'),
    ('Général', 'Discord-Kanal', 'Discord channel', 'Salon Discord', 'Canal de Discord', 'Discordチャンネル'),
    ('Général', 'Discord-Kanäle', 'Discord channels', 'Salons Discord', 'Canales de Discord', 'Discordチャンネル'),
    ('Discord', 'Discord-Limit erreicht, später weiter', 'Discord limit reached, try later', 'Limite Discord atteinte, réessaie plus tard', 'Límite de Discord, prueba más tarde', 'Discordの制限中、後でどうぞ'),
    ('Général', 'Donnerstag', 'Thursday', 'Jeudi', 'Jueves', '木曜日'),
    ('Général', 'Dort diesen Code eingeben.', 'Enter this code there.', 'Saisis-y ce code.', 'Introduce allí este código.', 'このコードを入力してください。'),
    ('Général', 'Downloads, neue Spiele, eigene News', 'Downloads, new games, your own news', 'Téléchargements, nouveaux jeux, tes infos', 'Descargas, juegos nuevos, tus noticias', 'ダウンロード、新しいソフト、お知らせ'),
    ('Général', 'Du bist auf den Nintendo-Servern', 'You are on the Nintendo servers', 'Tu es sur les serveurs Nintendo', 'Estás en los servidores de Nintendo', '任天堂のサーバーに接続中です'),
    ('Général', 'Du bist auf den Pretendo-Servern', 'You are on the Pretendo servers', 'Tu es sur les serveurs Pretendo', 'Estás en los servidores de Pretendo', 'Pretendoのサーバーに接続中です'),
    ('Général', 'Du brauchst dort "Kanäle verwalten".', 'You need "Manage Channels" there.', 'Il te faut « Gérer les salons ».', 'Necesitas "Gestionar canales".', '「チャンネルの管理」の権限が必要です。'),
    ('Général', 'Du hast Mivuu %s. Größe: %.1f MB', 'You have Mivuu %s. Size: %.1f MB', 'Tu as Mivuu %s. Taille : %.1f Mo', 'Tienes Mivuu %s. Tamaño: %.1f MB', '現在: Mivuu %s\u3000サイズ: %.1f MB'),
    ('Général', 'Du hast die neueste Version.', 'You have the latest version.', 'Tu as la dernière version.', 'Tienes la última versión.', '最新バージョンです。'),
    ('Général', 'Du kannst es jederzeit ändern.', 'You can change it at any time.', 'Modifiable à tout moment.', 'Puedes cambiarlo cuando quieras.', 'いつでも変更できます。'),
    ('Général', 'Du schreibst als %s', 'Writing as %s', 'Tu écris en tant que %s', 'Escribes como %s', '%s として投稿'),
    ('Général', 'Dunkel, gut für abends', 'Dark, nice for evenings', 'Sombre, idéal le soir', 'Oscuro, ideal para la noche', '暗め。夜にぴったり'),
    ('Carduu / Pulsuu', 'Dänemark', 'Denmark', 'Danemark', 'Dinamarca', 'デンマーク'),
    ('Carduu / Pulsuu', 'Ecuador', 'Ecuador', 'Équateur', 'Ecuador', 'エクアドル'),
    ('Musique', 'Eigene Alben: Ordner nach 3ds/Mivuu/music', 'Your albums: folders in 3ds/Mivuu/music', 'Tes albums : dossiers dans 3ds/Mivuu/music', 'Tus álbumes: carpetas en 3ds/Mivuu/music', '3ds/Mivuu/musicにフォルダを追加'),
    ('Général', 'Eigene Firmware in /luma: siehe README', 'Custom firmware in /luma: see README', 'Firmware perso dans /luma : voir README', 'Firmware propio en /luma: ver README', '/lumaに独自ファーム: README参照'),
    ('Général', 'Eigene News', 'Your news', 'Tes infos', 'Tus noticias', '自分のお知らせ'),
    ('Général', 'Eigenes Bild', 'Your own image', 'Image perso', 'Imagen propia', '自分の画像'),
    ('Général', 'Eigenes Bild (avatar.png)', 'Your own image (avatar.png)', 'Image perso (avatar.png)', 'Imagen propia (avatar.png)', '自分の画像（avatar.png）'),
    ('Général', 'Einen Moment noch ...', 'One moment ...', 'Encore un instant ...', 'Un momento ...', '少々お待ちください ...'),
    ('Musique', 'Eingebaute Musik', 'Built-in music', 'Musique intégrée', 'Música integrada', '内蔵の音楽'),
    ('Général', 'Eingeschaltet!', 'Turned on!', 'Activé !', '¡Activado!', 'オンにしました！'),
    ('Général', 'Einmal nötig: eine App bei Discord anlegen.', 'Needed once: create an app on Discord.', 'À faire une fois : créer une app Discord.', 'Solo una vez: crea una app en Discord.', '初回のみ: Discordでアプリを作成。'),
    ('Général', 'Einrichtung nochmal starten', 'Run setup again', 'Relancer la configuration', 'Repetir la configuración', '初期設定をやり直す'),
    ('Général', 'Einschalten', 'Turn on', 'Activer', 'Activar', 'オンにする'),
    ('Carduu / Pulsuu', 'Einstellen', 'Settings', 'Réglages', 'Ajustes', '設定'),
    ('Général', 'Einstellungen', 'Settings', 'Réglages', 'Ajustes', '設定'),
    ('Musique', 'Einzelne Songs', 'Single songs', 'Titres seuls', 'Canciones sueltas', '曲のみ'),
    ('Général', 'Entfernen', 'Remove', 'Retirer', 'Quitar', 'はずす'),
    ('Général', 'Erfolge', 'Achievements', 'Succès', 'Logros', '実績'),
    ('Général', 'Erfolge ansehen', 'View achievements', 'Voir les succès', 'Ver logros', '実績を見る'),
    ('Général', 'Erfolge in Spielen', 'Achievements in games', 'Succès dans les jeux', 'Logros en los juegos', 'ゲーム内の実績'),
    ('Général', 'Erst "3DS Achievements" installieren, siehe README', 'Install "3DS Achievements" first, see README', 'Installe 3DS Achievements, voir README', 'Instala 3DS Achievements, ver README', '先に3DS Achievementsを入れてください'),
    ('Carduu / Pulsuu', 'Estland', 'Estonia', 'Estonie', 'Estonia', 'エストニア'),
    ('Général', 'Farben oder ein Bild zu einem Spiel', 'Colors or an image for a game', "Couleurs ou image d'un jeu", 'Colores o la imagen de un juego', '色またはゲームの画像'),
    ('Général', 'Februar', 'February', 'Février', 'Febrero', '2月'),
    ('Général', 'Fehlt', 'Missing', 'Manquante', 'Falta', 'なし'),
    ('Général', 'Fertig', 'Done', 'Terminé', 'Listo', '完了'),
    ('Général', 'Fertig!', 'Done!', 'Terminé !', '¡Listo!', '完了！'),
    ('Général', 'Fertig: %d Bilder geladen', 'Done: %d images loaded', 'Terminé : %d images chargées', 'Listo: %d imágenes cargadas', '完了: 画像 %d枚'),
    ('Carduu / Pulsuu', 'Finnland', 'Finland', 'Finlande', 'Finlandia', 'フィンランド'),
    ('Général', 'Flamme', 'Flame', 'Flamme', 'Llama', 'ほのお'),
    ('Carduu / Pulsuu', 'Frankreich', 'France', 'France', 'Francia', 'フランス'),
    ('Général', 'Freigeschaltet, %d Punkte', 'Unlocked, %d points', 'Débloqué, %d points', 'Desbloqueado, %d puntos', '解除済み、%dポイント'),
    ('Général', 'Freitag', 'Friday', 'Vendredi', 'Viernes', '金曜日'),
    ('Amis', 'Freund', 'Friend', 'Ami', 'Amigo', 'フレンド'),
    ('Général', 'Freunde', 'Friends', 'Amis', 'Amigos', 'フレンド'),
    ('Général', 'Freunde auf Pretendo und eigene Einträge', 'Friends on Pretendo and your own entries', 'Amis sur Pretendo et tes propres entrées', 'Amigos en Pretendo y tus propias entradas', 'Pretendoのフレンドと追加した人'),
    ('Général', 'Freunde bei Nintendo und eigene Einträge', 'Friends on Nintendo and your own entries', 'Amis sur Nintendo et tes propres entrées', 'Amigos en Nintendo y tus propias entradas', '任天堂のフレンドと追加した人'),
    ('Accueil', 'Freundesliste', 'Friend List', "Liste d'amis", 'Lista de amigos', 'フレンドリスト'),
    ('Général', 'Für Cover, Hintergründe, Logos und Themes.', 'For covers, backgrounds, logos and themes.', 'Pour jaquettes, fonds, logos et thèmes.', 'Para carátulas, fondos, logos y temas.', 'カバー、背景、ロゴ、テーマに使います。'),
    ('Notuu', 'Für deine Karte', 'For your card', 'Pour ta carte', 'Para tu carta', 'カード用'),
    ('Général', 'Geht auch mit SELECT', 'Also works with SELECT', 'Marche aussi avec SELECT', 'También con SELECT', 'SELECTでもできます'),
    ('Général', 'Geht hier nicht', 'Not available here', 'Indisponible ici', 'No disponible aquí', 'ここでは使えません'),
    ('Général', 'Geht später in den Einstellungen', 'You can do this later in Settings', 'Possible plus tard dans les réglages', 'Puedes hacerlo luego en Ajustes', 'あとで設定からできます'),
    ('Général', 'Gelöschtes Spiel', 'Deleted game', 'Jeu supprimé', 'Juego borrado', '削除されたソフト'),
    ('Carduu / Pulsuu', 'Gemeldet und entfernt', 'Reported and removed', 'Signalé et retiré', 'Denunciada y quitada', '報告して削除しました'),
    ('Juxt', 'Gerade keine Posts', 'No posts right now', "Aucun post pour l'instant", 'No hay posts ahora mismo', '今は投稿がありません'),
    ('Carduu / Pulsuu', 'Gerade spielt niemand', 'Nobody is playing right now', 'Personne ne joue', 'Nadie juega ahora', '誰も遊んでいません'),
    ('Général', 'Gespeichert', 'Saved', 'Enregistrée', 'Guardado', '保存しました'),
    ('Général', 'Gespeichert!', 'Saved!', 'Enregistré !', '¡Guardado!', '保存しました！'),
    ('Carduu / Pulsuu', 'Getroffen am %s', 'Met on %s', 'Rencontré le %s', 'Encontrado el %s', '%s に出会いました'),
    ('Général', 'GitHub antwortet gerade nicht', 'GitHub is not responding right now', "GitHub ne répond pas pour l'instant", 'GitHub no responde ahora mismo', 'GitHubが応答しません'),
    ('Général', 'Gleich nochmal versuchen', 'Try again in a moment', 'Réessaie dans un instant', 'Prueba de nuevo en un momento', '少し待ってからもう一度'),
    ('Carduu / Pulsuu', 'Griechenland', 'Greece', 'Grèce', 'Grecia', 'ギリシャ'),
    ('Carduu / Pulsuu', 'Großbritannien', 'United Kingdom', 'Royaume-Uni', 'Reino Unido', 'イギリス'),
    ('Général', 'HOME im Spiel startet neu und führt hierher.', 'HOME in a game restarts and leads here.', 'HOME en jeu redémarre et ramène ici.', 'HOME en un juego reinicia y vuelve aquí.', 'HOMEで再起動して、ここに戻ります。'),
    ('Général', 'Hallo', 'Hello', 'Bonjour', 'Hola', 'こんにちは'),
    ('Général', 'Hallo!', 'Hello!', 'Bonjour !', '¡Hola!', 'こんにちは！'),
    ('Général', 'Hat nicht geklappt', 'That did not work', 'Échec', 'No ha funcionado', 'うまくいきませんでした'),
    ('Général', 'Hell oder dunkel?', 'Light or dark?', 'Clair ou sombre ?', '¿Claro u oscuro?', 'ライト？ダーク？'),
    ('Général', 'Hell und perlig', 'Bright and pearly', 'Clair et nacré', 'Claro y nacarado', '明るいパール調'),
    ('Général', 'Helligkeit', 'Brightness', 'Luminosité', 'Brillo', '明るさ'),
    ('Général', 'Herz', 'Heart', 'Cœur', 'Corazón', 'ハート'),
    ('Général', 'Hier eintippen', 'Type it here', 'Saisir ici', 'Escribir aquí', 'ここで入力'),
    ('Général', 'Himmel', 'Sky', 'Ciel', 'Cielo', 'そら'),
    ('Général', 'Hintergrund ändern', 'Change background', 'Changer le fond', 'Cambiar fondo', '背景を変更'),
    ('Général', 'Hintergründe', 'Backgrounds', 'Fonds', 'Fondos', '背景'),
    ('Général', 'Hoch / Runter: ältere Nachrichten', 'Up / Down: older messages', 'Haut / Bas : messages plus anciens', 'Arriba / Abajo: mensajes anteriores', '上 / 下: 前のメッセージ'),
    ('Carduu / Pulsuu', 'Hongkong', 'Hong Kong', 'Hong Kong', 'Hong Kong', '香港'),
    ('Général', 'Im Browser am PC oder Handy öffnen', 'Open in a browser on a PC or phone', 'À ouvrir sur PC ou téléphone', 'Ábrelo en un PC o móvil', 'PCやスマホのブラウザで開く'),
    ('Général', 'Im Schnitt %s pro Spieltag', '%s per day on average', 'En moyenne %s par jour de jeu', 'De media, %s por día de juego', '1日平均 %s'),
    ('Général', 'In diesem Jahr war nichts', 'Nothing this year', 'Rien cette année-là', 'Ese año no hubo nada', 'この年は記録がありません'),
    ('Général', 'In einen Ordner legen', 'Put in a folder', 'Ranger dans un dossier', 'Poner en una carpeta', 'フォルダに入れる'),
    ('Général', 'In welchen Ordner?', 'Which folder?', 'Dans quel dossier ?', '¿En qué carpeta?', 'どのフォルダに？'),
    ('Carduu / Pulsuu', 'Indien', 'India', 'Inde', 'India', 'インド'),
    ('Accueil', 'Internetbrowser', 'Internet Browser', 'Navigateur Internet', 'Navegador de Internet', 'インターネットブラウザー'),
    ('Carduu / Pulsuu', 'Irland', 'Ireland', 'Irlande', 'Irlanda', 'アイルランド'),
    ('Carduu / Pulsuu', 'Israel', 'Israel', 'Israël', 'Israel', 'イスラエル'),
    ('Carduu / Pulsuu', 'Italien', 'Italy', 'Italie', 'Italia', 'イタリア'),
    ('Général', 'Jahr danach', 'Next year', 'Suivante', 'Siguiente', '次の年'),
    ('Général', 'Jahr davor', 'Last year', 'Précédente', 'Anterior', '前の年'),
    ('Général', 'Jahresrückblick', 'Year in review', "Bilan de l'année", 'Resumen del año', '1年のまとめ'),
    ('Général', 'Januar', 'January', 'Janvier', 'Enero', '1月'),
    ('Carduu / Pulsuu', 'Japan', 'Japan', 'Japon', 'Japón', '日本'),
    ('Général', 'Jetzt aktualisieren', 'Update now', 'Mettre à jour', 'Actualizar ahora', '今すぐ更新'),
    ('Général', 'Juli', 'July', 'Juillet', 'Julio', '7月'),
    ('Général', 'Juni', 'June', 'Juin', 'Junio', '6月'),
    ('Juxt', 'Juxt antwortet nicht', 'Juxt is not responding', 'Juxt ne répond pas', 'Juxt no responde', 'Juxtが応答しません'),
    ('Juxt', 'Juxt-Limit erreicht', 'Juxt limit reached', 'Limite Juxt atteinte', 'Límite de Juxt alcanzado', 'Juxtの制限中です'),
    ('Général', 'Juxt-Posts', 'Juxt posts', 'Posts Juxt', 'Posts de Juxt', 'Juxtの投稿'),
    ('Général', 'Kachel halten: verschieben', 'Hold a tile: move it', 'Maintenir une tuile : la déplacer', 'Mantén pulsado: mover', 'タイル長押し: 移動'),
    ('Notuu', 'Kachel kleiner', 'Smaller tile', 'Réduire tuile', 'Más pequeño', 'タイルを縮小'),
    ('Général', 'Kachel verschieben', 'Move tile', 'Déplacer la tuile', 'Mover recuadro', 'タイルを移動'),
    ('Notuu', 'Kachel weg', 'Remove tile', 'Retirer tuile', 'Quitar', 'タイルをはずす'),
    ('Carduu / Pulsuu', 'Kanada', 'Canada', 'Canada', 'Canadá', 'カナダ'),
    ('Général', 'Kanal', 'Channel', 'Salon', 'Canal', 'チャンネル'),
    ('Général', 'Kanal hinzufügen', 'Add channel', 'Ajouter un salon', 'Añadir canal', 'チャンネルを追加'),
    ('Discord', 'Kanal nicht verknüpfbar, Rechte prüfen', 'Cannot link channel, check permissions', 'Salon non liable, vérifie les droits', 'No se puede vincular, revisa los permisos', '連携できません。権限を確認してください'),
    ('Général', 'Kanal-ID', 'Channel ID', 'ID du salon', 'ID del canal', 'チャンネルID'),
    ('Général', 'Kann man jederzeit rückgängig machen', 'You can undo this at any time', 'Annulable à tout moment', 'Puedes deshacerlo cuando quieras', 'いつでも元に戻せます'),
    ('Carduu / Pulsuu', 'Karte', 'Card', 'Carte', 'Carta', 'カード'),
    ('Général', 'Karte nicht lesbar', 'Card not readable', 'Carte illisible', 'Tarjeta ilegible', 'カードを読めません'),
    ('Général', 'Karten anderer Spieler', 'Cards of other players', 'Cartes des autres joueurs', 'Cartas de otros jugadores', 'ほかの人のカード'),
    ('Général', 'Karten ansehen', 'View cards', 'Voir les cartes', 'Ver cartas', 'カードを見る'),
    ('Carduu / Pulsuu', 'Kein Mii gefunden', 'No Mii found', 'Aucun Mii trouvé', 'No se encontró ningún Mii', 'Miiが見つかりません'),
    ('Général', 'Kein Mii gefunden, hier aussuchen', 'No Mii found, pick one here', 'Aucun Mii trouvé, choisis-en un ici', 'No hay ningún Mii, elige uno aquí', 'Miiなし。ここで選べます'),
    ('Général', 'Kein Spielverlauf', 'No play history', 'Aucun historique de jeu', 'Sin historial de juego', 'プレイ履歴なし'),
    ('Général', 'Kein Ton', 'No sound', 'Aucun son', 'Sin sonido', '音なし'),
    ('Général', 'Kein Ton: DSP-Firmware fehlt (siehe README)', 'No sound: DSP firmware missing (see README)', 'Pas de son : firmware DSP absent', 'Sin sonido: falta el firmware DSP', '音なし: DSPファームウェアがありません'),
    ('Général', 'Kein Treffer', 'No results', 'Aucun résultat', 'Sin resultados', '見つかりません'),
    ('Général', 'Keine Erfolge', 'No achievements', 'Aucun succès', 'Sin logros', '実績なし'),
    ('Accueil', 'Keine Spielkarte', 'No game card', 'Pas de carte de jeu', 'Sin tarjeta de juego', 'ゲームカードなし'),
    ('Juxt', 'Keine Verbindung', 'No connection', 'Aucune connexion', 'Sin conexión', '接続できません'),
    ('Général', 'Key: steamgriddb.com > Einstellungen > API', 'Key: steamgriddb.com > Preferences > API', 'Clé : steamgriddb.com > Preferences > API', 'Clave: steamgriddb > Preferences > API', 'steamgriddb.com > Preferences > API'),
    ('Général', 'Kirschblüte', 'Cherry blossom', 'Fleur de cerisier', 'Flor de cerezo', 'さくら'),
    ('Notuu', 'Kleine Kachel', 'Small tile', 'Petite tuile', 'Recuadro pequeño', '小さいタイル'),
    ('Carduu / Pulsuu', 'Kolumbien', 'Colombia', 'Colombie', 'Colombia', 'コロンビア'),
    ('Général', 'Kommt bald', 'Coming soon', 'Bientôt disponible', 'Próximamente', '近日公開'),
    ('Général', 'Kopieren klappt nicht, SD-Karte voll?', 'Could not copy, SD card full?', 'Copie impossible, carte SD pleine ?', 'No se pudo copiar, ¿SD llena?', 'コピー失敗。SDカードがいっぱい？'),
    ('Carduu / Pulsuu', 'Kroatien', 'Croatia', 'Croatie', 'Croacia', 'クロアチア'),
    ('Général', 'Krone', 'Crown', 'Couronne', 'Corona', '王冠'),
    ('Général', 'L / R: %d von %d', 'L / R: %d of %d', 'L / R : %d sur %d', 'L / R: %d de %d', 'L / R: %d / %d'),
    ('Général', 'L: Discord-Chat     R: Freunde', 'L: Discord chat     R: Friends', 'L : chat Discord     R : amis', 'L: chat de Discord     R: amigos', 'L: Discord     R: フレンド'),
    ('Général', 'Lade Bilder ...', 'Loading images ...', 'Chargement des images ...', 'Cargando imágenes ...', '画像を読み込み中 ...'),
    ('Général', 'Lade Freunde ...', 'Loading friends ...', 'Chargement des amis ...', 'Cargando amigos ...', 'フレンドを読み込み中 ...'),
    ('Général', 'Land: nicht zeigen', 'Country: hidden', 'Pays : masqué', 'País: oculto', '国: 表示しない'),
    ('Général', 'Land: zeigen', 'Country: shown', 'Pays : affiché', 'País: visible', '国: 表示する'),
    ('Général', 'Lavendel', 'Lavender', 'Lavande', 'Lavanda', 'ラベンダー'),
    ('Carduu / Pulsuu', 'Lettland', 'Latvia', 'Lettonie', 'Letonia', 'ラトビア'),
    ('Général', 'Letzter HOME-Code: %s', 'Last HOME code: %s', 'Dernier code HOME : %s', 'Último código HOME: %s', '前回のHOMEコード: %s'),
    ('Général', 'Lieblingsmonat', 'Favorite month', 'Mois préféré', 'Mes favorito', '一番遊んだ月'),
    ('Notuu', 'Liegt jetzt auf dem Homescreen', 'Now on your HOME screen', "Ajouté à l'écran d'accueil", 'Ya está en la pantalla de inicio', 'ホーム画面に追加しました'),
    ('Général', 'Liegt jetzt auf der Hauptseite', 'Now on the main page', 'De retour sur la page principale', 'Ya está en la página principal', 'メインページに移しました'),
    ('Général', 'Light Mode', 'Light Mode', 'Mode clair', 'Modo claro', 'ライトモード'),
    ('Général', 'Light Mode ist an', 'Light Mode is on', 'Le mode clair est activé', 'Modo claro activado', 'ライトモード: オン'),
    ('Général', 'Links / Rechts: %d %%', 'Left / Right: %d %%', 'Gauche / Droite : %d %%', 'Izquierda / Derecha: %d %%', '左 / 右: %d %%'),
    ('Carduu / Pulsuu', 'Litauen', 'Lithuania', 'Lituanie', 'Lituania', 'リトアニア'),
    ('Général', 'Logo ändern', 'Change logo', 'Changer le logo', 'Cambiar logo', 'ロゴを変更'),
    ('Général', 'Logos', 'Logos', 'Logos', 'Logos', 'ロゴ'),
    ('Notuu', 'Los', 'Go', 'OK', 'Vamos', '開始'),
    ('Général', "Los geht's", "Let's go", "C'est parti", 'Empezar', 'はじめる'),
    ('Général', 'Luma updaten', 'Update Luma', 'Mettre à jour Luma', 'Actualizar Luma', 'Lumaを更新'),
    ('Général', 'Luma-Einstellungen nicht gefunden', 'Luma settings not found', 'Réglages de Luma introuvables', 'No se encontraron los ajustes de Luma', 'Lumaの設定が見つかりません'),
    ('Général', 'Luma-Einstellungen nicht änderbar', 'Could not change Luma settings', 'Réglages de Luma non modifiables', 'No se pudieron cambiar los ajustes de Luma', 'Lumaの設定を変更できません'),
    ('Carduu / Pulsuu', 'Luxemburg', 'Luxembourg', 'Luxembourg', 'Luxemburgo', 'ルクセンブルク'),
    ('Général', 'Lädt ...', 'Loading ...', 'Chargement ...', 'Cargando ...', '読み込み中 ...'),
    ('Général', 'Längste Session', 'Longest session', 'Plus longue session', 'Sesión más larga', '最長プレイ'),
    ('Général', 'Läuft noch nicht, 3DS neu starten', 'Not running yet, restart the 3DS', 'Pas encore lancé, redémarre la 3DS', 'Aún no funciona, reinicia la 3DS', '未起動。3DSを再起動してください'),
    ('Général', 'Läuft, antippen zum Stoppen', 'Running, tap to stop', 'En cours, toucher pour arrêter', 'En marcha, toca para parar', '動作中。タップして停止'),
    ('Général', 'Löschen', 'Delete', 'Supprimer', 'Borrar', '削除'),
    ('Général', 'Mai', 'May', 'Mai', 'Mayo', '5月'),
    ('Carduu / Pulsuu', 'Malaysia', 'Malaysia', 'Malaisie', 'Malasia', 'マレーシア'),
    ('Carduu / Pulsuu', 'Malta', 'Malta', 'Malte', 'Malta', 'マルタ'),
    ('Général', 'Mehr Bild-Widgets gehen nicht', 'No more picture widgets possible', 'Plus de widget image possible', 'No caben más widgets de imagen', '画像ウィジェットは上限です'),
    ('Général', 'Mehr Ordner gehen nicht', 'No more folders possible', 'Plus de dossier possible', 'No caben más carpetas', 'フォルダは上限です'),
    ('Général', 'Mehr dazu in der App 3DS Achievements', 'More in the 3DS Achievements app', "Plus d'infos dans l'app 3DS Achievements", 'Más en la app 3DS Achievements', '詳しくは3DS Achievementsで'),
    ('Général', 'Mehrere Treffer', 'Several results', 'Plusieurs résultats', 'Varios resultados', '複数見つかりました'),
    ('Général', 'Mein Mii nehmen', 'Use my Mii', 'Utiliser mon Mii', 'Usar mi Mii', '自分のMiiを使う'),
    ('Général', 'Meine Daten löschen', 'Delete my data', 'Supprimer mes données', 'Borrar mis datos', 'データを削除'),
    ('Général', 'Meine Reihenfolge', 'My order', 'Mon ordre', 'Mi orden', '自分の並び順'),
    ('Carduu / Pulsuu', 'Meistgespielt', 'Most played', 'Le plus joué', 'Más jugado', '最も遊んだソフト'),
    ('Carduu / Pulsuu', 'Melden', 'Report', 'Signaler', 'Denunciar', '報告'),
    ('Général', 'Menü', 'Menu', 'Menu', 'Menú', 'メニュー'),
    ('Carduu / Pulsuu', 'Mexiko', 'Mexico', 'Mexique', 'México', 'メキシコ'),
    ('Général', 'Mii auswählen', 'Choose Mii', 'Choisir un Mii', 'Elegir Mii', 'Miiを選ぶ'),
    ('Général', 'Minze', 'Mint', 'Menthe', 'Menta', 'ミント'),
    ('Général', 'Mitteilungen', 'Notifications', 'Notifications', 'Notificaciones', 'お知らせ'),
    ('Général', 'Mittwoch', 'Wednesday', 'Mercredi', 'Miércoles', '水曜日'),
    ('Général', 'Mivuu %s ist da!', 'Mivuu %s is here!', 'Mivuu %s est disponible !', '¡Mivuu %s ya está aquí!', 'Mivuu %s が出ました！'),
    ('Général', 'Mivuu %s ist da: X > Einstellungen', 'Mivuu %s is here: X > Settings', 'Mivuu %s est là : X > Réglages', 'Mivuu %s disponible: X > Ajustes', 'Mivuu %s: X > 設定 から更新'),
    ('Général', 'Mivuu beenden', 'Quit Mivuu', 'Quitter Mivuu', 'Cerrar Mivuu', 'Mivuuを終了'),
    ('Général', 'Mivuu starten', 'Start Mivuu', 'Démarrer Mivuu', 'Iniciar Mivuu', 'Mivuuを起動'),
    ('Général', 'Mivuu startet beim Einschalten.', 'Mivuu starts when you turn on the 3DS.', "Mivuu démarre à l'allumage.", 'Mivuu arranca al encender la consola.', '電源を入れるとMivuuが起動します。'),
    ('Général', 'Mivuu startet jetzt neu.', 'Mivuu will now restart.', 'Mivuu va redémarrer.', 'Mivuu se reiniciará ahora.', 'Mivuuを再起動します。'),
    ('Général', 'Mivuu.3dsx fehlt in 3ds/Mivuu', 'Mivuu.3dsx is missing in 3ds/Mivuu', 'Mivuu.3dsx absent de 3ds/Mivuu', 'Falta Mivuu.3dsx en 3ds/Mivuu', '3ds/MivuuにMivuu.3dsxがありません'),
    ('Général', 'Modul fehlt, siehe README', 'Module missing, see README', 'Module absent, voir README', 'Falta el módulo, ver README', 'モジュールなし。README参照'),
    ('Général', 'Moment ...', 'One moment ...', 'Un instant ...', 'Un momento ...', 'お待ちください ...'),
    ('Général', 'Moment, es werden gerade Bilder geladen', 'One moment, images are still loading', "Un instant, chargement d'images en cours", 'Un momento, aún se cargan imágenes', '画像を読み込み中。お待ちください'),
    ('Notuu', 'Moment, es wird noch gespeichert', 'One moment, still saving', 'Un instant, enregistrement en cours', 'Un momento, aún se está guardando', '保存中です。お待ちください'),
    ('Général', 'Montag', 'Monday', 'Lundi', 'Lunes', '月曜日'),
    ('Général', 'Musik', 'Music', 'Musique', 'Música', '音楽'),
    ('Général', 'März', 'March', 'Mars', 'Marzo', '3月'),
    ('Général', 'Nach Name', 'By name', 'Par nom', 'Por nombre', '名前順'),
    ('Général', 'Nach Spielzeit', 'By playtime', 'Par temps de jeu', 'Por tiempo de juego', 'プレイ時間順'),
    ('Général', 'Nach Updates suchen', 'Check for updates', 'Rechercher des mises à jour', 'Buscar actualizaciones', '更新を確認'),
    ('Général', 'Nachricht', 'Message', 'Message', 'Mensaje', 'メッセージ'),
    ('Général', 'Nachricht schreiben', 'Write a message', 'Écrire un message', 'Escribir un mensaje', 'メッセージを書く'),
    ('Général', 'Name vom Freund', "Friend's name", "Nom de l'ami", 'Nombre del amigo', 'フレンドの名前'),
    ('Général', 'Name vom Kanal', 'Channel name', 'Nom du salon', 'Nombre del canal', 'チャンネル名'),
    ('Général', 'Name vom Ordner', 'Folder name', 'Nom du dossier', 'Nombre de la carpeta', 'フォルダ名'),
    ('Général', 'Name: %s', 'Name: %s', 'Nom : %s', 'Nombre: %s', '名前: %s'),
    ('Général', 'Nehmen', 'Use', 'Utiliser', 'Usar', '使う'),
    ('Général', 'Neu', 'New', 'Nouveau', 'Nuevo', '追加'),
    ('Général', 'Neu installiert: %s', 'Newly installed: %s', 'Nouvellement installé : %s', 'Recién instalado: %s', '新しいソフト: %s'),
    ('Carduu / Pulsuu', 'Neue Carduu: %s aus %s', 'New Carduu: %s from %s', 'Nouvelle Carduu : %s de %s', 'Nueva Carduu: %s de %s', '新しいCarduu: %s（%s）'),
    ('Carduu / Pulsuu', 'Neue Carduu: %s%s', 'New Carduu: %s%s', 'Nouvelle Carduu : %s%s', 'Nueva Carduu: %s%s', '新しいCarduu: %s%s'),
    ('Notuu', 'Neue Notiz', 'New note', 'Nouvelle note', 'Nueva nota', '新しいメモ'),
    ('Général', 'Neue Suche', 'New search', 'Chercher', 'Buscar otra', '再検索'),
    ('Notuu', 'Neue Zeichnung', 'New drawing', 'Nouveau dessin', 'Nuevo dibujo', '新しい絵'),
    ('Carduu / Pulsuu', 'Neue kommen von selbst, bis zu drei am Tag.', 'New ones arrive on their own, up to three a day.', "Elles arrivent seules, jusqu'à trois par jour.", 'Llegan solas, hasta tres al día.', '1日に最大3枚、自動で届きます。'),
    ('Général', 'Neuer Freund', 'New friend', 'Nouvel ami', 'Nuevo amigo', 'フレンド追加'),
    ('Général', 'Neuer Ordner', 'New folder', 'Nouveau dossier', 'Nueva carpeta', '新しいフォルダ'),
    ('Général', 'Neuer Ordner / Widget', 'New folder / widget', 'Nouveau dossier/widget', 'Nueva carpeta/widget', 'フォルダ/ウィジェット'),
    ('Général', 'Neueste Version', 'Latest version', 'Dernière version', 'Última versión', '最新バージョン'),
    ('Carduu / Pulsuu', 'Neuseeland', 'New Zealand', 'Nouvelle-Zélande', 'Nueva Zelanda', 'ニュージーランド'),
    ('Général', 'Nicht genug Speicher, 3DS neu starten', 'Not enough memory, restart the 3DS', 'Mémoire insuffisante, redémarre la 3DS', 'Falta memoria, reinicia la 3DS', 'メモリ不足です。再起動してください'),
    ('Général', 'Nichts Animiertes gefunden', 'No animated images found', 'Aucune image animée trouvée', 'No hay imágenes animadas', 'アニメ画像がありません'),
    ('Général', 'Nichts gefunden', 'Nothing found', 'Rien trouvé', 'No se encontró nada', '見つかりませんでした'),
    ('Général', 'Nichts gefunden. Y: anders suchen', 'Nothing found. Y: search again', 'Rien trouvé. Y : autre recherche', 'Nada encontrado. Y: buscar otra vez', '見つかりません。Y: 再検索'),
    ('Général', 'Nichts gespielt', 'Nothing played', 'Rien joué', 'No se jugó a nada', 'プレイなし'),
    ('Carduu / Pulsuu', 'Niederlande', 'Netherlands', 'Pays-Bas', 'Países Bajos', 'オランダ'),
    ('Général', 'Nimm sie heraus und steck sie neu ein', 'Take it out and insert it again', 'Retire-la et insère-la de nouveau', 'Sácala y vuelve a insertarla', '抜いてもう一度差してください'),
    ('Général', 'Nintendo-Freunde', 'Nintendo friends', 'Amis Nintendo', 'Amigos de Nintendo', '任天堂のフレンド'),
    ('Général', 'Noch keine Freunde', 'No friends yet', "Pas encore d'amis", 'Aún no hay amigos', 'フレンドはまだいません'),
    ('Carduu / Pulsuu', 'Noch keine Karten.', 'No cards yet.', 'Pas encore de cartes.', 'Aún no hay cartas.', 'カードはまだありません。'),
    ('Général', 'Noch keine Nachrichten', 'No messages yet', 'Pas encore de messages', 'Aún no hay mensajes', 'メッセージはまだありません'),
    ('Carduu / Pulsuu', 'Noch keine Notiz', 'No note yet', 'Pas encore de note', 'Aún no hay nota', 'メモはまだありません'),
    ('Général', 'Noch keiner gewählt', 'None selected yet', 'Aucun choisi', 'Ninguno elegido', 'まだ選んでいません'),
    ('Général', 'Noch nicht gespielt', 'Not played yet', 'Jamais joué', 'Sin jugar', '未プレイ'),
    ('Général', 'Noch nichts', 'Nothing yet', 'Rien encore', 'Nada aún', 'まだなし'),
    ('Général', 'Noch nichts gespielt', 'Nothing played yet', 'Rien joué', 'Nada jugado', 'プレイ記録なし'),
    ('Général', 'Noch nichts los', 'Nothing here yet', "Rien pour l'instant", 'Aún no hay nada', 'まだ何もありません'),
    ('Général', 'Nochmal versuchen', 'Try again', 'Réessayer', 'Reintentar', 'もう一度'),
    ('Carduu / Pulsuu', 'Norwegen', 'Norway', 'Norvège', 'Noruega', 'ノルウェー'),
    ('Carduu / Pulsuu', 'Notiz von der Karte genommen', 'Note taken off the card', 'Note retirée de la carte', 'Nota quitada de la carta', 'カードからメモをはずしました'),
    ('Général', 'Notizen dazu', 'Notes about it', 'Notes associées', 'Notas sobre esto', '関連メモ'),
    ('Notuu', 'Notizen und Zeichnungen, auch als Kachel', 'Notes and drawings, also as tiles', 'Notes et dessins, aussi en tuiles', 'Notas y dibujos, también como recuadros', 'メモと絵。タイルにもできます'),
    ('Général', 'November', 'November', 'Novembre', 'Noviembre', '11月'),
    ('Juxt', 'Nur mit Anmeldung', 'Sign-in required', 'Connexion requise', 'Hay que iniciar sesión', 'ログインが必要です'),
    ('Général', 'Offline', 'Offline', 'Hors ligne', 'Desconectado', 'オフライン'),
    ('Carduu / Pulsuu', 'Ohne Links, Nummern, Schimpfwörter', 'No links, numbers or swear words', 'Ni liens, ni numéros, ni insultes', 'Sin enlaces, números ni insultos', 'リンク、番号、悪口は禁止'),
    ('Général', 'Oktober', 'October', 'Octobre', 'Octubre', '10月'),
    ('Général', 'Online', 'Online', 'En ligne', 'En línea', 'オンライン'),
    ('Général', 'Ordner', 'Folder', 'Dossier', 'Carpeta', 'フォルダ'),
    ('Général', 'Ordner auflösen', 'Delete folder', 'Dissoudre le dossier', 'Deshacer carpeta', 'フォルダを解除'),
    ('Général', 'Original', 'Original', 'Appli 3DS', 'App original', '元のアプリ'),
    ('Carduu / Pulsuu', 'Panama', 'Panama', 'Panama', 'Panamá', 'パナマ'),
    ('Général', 'Pause', 'Pause', 'Pause', 'Pausa', '一時停止'),
    ('Général', 'Per Link, am besten am PC oder Handy', 'By link, easiest on a PC or phone', 'Par lien, plus simple sur PC ou téléphone', 'Por enlace, más fácil en PC o móvil', 'リンクで追加。PCやスマホが便利'),
    ('Général', 'Perle', 'Pearl', 'Perle', 'Perla', 'パール'),
    ('Carduu / Pulsuu', 'Peru', 'Peru', 'Pérou', 'Perú', 'ペルー'),
    ('Général', 'Platz %d', 'No. %d', 'N° %d', 'N.º %d', '%d位'),
    ('Carduu / Pulsuu', 'Polen', 'Poland', 'Pologne', 'Polonia', 'ポーランド'),
    ('Carduu / Pulsuu', 'Portugal', 'Portugal', 'Portugal', 'Portugal', 'ポルトガル'),
    ('Général', 'Posts werden geladen ...', 'Loading posts ...', 'Chargement des posts ...', 'Cargando posts ...', '投稿を読み込み中 ...'),
    ('Général', 'Pretendo-Freunde', 'Pretendo friends', 'Amis Pretendo', 'Amigos de Pretendo', 'Pretendoのフレンド'),
    ('Général', 'Rechtsklick auf den Kanal in Discord,', 'Right-click the channel in Discord,', 'Clic droit sur le salon dans Discord,', 'Clic derecho en el canal en Discord,', 'Discordでチャンネルを右クリックし、'),
    ('Carduu / Pulsuu', 'Rumänien', 'Romania', 'Roumanie', 'Rumanía', 'ルーマニア'),
    ('Carduu / Pulsuu', 'Russland', 'Russia', 'Russie', 'Rusia', 'ロシア'),
    ('Général', 'SD-Karte voll?', 'SD card full?', 'Carte SD pleine ?', '¿Tarjeta SD llena?', 'SDカードがいっぱい？'),
    ('Général', 'SELECT: Bildart', 'SELECT: Type', 'SELECT : type', 'SELECT: tipo', 'SELECT: 種類'),
    ('Général', 'Sammle Karten von 3DS-Spielern aus aller Welt', 'Collect players from around the world', 'Collectionne des joueurs du monde entier', 'Colecciona jugadores de todo el mundo', '世界中の3DSプレイヤーのカードを集めよう'),
    ('Général', 'Samstag', 'Saturday', 'Samedi', 'Sábado', '土曜日'),
    ('Carduu / Pulsuu', 'Saudi-Arabien', 'Saudi Arabia', 'Arabie saoudite', 'Arabia Saudí', 'サウジアラビア'),
    ('Général', 'Schnellmenü', 'Quick menu', 'Menu rapide', 'Menú rápido', 'クイックメニュー'),
    ('Général', 'Schreiben', 'Write', 'Écrire', 'Escribir', '書く'),
    ('Général', 'Schritte', 'Steps', 'Pas', 'Pasos', '歩数'),
    ('Général', 'Schritte insgesamt', 'total steps', 'pas au total', 'pasos en total', '歩（合計）'),
    ('Carduu / Pulsuu', 'Schweden', 'Sweden', 'Suède', 'Suecia', 'スウェーデン'),
    ('Carduu / Pulsuu', 'Schweiz', 'Switzerland', 'Suisse', 'Suiza', 'スイス'),
    ('Général', 'Schön, dass du da bist.', 'Nice to have you here.', 'Ravi de te voir ici.', 'Nos alegra verte por aquí.', 'ようこそ、Mivuuへ。'),
    ('Général', 'Selbst eingetragen', 'Added by you', 'Ajouté par toi', 'Añadido por ti', '自分で追加'),
    ('Général', 'Sende ...', 'Sending ...', 'Envoi ...', 'Enviando ...', '送信中 ...'),
    ('Général', 'September', 'September', 'Septembre', 'Septiembre', '9月'),
    ('Carduu / Pulsuu', 'Server nicht erreichbar', 'Server not reachable', 'Serveur injoignable', 'Sin servidor', 'サーバー接続不可'),
    ('Général', 'Sichere Verbindung', 'Secure connection', 'Connexion sécurisée', 'Conexión segura', '安全な接続'),
    ('Général', 'Sichere Verbindung klappt nicht', 'Secure connection failed', 'Échec de la connexion sécurisée', 'Falló la conexión segura', '安全な接続に失敗しました'),
    ('Carduu / Pulsuu', 'Sieh, was gerade auf echten 3DS gespielt wird', 'See what the 3DS world is playing', 'À quoi jouent les 3DS du monde entier', 'Mira a qué juega el mundo 3DS', '世界の3DSで何が遊ばれているか見る'),
    ('Carduu / Pulsuu', 'Singapur', 'Singapore', 'Singapour', 'Singapur', 'シンガポール'),
    ('Carduu / Pulsuu', 'Slowakei', 'Slovakia', 'Slovaquie', 'Eslovaquia', 'スロバキア'),
    ('Carduu / Pulsuu', 'Slowenien', 'Slovenia', 'Slovénie', 'Eslovenia', 'スロベニア'),
    ('Général', 'Sonnenuntergang', 'Sunset', 'Coucher de soleil', 'Atardecer', '夕焼け'),
    ('Général', 'Sonntag', 'Sunday', 'Dimanche', 'Domingo', '日曜日'),
    ('Général', 'Sortieren', 'Sort', 'Trier', 'Ordenar', '並べ替え'),
    ('Général', 'Sortieren und suchen', 'Sort and search', 'Trier et rechercher', 'Ordenar y buscar', '並べ替えと検索'),
    ('Général', 'Sortiert', 'Sorted', 'Trié', 'Ordenado', '並べ替え済み'),
    ('Carduu / Pulsuu', 'Spanien', 'Spain', 'Espagne', 'España', 'スペイン'),
    ('Général', 'Speichern hat nicht geklappt', 'Could not save', "Échec de l'enregistrement", 'No se pudo guardar', '保存できませんでした'),
    ('Général', 'Speichern klappt nicht, SD-Karte voll?', 'Could not save, SD card full?', "Échec de l'enregistrement, SD pleine ?", 'No se pudo guardar, ¿SD llena?', '保存失敗。SDカードがいっぱい？'),
    ('Général', 'Spiel des Jahres', 'Game of the year', "Jeu de l'année", 'Juego del año', '今年のベストゲーム'),
    ('Général', 'Spiel suchen', 'Search for a game', 'Rechercher un jeu', 'Buscar un juego', 'ソフトを検索'),
    ('Général', 'Spielkarte', 'Game card', 'Carte de jeu', 'Tarjeta de juego', 'ゲームカード'),
    ('Général', 'Spielt %.80s', 'Playing %.80s', 'Joue à %.80s', 'Juega a %.80s', '%.80s をプレイ中'),
    ('Général', 'Spielzeit und Erfolge. Pulsuu zählt nur,', 'playtime, achievements. Pulsuu only counts', 'temps de jeu et succès. Pulsuu ne compte', '3 juegos, tiempo y logros. Pulsuu solo', '時間、実績が公開されます。Pulsuuは'),
    ('Général', 'Sprache', 'Language', 'Langue', 'Idioma', '言語'),
    ('Général', 'Später', 'Later', 'Plus tard', 'Más tarde', 'あとで'),
    ('Général', 'Starte Netzwerk', 'Starting network', 'Démarrage du réseau', 'Iniciando la red', 'ネットワークを起動中'),
    ('Général', 'Statisch', 'Static', 'Fixes', 'Fijas', '静止画'),
    ('Général', 'SteamGridDB antwortet nicht', 'SteamGridDB is not responding', 'SteamGridDB ne répond pas', 'SteamGridDB no responde', 'SteamGridDBが応答しません'),
    ('Général', 'SteamGridDB-Bild (breit)', 'SteamGridDB image (wide)', 'SteamGridDB (large)', 'SteamGridDB (ancha)', 'SteamGridDB（横長）'),
    ('Général', 'SteamGridDB-Bild (klein)', 'SteamGridDB image (small)', 'SteamGridDB (petite)', 'SteamGridDB (pequeña)', 'SteamGridDB（小）'),
    ('Général', 'SteamGridDB-Key', 'SteamGridDB key', 'Clé SteamGridDB', 'Clave de SteamGridDB', 'SteamGridDBキー'),
    ('Général', 'SteamGridDB: %d / %d Spiele', 'SteamGridDB: %d / %d games', 'SteamGridDB : %d / %d jeux', 'SteamGridDB: %d / %d juegos', 'SteamGridDB: %d / %d本'),
    ('Accueil', 'Steck einfach ein Spiel ein', 'Just insert a game', 'Insère simplement un jeu', 'Inserta un juego', 'ソフトを差し込んでください'),
    ('Général', 'Steck erst eine Spielkarte ein', 'Insert a game card first', "Insère d'abord une carte de jeu", 'Inserta antes una tarjeta de juego', '先にゲームカードを差し込んでください'),
    ('Général', 'Stern', 'Star', 'Étoile', 'Estrella', 'ほし'),
    ('Général', 'Stunde', 'hour', 'heure', 'hora', '時間'),
    ('Général', 'Stunden', 'hours', 'heures', 'horas', '時間'),
    ('Général', 'Such dir was aus!', 'Pick something!', 'Choisis un jeu !', '¡Elige un juego!', 'ソフトを選ぼう！'),
    ('Carduu / Pulsuu', 'Such eine aus. Alle mit deiner Karte sehen sie.', 'Pick one. Everyone with your card sees it.', 'Visible par tous ceux qui ont ta carte.', 'Elige una. La verá quien tenga tu carta.', 'カードを持つ全員に見えます。'),
    ('Général', 'Suche', 'Search', 'Recherche', 'Búsqueda', '検索'),
    ('Général', 'Suche ...', 'Searching ...', 'Recherche ...', 'Buscando ...', '検索中 ...'),
    ('Général', 'Suche Server', 'Finding server', 'Recherche du serveur', 'Buscando servidor', 'サーバーを検索中'),
    ('Général', 'Suche nach Updates ...', 'Checking for updates ...', 'Recherche de mises à jour ...', 'Buscando actualizaciones ...', '更新を確認中 ...'),
    ('Général', 'Suchen', 'Search', 'Chercher', 'Buscar', '検索'),
    ('Général', 'Symbol wählen', 'Choose icon', 'Choisir une icône', 'Elegir icono', 'アイコンを選ぶ'),
    ('Accueil', 'System', 'System', 'Système', 'Sistema', 'システム'),
    ('Carduu / Pulsuu', 'Südafrika', 'South Africa', 'Afrique du Sud', 'Sudáfrica', '南アフリカ'),
    ('Carduu / Pulsuu', 'Südkorea', 'South Korea', 'Corée du Sud', 'Corea del Sur', '韓国'),
    ('Général', 'Tag', 'day', 'jour', 'día', '日'),
    ('Général', 'Tagen', 'days', 'jours', 'días', '日'),
    ('Carduu / Pulsuu', 'Taiwan', 'Taiwan', 'Taïwan', 'Taiwán', '台湾'),
    ('Général', 'Theme', 'Theme', 'Thème', 'Tema', 'テーマ'),
    ('Général', 'Theme geändert', 'Theme changed', 'Thème modifié', 'Tema cambiado', 'テーマを変更しました'),
    ('Général', 'Theme suchen ...', 'Search for a theme ...', 'Rechercher un thème ...', 'Buscar un tema ...', 'テーマを検索 ...'),
    ('Général', 'Themes', 'Themes', 'Thèmes', 'Temas', 'テーマ'),
    ('Carduu / Pulsuu', 'Tschechien', 'Czechia', 'Tchéquie', 'Chequia', 'チェコ'),
    ('Carduu / Pulsuu', 'Türkei', 'Turkey', 'Turquie', 'Turquía', 'トルコ'),
    ('Carduu / Pulsuu', 'USA', 'USA', 'États-Unis', 'EE. UU.', 'アメリカ'),
    ('Général', 'Uhr und Datum', 'Clock and date', 'Heure et date', 'Reloj y fecha', '時計と日付'),
    ('Carduu / Pulsuu', 'Ukraine', 'Ukraine', 'Ukraine', 'Ucrania', 'ウクライナ'),
    ('Général', 'Umbenennen', 'Rename', 'Renommer', 'Renombrar', '名前を変更'),
    ('Carduu / Pulsuu', 'Umdrehen', 'Flip', 'Retourner', 'Girar', 'めくる'),
    ('Général', 'Unerwartete Antwort', 'Unexpected reply', 'Réponse inattendue', 'Respuesta inesperada', '予期しない応答です'),
    ('Carduu / Pulsuu', 'Ungarn', 'Hungary', 'Hongrie', 'Hungría', 'ハンガリー'),
    ('Général', 'Update', 'Update', 'Mise à jour', 'Actualización', 'アップデート'),
    ('Général', 'Update kommt beim nächsten Spielstart', 'Update arrives with the next game launch', "Mise à jour au prochain lancement d'un jeu", 'Se actualizará al iniciar un juego', '次のソフト起動時に更新します'),
    ('Carduu / Pulsuu', 'Uruguay', 'Uruguay', 'Uruguay', 'Uruguay', 'ウルグアイ'),
    ('Carduu / Pulsuu', 'Venezuela', 'Venezuela', 'Venezuela', 'Venezuela', 'ベネズエラ'),
    ('Général', 'Verbinde', 'Connecting', 'Connexion', 'Conectando', '接続中'),
    ('Carduu / Pulsuu', 'Verbinde ...', 'Connecting ...', 'Connexion ...', 'Conectando ...', '接続中 ...'),
    ('Général', 'Verbinden', 'Connect', 'Connexion', 'Conectar', '接続'),
    ('Général', 'Verschieben', 'Move', 'Déplacer', 'Mover', '移動'),
    ('Général', 'Verschoben', 'Moved', 'Déplacé', 'Movido', '移動しました'),
    ('Notuu', 'Vom Homescreen genommen', 'Removed from your HOME screen', "Retiré de l'écran d'accueil", 'Quitado de la pantalla de inicio', 'ホーム画面からはずしました'),
    ('Général', 'Vom Server, danach ist beides aus', 'From the server, then both are off', 'Du serveur, puis les deux sont désactivés', 'Del servidor; luego se desactivan', 'サーバーから削除し、両方オフにします'),
    ('Général', 'Von Discord abmelden', 'Sign out of Discord', 'Se déconnecter de Discord', 'Cerrar sesión en Discord', 'Discordからログアウト'),
    ('Général', 'Vorher im Spiel speichern!', 'Save in your game first!', "Enregistre d'abord ta partie !", '¡Guarda antes en el juego!', '先にゲーム内でセーブしてください！'),
    ('Général', 'Vorschau der Spiele', 'Preview of the games', 'Aperçu des jeux', 'Vista previa de los juegos', 'ソフトのプレビュー'),
    ('Général', 'WLAN', 'Wi-Fi', 'Wi-Fi', 'Wi-Fi', 'Wi-Fi'),
    ('Carduu / Pulsuu', 'WLAN ist aus', 'Wi-Fi is off', 'Le Wi-Fi est désactivé', 'El Wi-Fi está desactivado', 'Wi-Fiがオフです'),
    ('Général', 'WLAN lässt sich hier nicht umschalten', 'Wi-Fi cannot be switched here', 'Le Wi-Fi ne peut pas être changé ici', 'Aquí no se puede cambiar el Wi-Fi', 'ここではWi-Fiを切り替えられません'),
    ('Général', 'WLAN wird ausgeschaltet', 'Turning Wi-Fi off', 'Désactivation du Wi-Fi', 'Desactivando el Wi-Fi', 'Wi-Fiをオフにしています'),
    ('Général', 'WLAN wird eingeschaltet', 'Turning Wi-Fi on', 'Activation du Wi-Fi', 'Activando el Wi-Fi', 'Wi-Fiをオンにしています'),
    ('Général', 'Warte auf Antwort', 'Waiting for reply', 'En attente de réponse', 'Esperando respuesta', '応答を待っています'),
    ('Général', 'Warte auf Eingabe', 'Waiting for input', 'En attente de saisie', 'Esperando datos', '入力を待っています'),
    ('Général', "Was gibt's Neues?", "What's new?", 'Quoi de neuf ?', '¿Qué hay de nuevo?', '何かニュースは？'),
    ('Notuu', 'Was willst du dir merken?', 'What do you want to remember?', 'Que veux-tu retenir ?', '¿Qué quieres recordar?', '何をメモしますか？'),
    ('Général', 'Weiter', 'Continue', 'Continuer', 'Continuar', '次へ'),
    ('Général', 'Weiterspielen', 'Continue', 'Reprendre', 'Seguir', 'つづきから'),
    ('Général', 'Welches Mii bist du?', 'Which Mii are you?', 'Quel Mii es-tu ?', '¿Qué Mii eres?', 'あなたのMiiは？'),
    ('Général', 'Welches Spiel suchst du?', 'Which game are you looking for?', 'Quel jeu cherches-tu ?', '¿Qué juego buscas?', 'どのソフトを探しますか？'),
    ('Général', 'Welches Spiel?', 'Which game?', 'Quel jeu ?', '¿Qué juego?', 'どのソフト？'),
    ('Général', 'Widget entfernen', 'Remove widget', 'Retirer le widget', 'Quitar widget', 'ウィジェットをはずす'),
    ('Général', 'Widgets und Ordner bleiben, wo sie sind.', 'Widgets and folders stay where they are.', 'Widgets et dossiers restent en place.', 'Widgets y carpetas se quedan en su sitio.', 'ウィジェットとフォルダはそのままです。'),
    ('Général', 'Wie vor dem Sortieren', 'As before sorting', 'Comme avant le tri', 'Como antes de ordenar', '並べ替え前に戻す'),
    ('Général', 'Wieder einschalten', 'Turn back on', 'Réactiver', 'Volver a activar', 'もう一度オンにする'),
    ('Général', 'Wieder wie im Original', 'Back to the original', "Retour à l'original", 'Vuelve a ser el original', '元に戻しました'),
    ('Général', 'Willkommen', 'Welcome', 'Bienvenue', '¡Bienvenidos!', 'ようこそ'),
    ('Général', 'Wir richten Mivuu kurz ein.', "Let's quickly set up Mivuu.", 'Configurons rapidement Mivuu.', 'Vamos a configurar Mivuu.', 'Mivuuの設定をしましょう。'),
    ('Général', 'Wird angezeigt', 'Shown', 'Affiché', 'Visible', '表示中'),
    ('Carduu / Pulsuu', 'Wird auf die Karte gelegt ...', 'Putting it on your card ...', 'Ajout sur ta carte ...', 'Poniéndola en tu carta ...', 'カードにのせています ...'),
    ('Général', 'Wird geladen ...', 'Loading ...', 'Chargement ...', 'Cargando ...', '読み込み中 ...'),
    ('Général', 'Wird geprüft und ausgepackt ...', 'Checking and unpacking ...', 'Vérification et extraction ...', 'Comprobando y extrayendo ...', '確認して展開中 ...'),
    ('Général', 'Wird gesucht ...', 'Searching ...', 'Recherche ...', 'Buscando ...', '検索中 ...'),
    ('Notuu', 'Wirklich?', 'Really?', 'Vraiment ?', '¿Seguro?', '本当に？'),
    ('Carduu / Pulsuu', 'Wurde entfernt, such eine andere aus', 'It was removed, pick another one', 'Elle a été retirée, choisis-en une autre', 'La han quitado, elige otra', '削除されました。別のを選んでください'),
    ('Général', 'X: Anpassen     START: Schnellmenü', 'X: Customize     START: Quick menu', 'X : options     START : menu rapide', 'X: opciones     START: menú rápido', 'X: 変更     START: クイックメニュー'),
    ('Notuu', 'Zeichnen', 'Draw', 'Dessiner', 'Dibujar', '絵をかく'),
    ('Général', 'Zeigen', 'Show', 'Afficher', 'Mostrar', '見る'),
    ('Général', 'Zitrone', 'Lemon', 'Citron', 'Limón', 'レモン'),
    ('Notuu', 'Zu %s', 'About %s', 'À propos de %s', 'Sobre %s', '%s について'),
    ('Général', 'Zu viele Anfragen, kurz warten', 'Too many requests, wait a moment', 'Trop de requêtes, patiente un peu', 'Demasiadas peticiones, espera un poco', 'アクセスが多すぎます。少し待ってください'),
    ('Notuu', 'Zu wenig Speicher', 'Not enough memory', 'Mémoire insuffisante', 'Memoria insuficiente', 'メモリ不足です'),
    ('Juxt', 'Zugriff blockiert', 'Access blocked', 'Accès bloqué', 'Acceso bloqueado', 'アクセスがブロックされました'),
    ('Général', 'Zuletzt gespielt', 'Recently played', 'Joué récemment', 'Jugado hace poco', '最近遊んだソフト'),
    ('Général', 'Zum HOME-Menü', 'To the HOME Menu', 'Vers le menu HOME', 'Ir al menú HOME', 'HOMEメニューへ'),
    ('Général', 'Zurück', 'Back', 'Retour', 'Volver', 'もどる'),
    ('Carduu / Pulsuu', 'Zypern', 'Cyprus', 'Chypre', 'Chipre', 'キプロス'),
    ('Général', 'an %d %s', 'on %d %s', 'sur %d %s', 'el %d %s', '%d%s'),
    ('Général', 'boot.3dsx nicht wiederhergestellt', 'boot.3dsx was not restored', 'boot.3dsx non restauré', 'boot.3dsx no se ha restaurado', 'boot.3dsxを復元できませんでした'),
    ('Général', 'etwa ', 'about ', 'environ ', 'unos ', '約'),
    ('Carduu / Pulsuu', 'gerade online, %d heute', 'online now, %d today', "en ligne, %d aujourd'hui", 'en línea, %d hoy', 'オンライン、今日 %d人'),
    ('Général', 'gespielt an %d %s', 'played on %d %s', 'joué sur %d %s', 'jugado %d %s', '%d%sプレイ'),
    ('Juxt', 'hat einen Screenshot gepostet', 'posted a screenshot', "a publié une capture d'écran", 'publicó una captura de pantalla', 'スクリーンショットを投稿しました'),
    ('Juxt', 'hat etwas gezeichnet', 'drew something', 'a fait un dessin', 'hizo un dibujo', '絵をかきました'),
    ('Général', 'laden', 'loading', 'chargement', 'descargando', '読み込み中'),
    ('Général', 'lehnt ab', 'refuses', 'refuse', 'rechaza', 'が拒否'),
    ('Général', 'online', 'online', 'en ligne', 'en línea', 'オンライン'),
    ('Général', 'sonst starten keine Spiele.', 'otherwise no games will launch.', 'sinon aucun jeu ne se lancera.', 'si no, no arrancará ningún juego.', 'ないとソフトが起動しません。'),
    ('Général', 'umwandeln', 'converting', 'conversion', 'convirtiendo', '変換中'),
    ('Général', 'was gespielt wird. Kein echter Name!', "what is played. Don't use your real name!", 'que les jeux lancés. Pas ton vrai nom !', 'cuenta partidas. ¡No uses tu nombre real!', '集計のみです。本名は使わないで！'),
    ('Général', 'Öffnen', 'Open', 'Ouvrir', 'Abrir', '開く'),
    ('Carduu / Pulsuu', 'Österreich', 'Austria', 'Autriche', 'Austria', 'オーストリア'),
    ('Général', 'Überspringen', 'Skip', 'Passer', 'Omitir', 'スキップ'),
]
WIDTHS = {c: n for n, chars in {
    0: '̣̀́̃̄̈̉\u200b',
    3: '\u2009⁄',
    4: "'′",
    5: ' !,.:;Iij|\xa0¡¦·ÌÍÎÏìíîïı‘’‚‹›',
    6: '/J\\lªºʼ',
    7: '()[]`frt{}°²³´¸¹',
    8: '"*-?cz\xad¿ç˚“”„″',
    9: '_svy¨«¯»ýÿʻˆ–•',
    10: '#$+0123456789<=>EFL^aehknoux~¢£¤¥§¬±µÈÉÊË×àáâãäåèéêëðñòóôõö÷øùúûü˜€−∕',
    11: 'STYZbdgpq¶Ýþ',
    12: 'BCKPRXÇÞß',
    13: '&ADGNUVÀÁÂÃÄÅÐÑÙÚÛÜĂ',
    14: 'HOQ©®ÒÓÔÕÖØ…',
    15: 'Mmwæ',
    16: '¼¾œ',
    17: '%@½Æ—™\u3000、。々〇「」『』〜ぁあぃいぅうぇえぉおかがきぎくぐけげこごさざしじすずせぜそぞただちぢっつづてでとどなにぬねのはばぱひびぴふぶぷへべぺほぼぽまみむめもゃやゅゆょよらりるれろゎわゐゑをんゔゕゖァアィイゥウェエォオカガキギクグケゲコゴサザシジスズセゼソゾタダチヂッツヅテデトドナニヌネノハバパヒビピフブプヘベペホボポマミムメモャヤュユョヨラリルレロヮワヰヱヲンヴヵヶヷヸヹヺ・ーヽヾ一丁七万丈三上下不与世丘両並中串丶丸丹主丼丿乃久之乏乗乙九乞也乱乳乾亀了予争事二云互五井些亜亡交享京亭亮人仁仇今介仏仔仕他付仙代令以仮仰仲件任企伊伎伏伐休会伝伯伴伸伺似伽但位低住佐佑体何余作佳併使例侍供依価侮侯侵便係促俊俗保信俣修俳俵俺倉個倍倒候借倣値倫倶偉偏停健側偵偶偽傍傑傘備催債傷傾僅働像僕僚僧儀億償優儲元兄充兆先光克免兎児党入全八公六共兵其具典兼内円冊再冒冗写冠冥冨冬冴冷凄准凌凍凛凝凡処凶凸凹出函刀刃分切刈刊刑列初判別利到制刷券刺刻剃則削前剛剣剤剥副剰割創劇力功加劣助努励労効勃勅勇勉動勘務勝募勢勤勧勲勾勿匂包化北匠匹区医匿十千午半卑卒卓協南単博占印危即却卵卸卿厄厚原厨厭厳去参又叉及友双反収叔取受叙叡口古句叩只叫召可台叱史右叶号司各合吉吊同名后吐向君吟吠否含吸吹吾呂呆呈呉告呑呟周呪味呼命和咲咳咽哀品哉員哲唄唆唇唐唯唱唾商問啓善喉喋喘喚喜喝喧喩喪喫喰営嗅嗜嗣嘆嘉嘘嘩嘲噂噌噛器噴囁囚四回因団困囲図固国國圏園土圧在圭地坂均坊坑坪垂型垢垣埋城域執培基埼堀堂堅堕堤堪報場堺塁塊塔塗塚塞塩填塵塾境墓増墜墨墳壁壇壊壌士壮声壱売壺変夏夕外多夜夢大天太夫央失夷奇奈奉奏契奔奢奥奨奪奮女奴好如妃妄妊妖妙妥妨妬妹妻姉始姓委姜姦姪姫姿威娘娠婆婚婦媒媚媛嫁嫉嫌嬉嬢子孔孕字存孝季孤学孫宅宇守安完宏宗官宙定宛宜宝実客宣室宮宰害宴宵家容宿寂寄密富寒寛寝察寧審寮寸寺対寿封専射将尉尊尋導小少尖尚就尺尻尼尽尾尿局屁居屈届屋屑展属層履山岐岡岩岳岸峠峡峰島崇崎崖崩嵌嵐嶋嶺嶽川州巡巣工左巧巨差己巳巴巻巾市布帆希帝帥師席帯帰帳常帽幅幌幕幡幣干平年幸幹幻幼幽幾庁広庄庇床序底店府度座庫庭庵庶康廃廉廊廣延廷建廻弁弄弊式弓弔引弘弟弥弦弱張強弾当彡形彦彩彫彰影彷役彼往征径待律後徐徒従得御復循微徳徴徹心必忌忍志忘忙応忠快念怒怖思怠急性怨怪怯恋恐恒恥恨恩恭息恵悔悟悠患悦悩悪悲悶悼情惑惚惜惧惨想惹愁愉意愕愚愛感慈態慌慎慕慢慣慨慮慰慶憂憎憐憑憤憧憩憲憶懇懐懲懸成我戒或戚戦戯戴戸戻房所扇扉手才打払扱扶批承技把抑投抗折抜択披抱抵抹押抽担拉拍拐拒拓拗拘拙招拝拠拡括拭拳拶拷拾持指挑挙挟挨挫振挽挿捉捌捏捕捗捜捧捨据捻掃授掌排掘掛採探接控推措掲掴掻揃揉描提揚換握揮援揺損搬搭携搾摂摘摩摺撃撒撤撫播撮撲擁操擦擬支改攻放政故敏救敗教敢散敦敬数整敵敷文斉斎斐斑斗料斜斧斬断新方於施旅旋族旗既日旦旧旨早旬旭昆昇昌明昏易昔星映春昧昨昭是昼時晃晋晒晩普景晴晶智暁暇暑暖暗暦暫暮暴曇曖曜曝曰曲更書曹曽曾替最月有朋服朔朗望朝期木未末本札朱朴机朽杉李杏材村杖杜束条来杯東杵松板析枕林枚果枝枠枢枯架柄柏某柑染柔柚柱柳柴査柿栃栄栓栖栗校株核根格栽桁桂桃案桐桑桜桶梁梅梗條梨械梱梶棄棋棒棚棟森棲棺椅植椎椒検椿楚楠業極楼楽概榎構槌槍様槻槽樋標模権横樫樹樺樽橋橘機櫻欄欠次欧欲欺歌歓止正此武歩歪歯歳歴死殆殉殊残殖殴段殺殻殿毅母毎毒比毛氏民気水氷永汁求汎汐汗汚江池汰汲決汽沈沖沙没沢河沸油治沼沿況泉泊泌法泡波泣泥注泰泳洋洒洗洞津洩洪洲活派流浄浅浜浦浩浪浮浴海浸消涙涯液涼淀淋淑淡淫深淳淵混添清渇済渉渋渓渕減渡渦温測港湊湖湘湧湯湾湿満源準溜溝溢溶溺滅滋滑滝滞滴漁漂漆漏演漕漠漢漫漬潔潜潟潤潮潰澄澤激濁濃濡濫濯濱瀧瀬灘火灯灰災炉炊炎炒炭点為烈烏焚無焦然焼煌煎煙照煩煮煽熊熟熱燃燥爆爪爵父爺爽片版牙牛牟牡牢牧物牲特牽犠犬犯状狂狐狗狙狩独狭狼猛猟猥猪猫献猶猿獄獅獣獲玄率玉王玩玲珍珠班現球理琉琴瑞瑠璃璧環瓜瓦瓶甘甚生産甥用田由甲申男町画界畑留畜畠略番異畳畿疎疑疫疲疹疾病症痒痕痛痢痩痴痺瘍療癌癒癖発登白百的皆皇皮皿盆益盗盛盟監盤目盲直相盾省眉看県眞真眠眩眺眼着睡督睦睨瞑瞬瞭瞳矛矢知短石砂研砕砲破硝硫硬碁碑碧確磁磐磨磯礁礎示礼社祀祈祉祐祓祖祝神祥票祭禁禄禅禍福禿秀私秋科秒秘秩称移稀程税稚種稲稼稽稿穀穂積穏穫穴究空穿突窃窒窓窟窪窮立竜章童端競竹竿笑笛笠符第笹筆筈等筋筑筒答策箇箋算管箱箸節範篇築篠篤篭簡簿籍籠米粉粋粒粗粘粛粟粧精糖糞糧糸系紀約紅紋納紐純紗紘紙級紛素紡索紫累細紳紹紺終組絆経結絞絡絢給統絵絶絹継続維綱網綴綺綻綾綿緊総緑緒線締編緩緯練縁縄縛縦縫縮績繁繊繋織繕繰纏缶罠罪置罰署罵羅羊美群羨義羽翌習翔翠翻翼老考者耐耕耗耳耶聖聞聡聴職肉肌肘肝股肢肥肩肪肯育肺胃胆背胎胞胡胴胸能脂脅脆脇脈脊脚脱脳腎腐腔腕腫腰腸腹腺膏膚膜膝膨膳膿臆臓臣臨自臭至致臼興舌舎舐舗舘舞舟航般舵船艇艦良色艶芋芝芥芦花芳芸芹芽苑苔苗苛若苦英茂茅茉茎茜茨茶茹草荒荘荷荻莉菅菊菌菓菜菩華菱萌萎萩落葉著葛董葬葵蒔蒙蒲蒸蒼蓄蓋蓮蔑蔓蔭蔵蔽蕎薄薇薔薦薩薫薬藍藝藤藩藻蘇蘭虎虐虚虜虫虹蚊蛇蛍蛛蛮蜂蜘蜜蝕蝶融螺蟹血衆行術街衛衝衡衣表衰袋袖被裁裂装裏裕補裸製裾複褐褒襟襲西要覆覇見規視覗覚覧親観角解触言訂計訊討訓託記訟訪設許訳訴診証詐評詞詠詣試詩詫詮詰話該詳誇誉誌認誓誕誘語誠誤説読誰課調談請諏論諦諭諸諾謀謎謙講謝謡謳謹識譜警議譲護讃讐谷豆豊豚象豪貌貝貞負財貢貧貨販貪貫責貯貰貴貶買貸費貼貿賀賃賄資賊賑賓賛賜賞賠賢質賭購贄贅贈赤赦走赴起超越趣足距跡跨路跳践踊踏蹴躇躊躍身車軌軍軒軟転軸軽較載輔輝輩輪輸輿轄轟轢辛辞辰辱農辺辻込辿迄迅迎近返迫述迷追退送逃逆透逐途這通逝速造逢連逮週進逸遂遅遇遊運遍過道達違遠遡遣遥適遭遮遷選遺避還那邦邪邸郁郊郎郡部郭郵郷都酌配酎酒酔酢酬酵酷酸醒醜醤醸采釈里重野量金釘釜針釣鈍鈴鉄鉛鉢鉱銀銃銅銘銭鋭鋳鋼錠錦錬錯録鍋鍛鍵鎌鎖鎧鎮鏡鐘鑑長門閃閉開閑間関閣閥閲闇闘阜阪防阻阿陀附降限陛院陣除陥陰陳陵陶陸険陽隅隆隈隊階随隔隙際障隠隣隷隻隼雀雄雅集雇雌雑雛離難雨雪雰雲零雷電需震霊霜霞霧露青靖静非面革靴鞍鞭韓音韻響頂頃項順須預頑頓領頬頭頸頻頼題額顎顔顕願類顧風飛食飢飯飲飴飼飽飾餃餅養餌餓館首香馬馳馴駄駅駆駐駒駿騎騒験騙騰驚骨骸髄高髙髪髭鬱鬼魂魅魔魚鮮鯖鯨鱗鳥鳩鳳鳴鴨鴻鶏鶴鷲鷹鷺鹿麗麦麺麻黄黒黙鼓鼠鼻齢龍！＃％＆（）＋－：；＝？',
    18: 'Œ',
    19: 'W',
}.items() for c in chars}


if __name__ == "__main__":
    window = tk.Tk()
    App(window)
    window.mainloop()
