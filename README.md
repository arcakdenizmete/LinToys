# LinToys

**LinToys** is a native Linux counterpart to **Wintoys**, powered by a **pure C system core** (`src/sysinfo.c`) with **both GTK3 (Pure C)** and **Qt6** frontends — featuring a top-center **Dynamic Island** pill.

## Signature Dynamic Island UX
- **Top-center Dynamic Island**: Floats cleanly at the top center of your screen showing live `CPU%` and `RAM%` telemetry.
- **Click the Dynamic Island**: Smoothly expands/collapses the full 6-section Wintoys-style Linux control center.
- **Click the Red Circle (`#FF3B30`) on the Dynamic Island**: Immediately closes LinToys cleanly.

## Full Wintoys Feature Parity (All 6 Sections)
1. **Home** — Dynamic **Health Score (0–100)**, live CPU/RAM/Swap/Disk/Network telemetry, GPU detection (`lspci`), OS/Kernel/Desktop/IP/Uptime/Battery specs, DNS Flush, Drop RAM Caches, and Update Check.
2. **Apps** — Search, launch, and uninstall Linux apps (System, User, Flatpak, Snap).
3. **Services** — Inspect `systemd` units, filter **"Optional only"** background services, and Start / Restart / Stop / **Enable Boot / Disable Boot**.
4. **Boost** — **Ultimate Performance** power plans (`powerprofilesctl`), **CPU Governor** (`powersave` / `schedutil` / `performance`), **GameMode** status, **Virtual Memory** (`vm.swappiness` & `vm.vfs_cache_pressure`), and Startup Apps (`~/.config/autostart`).
5. **Health** — User Trash & Thumbnail Cache cleaner, **Verify Packages (Linux SFC)** (`rpm`/`dpkg`/`pacman`), **SSD TRIM (`fstrim`)**, **Journald Log Vacuum**, **Package Cache Clean**, **Rebuild Icon & Thumbnail Cache**, **Check System Updates**, and failed `systemd` unit scanner.
6. **Tweaks** — Dark Mode, Clock Seconds, Animations, **Hot Corners**, **Flat Mouse Acceleration (Gaming)**, **Show Hidden Files**, **Recent Files & Crash Telemetry Privacy**, Firewall status, and **Configuration Profiles (Export / Restore)**.
7. **Editor** — Built-in text & config file editor (Open / Edit / Save).
8. **Media & YouTube** — Master volume control (`wpctl`/`pactl`/`amixer` slider, `-10%`, `+10%`, Mute) + **YouTube Client Emulator** (`android`/`ios`/`web` InnerTube client via `mpv`/`yt-dlp`/`ffplay`) for **Watch Video** and **Play Audio Only**.
9. **Games** — Built-in mini-games: **Tic-Tac-Toe (XOX vs CPU)**, **Number Guess (1–100)**, and **Reaction Speed Test**.

## Two Native Frontends (Same Pure C Core)
```bash
# Pure C + GTK3
make
./lintoys

# Qt6 frontend (links against the same C core)
make qt
./lintoys-qt

# Compile both
make both
```

## Companion Project
Looking for Android? Check out **AndToys** (100% Pure Java): https://github.com/arcakdenizmete/AndToys

## License
MIT
