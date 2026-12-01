# Synthracer 3000 — PSP-3000 Synthwave Cruiser & MP3 Player

**Created by: Diego Guerra** (*@diegoatwar*)  
A lightweight, dependency-minimal **synthwave driving game + MP3 music player** written in pure **C + PSPSDK** for the Sony **PSP-3000** (and PPSSPP).

## Key Features
- **3 Game Modes:**
  - **Normal Mode:** Arcade highway run cycling through synthwave biomes & cities, with obstacles, boosts, shields/2X pickups, high-score tracking (`scores.cfg`), road curves, and classic arcade locks.
  - **Freeplay Mode:** Unlocks `Zone` switching, `L`/`R` track skipping & seeking, visual scenes (`Synthwave Sunset`, `Synthwave Cruiser`, `Custom Uploaded Media`), Grid Wave ripples, and individual toggles for `Buildings & Props`, `Road Obstacles`, `Road Buffs`, and `Road Curves`.
  - **Display Mode:** Autonomous self-driving showcase mode (`world_get_autopilot_target_x`) with natural straightaway acceleration and the full Freeplay customization suite.
- **8 Difficulty Tiers:** `Chill` (`1.00x` speed / `1.00x` score), `Cruise` (`1.25x` / `1.25x`), `Turbo` (`1.50x` / `1.60x`), `Outrun` (`2.00x` / `2.25x`), `Hyper` (`2.50x` / `2.75x`), `Overdrive` (`3.00x` / `3.25x`), `Nightmare` (`3.75x` / `4.00x`), and `Mach 3000` (`4.50x` / `5.00x`).
- **Main Menu 3D Cassette & Screensaver:** Interactive 3D cassette rotatable with the Analog Stick, with Left/Right palette crossfade swapping, procedural `105 BPM` synthwave background music, and an automatic **25-second AFK screensaver** that fades UI text away until a button is pressed.
- **Fast Manifest Library & PS4-Style Album Carousel:** Binary `albums_cache.bin` (v2) manifest caches album metadata and cover art so subsequent boots open quickly without full drive scans, while an async 8-slot LRU cover cache keeps browsing albums and scrolling song lists smooth at 60 FPS. Supports MP3 ID3v1/v2 tags, UTF-8 / Japanese Kanji & Kana (`font.ttf` via FreeType), embedded `APIC` / folder covers, and subfolders (`Part A/`, `Part B/`).
- **Audio-Reactive Driving & Power-Ups:** Real-time RMS/bass onset detection pulses the sky, grid glow, and driving speed (`BPM Sync Speed`). Collecting **Boost Pads** resets the `2.5s` nitro boost, ignites afterburner jets and speed lines, and grants obstacle immunity.
- **Customizable HUD, SFX & PSP Hardware Integration:** Configurable Track HUD & Speedometer placement/size (`Normal`/`Minimal`), independent SFX channel volumes, PlayStation hardware-colored inline button icons, USB Drive Upload mode (`sceUsb`/`sceUsbstor`), and optional kernel module `volmon.prx` for an on-screen `VOL+`/`VOL-` & Mute bar. Self-contained single game directory storage (`settings.cfg`, `scores.cfg`, `albums_cache.bin`, `music/`, `media/`).
- **Custom XMB Presentation:** Includes movie-poster `ICON0.PNG`, animated H.264 scanline/shimmer `ICON1.PMF`, tilted poster overlay `PIC0.PNG`, full-scene highway `PIC1.PNG`, and looping RIFF ATRAC3 `SND0.AT3`.

---

## Playable Cruiser Cars (7 Models)
All selectable vehicles use custom parody names and support both **Car Match Theme** and IRL-inspired palettes (`Settings -> Gameplay & Driving -> Cruiser Car`):
1. **`Apex NS-Zero`** — Mid-engine wedge GT coupe
2. **`Fujiwara 86`** — Two-tone panda pop-up hatchback
3. **`Vice Redhead`** — Wide straked coastal wedge exotic
4. **`Outrun Count-X`** — Classic wedge V-wing supercar
5. **`Outatime 88`** — Brushed metallic time-machine coupe
6. **`Wangan MK-IV`** — Twin-turbo arch-wing street coupe
7. **`Bull-Wing GP1`** — Open-wheel grand prix car with aero halo, shark fin & twin-tier DRS wing

