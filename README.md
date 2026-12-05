# RadioPS5 — 2009-style internet radio, FM tuner & Soulseek for PS5

**RadioPS5** is an unofficial, native **internet radio + music app** for
jailbroken PlayStation 5 (homebrew), dressed up like your desktop in 2009:
glossy Aero glass, MSN / Yahoo! / Xfire messenger modes, a walnut hi‑fi tuner,
a Winamp‑style player and more, with a sky that follows your console's clock
from sunrise to starry night.

> **Beta.** This is an early, AI‑assisted community port. Earlier builds failed
> to start on a PS5 ("Can't start the game or app"); 01.102.000 fixed start-up and
> 01.103.000 fixes networking (see *What's new*). Beyond start-up, the audio
> and streaming pipeline has been tested on a PC — please report what works.
> If it still won't start, send **`/data/RadioPS5/log.txt`**.

Title ID: **PPSA99480** · License: **GPL‑3.0‑or‑later**

<p align="center"><img src="sce_sys/icon0.png" width="160" alt="RadioPS5 icon"></p>

<p align="center">
<img src="docs/screenshots/aero-radio.png" width="49%" alt="Aero theme - radio stations">
<img src="docs/screenshots/radio-fm-night.png" width="49%" alt="Radio theme - FM tuner at night">
<img src="docs/screenshots/msn-mode.png" width="49%" alt="MSN mode">
<img src="docs/screenshots/yahoo-mode.png" width="49%" alt="Yahoo! mode">
<img src="docs/screenshots/xfire-mode.png" width="49%" alt="Xfire mode - chat rooms only">
<img src="docs/screenshots/winamp-visualizer.png" width="49%" alt="Winamp-style player with VLC visuals">
</p>

---

## Features

- **50,000+ internet radio stations** from the community
  [radio-browser.info](https://www.radio-browser.info/) directory: top
  stations, most voted, genres, your country's local stations, search,
  favorites and recently played.
- **FM tuner mode** — an analog dial from 87.5 to 108 MHz. Your favorites and
  local stations are placed on the dial; tune with the D‑pad, seek, use six
  presets, and hear real **static between stations**. The station's song title
  scrolls like RDS text. (The PS5 has no FM hardware — the "FM" stations are
  internet streams.)
- **Visualizations ported from [VLC](https://github.com/videolan/vlc)** —
  VLC's own visual module (spectrum, 80‑band spectrum, scope, VU meter,
  spectrometer) redrawn for the PS5, with a full‑screen mode (touchpad).
- **Music search with Soulseek** (the network behind
  [Nicotine+](https://github.com/nicotine-plus/nicotine-plus)) — sign in with
  your Soulseek account, search, download MP3/FLAC, and play them from the
  **Library**.
- **Soulseek chat rooms** — room list, members, and chat.
- **9 themes**: Aero (Windows 7‑era glass), **Radio** (walnut hi‑fi tuner),
  **MSN mode** (stations are your contacts), **Yahoo! mode** (IMVironment
  visualizer + Audibles = your favorites), **Xfire mode** (chat rooms only),
  **Winamp** (player + playlist), **LimeWire** (Soulseek search & downloads),
  **iTunes** (library with LCD now playing) and **Zune** (dark + magenta).
- **Day / night cycle from your console's clock** — sky, sun, moon and stars on
  the desktop, and light themes switch to a night palette after dusk (or force
  always‑day / always‑night in Settings).
- **Custom on‑screen keyboard** — themed, with accents and symbols, so every
  field works with a DualSense.
- **Music while you play games** — hand playback to the **background player**
  (a small payload that runs as its own process) and start any game: the radio
  keeps going, song changes pop up as PS5 notifications, and a **phone remote**
  at `http://<your-ps5-ip>:9037` lets you change station mid-game.
- **Background play** inside the app too — music keeps playing while you
  browse, chat or download; **Screen off** (R3) blanks the display while the
  music continues.
- A Windows 7‑style **taskbar** with a start menu, now playing ticker, volume
  and clock.

## Install (jailbroken PS5)

1. Download **`PPSA99480.zip`** from the [latest release](../../releases) and
   extract it.
2. Copy the extracted **`PPSA99480/`** folder to **`/data/homebrew/`** (e.g. over
   FTP) so that `eboot.bin` ends up at `/data/homebrew/PPSA99480/eboot.bin`
   (not one folder deeper).
3. A loader such as **ShadowMountPlus** picks it up and adds **RadioPS5** to the
   home screen. Launch it.

RadioPS5 needs network access. Settings, favorites and downloads are stored in
`/data/RadioPS5/` (falls back to `/download0/RadioPS5/`); downloads go to
`/data/RadioPS5/Downloads/`.

## Music while gaming (background player)

<p align="center"><img src="docs/screenshots/background-player.png" width="70%" alt="Background player handed off"></p>

1. Play a station (or a song from your Library) in RadioPS5.
2. Choose **Keep playing in games** (Radio page, Start menu, or Settings ->
   *Music while gaming*). RadioPS5 sends its background player
   (`radiops5d.elf`) to your payload loader on **port 9021** and hands the
   music over.
3. Start any game. The music continues, and new songs pop up as notifications.
4. To change station mid-game, open **`http://<your-ps5-ip>:9037`** on your
   phone (the address is shown in RadioPS5 and in a notification). It lists
   your favorites, recently played stations and downloaded songs.

Turn on **Always play in background** in Settings to route all playback through
the background player. **Stop background music** (or Stop) ends it. If the
app can't reach a loader on port 9021, load **`radiops5d.elf`** (attached to
each release) with your payload loader yourself; it's a one-instance service.
The phone remote has no password, so anyone on your home network can use it.

## Controls

| Input | Action |
|------|--------|
| **L1 / R1** | Previous / next page (Radio, FM, Visualizer, Music, Library, Chat, Settings) |
| **D‑pad / left stick** | Move focus, scroll lists (hold to repeat) |
| **Cross** | Select / play / download / join |
| **Square** | Add or remove favorite (Radio, FM, Visualizer) · rescan (Library) |
| **Triangle** | Search (Radio, Music) · type a message (Chat) |
| **Circle** | Back / close |
| **L2 / R2** | Volume down / up |
| **L3** | Mute |
| **R3** | Screen off — music keeps playing (any button wakes) |
| **Touchpad** | Full‑screen visualizer |
| **Options** | Start menu: pages, theme, day/night, stop playback |
| On the FM dial | Left / Right tunes 0.1 MHz |
| Keyboard | Cross type · Square delete · Triangle space · L1 shift · R1 symbols · Options done · Circle cancel |

## What's new in 01.103.000

- **Internet radio, FM and Soulseek now connect on a PS5.** Connections were
  treated as open before the network handshake had finished. The PS5 then
  refused the request ("Directory unreachable (Send failed)"), and the
  Soulseek login was never sent. The app now waits until the connection is
  really open.
- Network failures are written to `/data/RadioPS5/log.txt` with the system
  error code, and Soulseek connections time out after 15 s instead of
  waiting forever.

## What's new in 01.102.000

- **Start-up fixes.** The eboot now uses the flexible libc heap and the
  read-only segment layout from the hardware-tested fceuxs5 build.
- **Safe imports.** The app no longer imports C++ runtime helpers
  (`__cxa_guard_*`) from system modules; the console refuses to load these.
- **Direct linking.** HTTPS (Net/SSL/HTTP2) and AudioOut are linked directly
  instead of being looked up at runtime.
- **Import check.** Every build now checks its imports against the modules a
  native title may load (`tools/check_imports.py`) and fails if one would be
  refused.
- **Start-up log.** Each launch writes to `/data/RadioPS5/log.txt`, and a
  notification points there if the display can't open.
- **Firmware fallbacks.** The music folder scan falls back to `getdents` when
  `opendir` fails, and sockets fall back to `SO_NBIO` when `fcntl` is refused.

## Notes & limitations (beta)

- **Codecs:** internet radio plays **MP3** streams (the directory is filtered
  to MP3 by default; toggle in Settings). AAC, Ogg/Opus and HLS streams aren't
  supported yet and show a clear message. Local files: **MP3 and FLAC**.
- **HTTPS** streams use the console's own network/SSL libraries; if they fail
  to initialise RadioPS5 falls back to plain HTTP.
- **Soulseek** connects download‑only — it shares nothing from your console.
  A username that isn't taken yet is registered by the Soulseek server on
  first sign‑in. Downloads depend on the other user being reachable.
- **Music while gaming** needs a payload loader listening on port 9021
  (e.g. elfldr / etaHEN). It hasn't been tested on hardware yet: if a game
  takes over the audio, please open an issue with your firmware and loader.

## Build from source

Linux or WSL with Clang/LLD 18:

```bash
sudo apt install clang-18 lld-18 cmake make pkg-config python3 curl wget unzip
make            # fetches the ps5-payload SDK + zlib, builds the libc shim and app
```

The deployable title is written to `dist/PPSA99480/`; package it for release as
a zip of that folder (`PPSA99480.zip`). `make` also builds the background
player payload with the same SDK (`tools/build-daemon.sh`), embeds it in the
app, and copies it to `dist/radiops5d.elf`. Deploy to a running console over FTP
with `make deploy PS5_HOST=<ip>`.

Generated files are committed, so the PS5 build needs no Python packages:
`src/fonts_aa.h` comes from `scripts/gen_fonts.py` (DejaVu Sans) and the icon
and BC7 backgrounds from `scripts/make_assets.py` (Pillow + NumPy).

Host tools (not part of the PS5 build):

- `scripts/host_preview.cpp` renders every theme and page to images.
- `tests/host_bg_test.cpp` launches the background player through a fake
  payload loader and drives it like the app does.
- `tests/host_audio_test.cpp` runs the streaming pipeline (HTTP, ICY metadata,
  playlists, redirects, MP3/FLAC decoding, resampling, JSON) against a local
  test server.

### Project layout

```
src/app.cpp          entry point + main loop
src/ui*.cpp          desktop shell, themes' layouts, pages (radio, FM, media, chat, settings)
src/theme.*          9 theme palettes + day/night cycle
src/audio.*          stream/file decoding, resampling, ring buffer, AudioOut thread, FM static
src/http.*           HTTP/1.1 client (ICY metadata, chunked, redirects) + HTTPS via libSceHttp2
src/radiobrowser.*   radio-browser.info client      src/json.*  small JSON reader
src/visual.*         VLC visualization port         src/slsk.*  Soulseek protocol
src/keyboard.*       on-screen keyboard             src/gfx.*   2D drawing + AA text
src/platform.*       VideoOut, pad, audio out, threads, clock, files
src/bgplayer.*       client for the background player     src/ui_bg.cpp  hand-off routing
daemon/              radiops5d background player payload (HTTP control + phone remote)
```

## Credits & please support the projects

- **RadioPS5 is an unofficial, AI‑assisted homebrew port.** It isn't affiliated
  with or endorsed by Sony, radio-browser.info, VideoLAN, the Soulseek project
  or Nicotine+. The themes are original drawings that evoke late‑2000s software
  and include no logos from those products.
- Stations come from **[radio-browser.info](https://www.radio-browser.info/)**,
  run by volunteers — please support them.
- Visualizations are ported from **[VLC media player](https://www.videolan.org/)**
  (GPL) — please support VideoLAN.
- Soulseek protocol per the **Nicotine+** docs. The network is run by its
  creators — please support it at **[slsknet.org](https://www.slsknet.org/)**.
- minimp3 (CC0), dr_flac (public domain / MIT‑0), tinf (zlib), DejaVu fonts.
- Built on **ps5‑payload‑dev/sdk**, the **ps5‑native‑app‑boilerplate**
  (BlackBearReloaded, GPL‑3.0‑or‑later) and **SeekerPS5**.

See [NOTICE.md](NOTICE.md) for details. Respect copyright: only download music
you're allowed to.

## License

GPL‑3.0‑or‑later. See [LICENSE](LICENSE).

PlayStation and PS5 are trademarks of Sony Interactive Entertainment. This
project is independent and is not affiliated with or endorsed by Sony.
