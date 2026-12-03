<div align="center">

<img src="PIC1.PNG" width="580" alt="Synthracer 3000 Synthwave Highway Wallpaper" />

# SYNTHRACER 3000

### *PSP-3000 Synthwave Cruiser & MP3 Music Player*

**Created by Diego Guerra** · [**@diegoatwar**](https://x.com/diegoatwar)

[![Platform: PSP-3000](https://img.shields.io/badge/Platform-PSP--3000-FF30AF?style=for-the-badge&labelColor=120422)](https://github.com/Diego-Guerra/Synthracer-3000)
[![Language: Pure C + PSPSDK](https://img.shields.io/badge/Pure_C-PSPSDK-2DE1FF?style=for-the-badge&labelColor=120422)](https://github.com/Diego-Guerra/Synthracer-3000)
[![Zones: 15](https://img.shields.io/badge/Zones-15-B969FF?style=for-the-badge&labelColor=120422)](#driving-zones-15-zones)
[![Themes: 20](https://img.shields.io/badge/Themes-20-FF34A5?style=for-the-badge&labelColor=120422)](#color-themes-20-presets)
[![Constellations: 57](https://img.shields.io/badge/Constellations-57-FFD73C?style=for-the-badge&labelColor=120422)](#night-sky-constellations-57-total)
[![X @diegoatwar](https://img.shields.io/badge/X-@diegoatwar-FF30AF?style=for-the-badge&logo=x&logoColor=white&labelColor=120422)](https://x.com/diegoatwar)

<img src="ICON0.PNG" width="160" alt="Synthracer 3000 XMB Icon" /> &nbsp;&nbsp; <img src="PIC0.PNG" width="240" alt="Synthracer 3000 Poster Title" />

</div>

> [!NOTE]
> **Built from scratch in pure C + PSPSDK** for Sony **PSP-3000** (`480×272`, 60 FPS `sceGu` graphics) and PPSSPP—pairing a 3D outrun arcade cruiser with an audio-reactive MP3 player, UTF-8 / Japanese Kanji ID3 rendering, and custom PSP XMB video/audio (`ICON1.PMF` + `SND0.AT3`).

---

<div align="center">

| Cassette Spin | General Gameplay |
| :---: | :---: |
| <img src="Cassette%20Spin.gif" width="400" alt="Cassette Spin" /> | <img src="General%20Gameplay.gif" width="400" alt="General Gameplay" /> |

</div>

---

## Key Features
- **3 Game Modes:**
  - **Normal Mode:** Arcade highway run cycling through synthwave biomes & cities, with obstacles, boosts, shields/2X pickups, high-score tracking (`scores.cfg`), optional **Road Curves**, and classic arcade locks (`Grid Scroll Speed` & `Max Accel Mult` locked to mode defaults).
  - **Freeplay Mode:** Unlocks `Zone` switching, `L`/`R` track skipping & seeking, `Grid Scroll Speed`, `Steering Speed`, `Max Accel Mult`, `Road Buff Rate` (`Auto (Diff)` / `High` / `Normal` / `Low` / `Rare` / `OFF`), visual scenes (`Synthwave Sunset`, `Synthwave Cruiser`, `Custom Uploaded Media`), Grid Wave ripples, and individual toggles for `Buildings & Props`, `Road Obstacles`, and `Road Curves`.
  - **Display Mode:** Autonomous self-driving showcase mode (`world_get_autopilot_target_x`) with natural straightaway acceleration and the full Freeplay customization suite.
- **8 Difficulty Tiers:** `Chill` (`1.00x` speed / `1.00x` score), `Cruise` (`1.25x` / `1.25x`), `Turbo` (`1.50x` / `1.60x`), `Outrun` (`2.00x` / `2.25x`), `Hyper` (`2.50x` / `2.75x`), `Overdrive` (`3.00x` / `3.25x`), `Nightmare` (`3.75x` / `4.00x`), and `Mach 3000` (`4.50x` / `5.00x`).
- **Main Menu 3D Cassette & Screensaver:** Interactive 3D cassette rotatable with the Analog Stick, Left/Right palette crossfade swapping, procedural `105 BPM` synthwave bassline, and an automatic **25-second AFK screensaver** that fades UI chrome away until a button is pressed.
- **Fast Manifest Library & PS4-Style Album Carousel:** Binary `albums_cache.bin` (v2) manifest caches album metadata and cover art so subsequent boots open quickly without full drive scans, while an async 8-slot LRU cover cache keeps browsing albums and scrolling song lists smooth at 60 FPS. Supports MP3 ID3v1/v2 tags, UTF-8 / Japanese Kanji & Kana (`font.ttf` via FreeType), embedded `APIC` / folder covers, and subfolders (`Part A/`, `Part B/`).
- **Audio-Reactive Driving & Power-Ups:** Real-time RMS/bass onset detection pulses the sky, grid glow, and driving speed (`BPM Sync Speed`). Collecting **Boost Pads** resets the `2.5s` nitro boost, ignites afterburner jets and peripheral speed lines, and grants obstacle immunity.
- **Customizable HUD, SFX & PSP Hardware Integration:** Configurable Track HUD & Speedometer placement/size (`Normal`/`Minimal`), independent SFX channel volumes, PlayStation hardware-colored inline button icons, USB Drive Upload mode (`sceUsb`/`sceUsbstor`), optional kernel module `volmon.prx` for an on-screen `VOL+`/`VOL-` & Mute bar, and self-contained single game directory storage (`settings.cfg`, `scores.cfg`, `albums_cache.bin`, `music/`, `media/`).

---

## Playable Cruiser Cars (7 Models)
All selectable vehicles use custom parody names and support both **Car Match Theme** and IRL-inspired palettes (`Settings -> Gameplay & Driving -> Cruiser Car`):

| # | Car Name | Style |
| :-: | :--- | :--- |
| 1 | **`Apex NS-Zero`** | Mid-engine wedge GT coupe |
| 2 | **`Fujiwara 86`** | Two-tone panda pop-up hatchback |
| 3 | **`Vice Redhead`** | Wide straked coastal wedge exotic |
| 4 | **`Outrun Count-X`** | Classic wedge V-wing supercar |
| 5 | **`Outatime 88`** | Brushed metallic time-machine coupe |
| 6 | **`Wangan MK-IV`** | Twin-turbo arch-wing street coupe |
| 7 | **`Bull-Wing GP1`** | Open-wheel grand prix car with aero halo, shark fin & twin-tier DRS wing |

---

## Driving Zones (15 Zones)
### Default Synth Biomes (7)
| Zone | Atmosphere & Features |
| :--- | :--- |
| **`Desert`** | Wireframe mesas, retro diners, neon motels, off-road cacti & tumbleweeds |
| **`Forest`** | Multi-layer evergreens, timber lodges, running deer & fallen logs |
| **`Synth City`** | Lit twilight skyline skyscrapers, roadside reflectors & urban traffic |
| **`Neon Highway`** | Endless glowing outrun expressway & roadside light rails |
| **`Red Canyon`** | Sandstone cliffs, red-rock boulders & crimson canyon sky |
| **`Starlight Coast`** | Moonlit ocean horizon, glowing shoreline & lighthouse beam |
| **`Cyber Works`** | Heavy industrial smokestacks, hazard drums & neon factory rigs |

### Cities & Special Zones (8)
| Zone | Atmosphere & Landmarks |
| :--- | :--- |
| **`Miami`** | Palm avenues, art-deco pastel hotels & tropical sunset bay |
| **`Seattle`** | Observation Needle spire silhouette, evergreen skyline & rain-slick teal glow |
| **`Las Vegas`** | Desert Strip pyramid light beam, classic casino gantries & bright marquees |
| **`San Francisco`** | Suspension bay-bridge horizon towers & Painted Ladies row houses |
| **`Mexico City`** | Victory Angel column, palace cupola & warm gold/magenta sky |
| **`Tokyo`** | Lattice red-white radio tower, dense urban towers & compact kei vans |
| **`New York City`** | Art-deco skyscraper spire, harbor torch silhouette & yellow cyber-taxis |
| **`New Vegas`** *(Rare)* | Mojave wasteland Strip with chipped pyramid, ruined tower spire, diamond welcome sign, weathered casinos & Pip-emerald/amber glow |

---

## Color Themes (20 Presets)
Selectable in **Settings -> Colors & Themes**, on the Main Menu via **Left/Right** on the 3D cassette, or mid-drive via **Cross (`X`)**:

| # | Theme | UI Accent | Grid Neon |
| :-: | :--- | :--- | :--- |
| 1 | `Auto by Zone` | `#FF30AF` | `#2DE1FF` |
| 2 | `Outrun Neon` | `#FF30AF` | `#2DE1FF` |
| 3 | `Sunset Gold` | `#FFA528` | `#FF7837` |
| 4 | `Cyber Cyan` | `#1EF0FF` | `#32FFD2` |
| 5 | `Vapor Purple` | `#B969FF` | `#D778FF` |
| 6 | `Crimson Night` | `#FF2D4B` | `#FF3C64` |
| 7 | `Vice` | `#FF50BE` | `#28FFDC` |
| 8 | `Hotline` | `#FF34A5` | `#20F8D7` |
| 9 | `Initial Midnight` | `#FFC341` | `#C3D7FF` |
| 10 | `Matrix Phosphor` | `#37FF5F` | `#28EB55` |
| 11 | `Laser Lime` | `#BEFF2D` | `#AFFF32` |
| 12 | `Monochrome CRT` | `#E6EBF5` | `#D2D7E1` |
| 13 | `Miku 01` | `#FF3798` | `#34E8D4` |
| 14 | `Kasane Teto` | `#FF2654` | `#FF587A` |
| 15 | `Akita Neru` | `#FFDC19` | `#FFD224` |
| 16 | `GUMI Megpoid` | `#FF8622` | `#4EFF70` |
| 17 | `Kagamine 02` | `#FFCD18` | `#FFE237` |
| 18 | `Megurine Luka` | `#FF69B4` | `#FF98D2` |
| 19 | `KAITO Ice` | `#3488FF` | `#70D8FF` |
| 20 | `Custom RGB` | *Custom* | *Custom* |

---

## Night Sky Constellations (57 Total)
Two staggered time-driven celestial slots naturally drift and fade constellations in and out against the twinkling starfield:

### 43 Real Astronomical Constellations
- `Andromeda`, `Aquarius`, `Aquila`, `Aries`, `Auriga`, `Boötes`
- `Cancer`, `Canis Major`, `Canis Minor`, `Capricornus`, `Carina`, `Cassiopeia`, `Centaurus`, `Cetus`, `Cepheus`, `Corona Borealis`, `Corvus`, `Crux`, `Cygnus`
- `Delphinus`, `Draco`, `Eridanus`, `Gemini`, `Hercules`, `Hydra`
- `Leo`, `Libra`, `Lyra`, `Ophiuchus`, `Orion`, `Pegasus`, `Perseus`, `Pisces`, `Piscis Austrinus`
- `Sagitta`, `Sagittarius`, `Scorpius`, `Taurus`, `Triangulum`, `Ursa Major (Big Dipper)`, `Ursa Minor`, `Vela`, `Virgo`

### 14 Glowing Reference Constellations
- **Vocaloid / UTAU:** `Hatsune Miku`, `Kasane Teto`, `Akita Neru`, `GUMI Megpoid`, `Kagamine Twin-Ribbon & Eighth Note`
- **Half-Life / Portal:** `Half-Life Lambda`, `Aperture Science`, `Black Mesa`
- **Metal Gear / Fallout:** `Foxhound / Diamond Dogs`, `Vault-Tec Gear`, `Mojave Ranger Star`
- **Classic Games & Anime:** `50 Blessings`, `Evangelion NERV`, `Triforce`

---

## Controls
| Button | In-Game Action | Menus / Carousel |
| :--- | :--- | :--- |
| **Analog Stick** | Steer car, progressive throttle/brake | Rotate 3D cassette (Main Menu / AFK; hold `O` while rotating to accelerate up to `3x`) |
| **D-Pad Left / Right** | Steer left / right | Cycle cassette themes, browse albums, adjust settings |
| **D-Pad Up / Down** | Accelerate / Brake | Move cursor / scroll song list |
| **Cross (`X`)** | Cycle active color theme | Confirm / Select / Save settings |
| **Circle (`O`)** | *(In Pause)* Resume | Back / Close overlay / Exit USB mode |
| **Square (`[]`)** | **Normal:** Brake lock / **Freeplay & Display:** Albums | Toggle Shuffle in Albums / Parts view |
| **Triangle (`/\`)** | Toggle Track HUD visibility | Open Main Menu Settings / Exit Settings |
| **L / R Triggers** | **Freeplay & Display:** Prev/Next track (hold to seek) | Page / quick adjust in menus |
| **START** | Pause / Open Pause Menu (Resume, Albums, Song List, Zones, Settings, Quit) | Start highlighted mode |

---

## Building & Installing on PSP-3000

> [!TIP]
> You can build cleanly on macOS, Linux, or Windows using either local **PSPSDK** (`psp-gcc`) or the official `pspdev/pspdev` Docker image via `./build.sh`.

```bash
./build.sh clean && ./build.sh
```

### Memory Stick Setup (`ms0:`)
1. Create `ms0:/PSP/GAME/Synthracer3000/` on your PSP Memory Stick.
2. Copy **`EBOOT.PBP`**, **`volmon.prx`** *(optional hardware volume bar PRX)*, and **`font.ttf`** into `ms0:/PSP/GAME/Synthracer3000/`.
3. Add `.mp3` albums under `ms0:/MUSIC/<Album>/` (supports optional `Part A/`, `Part B/` subfolders).
4. Optional custom `.gif` / `.png` / `.jpg` visual loops go in `ms0:/PSP/GAME/Synthracer3000/media/`.

---

## Fonts, Artwork & Third-Party Licenses

| Component | Author / Source | License | Usage in Project |
| :--- | :--- | :--- | :--- |
| **`M PLUS 1p Medium`** (`font.ttf`) | The M+ Project Authors (`Copyright 2016 The M+ Project Authors`) | [SIL Open Font License 1.1](https://scripts.sil.org/OFL) | In-game UI, UTF-8 / Japanese Kanji & Kana text rendering via FreeType |
| **`Commando`** | Derek Clark (`defaulterror`) · [DaFont](https://www.dafont.com/commando.font) | Free for personal use *(non-commercial)* | Baked chrome title artwork for **`SYNTHRACER`** (`logo_assets.h`, `ICON0.PNG`, `ICON1.PMF`, `PIC0.PNG`) |
| **`Disco Duck`** | Daniel Zadorozny (`Iconian Fonts`) · [Iconian Fonts](https://www.iconian.com/commercial.html) | Free for non-commercial / personal use *(donationware for commercial)* | Custom vector & baked artwork for **`3000`** (`3000.svg`) and **`PSP SYNTHWAVE CRUISER`** (`logo_assets.h`, `ICON0.PNG`, `ICON1.PMF`, `PIC0.PNG`) |
| **8×8 Bitmap Fallback** (`src/font.h`) | Built-in project C bitmap table | Project source | Fallback ASCII bitmap font if `font.ttf` is omitted |
| **`dr_mp3.h`** (`v0.7.5`) | David Reid (`mackron`) · [dr_libs](https://github.com/mackron/dr_libs) | Public Domain / `MIT-0` | MP3 streaming & PCM audio decoding |
| **`stb_image.h`** (`v2.34`) | Sean Barrett · [nothings/stb](https://nothings.org/stb) | Public Domain / `MIT` | PNG / JPG / animated GIF / BMP cover art & custom media decoding |

> [!NOTE]
> `Commando` and `Disco Duck` are free for non-commercial / personal hobby projects like this homebrew release. Check each font author's terms before any commercial redistribution.

---

<div align="center">

Made with **C + PSPSDK** by [**Diego Guerra (`@diegoatwar`)**](https://x.com/diegoatwar)

</div>
