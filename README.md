<p align="center"><img src="docs/logo.png" width="420" alt="Mivuu"></p>

A custom launcher for modded Old and New Nintendo 3DS consoles (Luma3DS) that takes the place of the HOME Menu.
Made by Z1qwer.

| HOME screen | Menu | Quick menu |
|---|---|---|
| ![HOME screen with tiles and widgets](docs/home.png) | ![Tile menu](docs/menu.png) | ![Quick menu](docs/quick-menu.png) |

## Features

- Tiles you can move, folders, and widgets for clock, music and Juxt posts
- Covers, backgrounds and logos from SteamGridDB, also animated
- Autostart, and the HOME Button leads from a game back to Mivuu (by restarting, **unsaved progress is lost**)
- Friend list that shows whether you are on Nintendo or Pretendo servers
- Your real Mii, playtime, year in review, achievements
- Discord channels with your own account, through Discord's official sign-in
- Light and dark mode, themes, English and German

## Installing

You need a 3DS with Luma3DS (13.5 or newer for autostart).

1. Copy the `3ds` folder from the release ZIP to your SD card.
2. Start Mivuu from the Homebrew Launcher. The setup does the rest.

Full guide: [English](README-English.txt) · [Deutsch](README.txt)

## Building

Needs [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the packages `3ds-dev` and `3ds-mbedtls`.

```
make    # not tried yet, the releases so far come from a custom toolchain
```

- `source/` the launcher
- `plugin/` the small Luma plugin for the HOME Button (`python3 plugin/build.py` writes `romfs/home.3gx`)
- `assets/` graphics and the script that draws them
- `tests/` small tests that run on a PC, the command is in the first line of each file

## Credits

[libctru, citro2d, citro3d](https://github.com/devkitPro) · [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) ·
[libwebp](source/webp/LICENSE.txt) · [dr_libs](https://github.com/mackron/dr_libs) · [stb](https://github.com/nothings/stb) ·
[Nunito](assets/Nunito-LICENSE.txt)

Not affiliated with Nintendo, Pretendo, Discord or SteamGridDB.