---

## Driving Zones (15 Zones)
### Default Synth Biomes (7)
1. **`Desert`** — Wireframe mesas, retro diners, neon motels, off-road cacti & tumbleweeds
2. **`Forest`** — Multi-layer evergreens, timber lodges, running deer & fallen logs
3. **`Synth City`** — Lit twilight skyline skyscrapers, roadside reflectors & urban traffic
4. **`Neon Highway`** — Endless glowing outrun expressway & roadside light rails
5. **`Red Canyon`** — Sandstone cliffs, red-rock boulders & crimson canyon sky
6. **`Starlight Coast`** — Moonlight ocean horizon, glowing shoreline & lighthouse beam
7. **`Cyber Works`** — Heavy industrial smokestacks, hazard drums & neon factory rigs

### Cities & Special Zones (8)
8. **`Miami`** — Palm avenues, art-deco pastel hotels & tropical sunset bay
9. **`Seattle`** — Observation Needle spire silhouette, evergreen skyline & rain-slick teal glow
10. **`Las Vegas`** — Desert Strip pyramid light beam, classic casino gantries & bright marquees
11. **`San Francisco`** — Suspension Golden-bridge horizon towers & Painted Ladies row houses
12. **`Mexico City`** — Victory Angel column, palace cupola & warm gold/magenta sky
13. **`Tokyo`** — Lattice red-white radio tower, dense urban towers & compact kei vans
14. **`New York City`** — Art-deco skyscraper spire, harbor torch silhouette & yellow cyber-taxis
15. **`New Vegas`** *(Rare Special Zone)* — Mojave wasteland Strip with chipped pyramid, ruined tower spire, diamond welcome sign, weathered casinos & Pip-emerald/amber glow

---

## Color Themes (20 Presets)
Selectable in **Settings -> Colors & Themes**, on the Main Menu via **Left/Right** on the 3D cassette, or mid-drive via **Cross (`X`)**:
1. `Auto by Zone`
2. `Outrun Neon`
3. `Sunset Gold`
4. `Cyber Cyan`
5. `Vapor Purple`
6. `Crimson Night`
7. `Vice`
8. `Hotline`
9. `Initial Midnight`
10. `Matrix Phosphor`
11. `Laser Lime`
12. `Monochrome CRT`
13. `Miku 01`
14. `Kasane Teto`
15. `Akita Neru`
16. `GUMI Megpoid`
17. `Kagamine 02`
18. `Megurine Luka`
19. `KAITO Ice`
20. `Custom RGB` *(custom UI Accent, Grid Neon, Sky & Sun tuning)*

---

## Night Sky Constellations (57 Total)
Two staggered time-driven celestial slots naturally fade constellations in and out against the twinkling starfield:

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

### Build (`EBOOT.PBP` + `volmon.prx`)
Requires either a local **PSPSDK** (`psp-gcc`) or **Docker** (`pspdev/pspdev` image):
```bash
./build.sh clean && ./build.sh
```

### Install to Memory Stick (`ms0:`)
1. Create `ms0:/PSP/GAME/Synthracer3000/` on your PSP Memory Stick.
2. Copy **`EBOOT.PBP`**, **`volmon.prx`** *(optional hardware volume bar PRX)*, and **`font.ttf`** into `ms0:/PSP/GAME/Synthracer3000/`.
3. Add `.mp3` albums under `ms0:/MUSIC/<Album>/` (supports optional `Part A/`, `Part B/` subfolders).
4. Optional custom `.gif` / `.png` / `.jpg` visual loops go in `ms0:/PSP/GAME/Synthracer3000/media/`.
