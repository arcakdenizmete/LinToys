# LinToys

**LinToys** is a native Linux counterpart to **Wintoys**, powered by a **pure C system core** (`src/sysinfo.c`) with **both GTK3 (Pure C)** and **Qt6** frontends — featuring a top-center **Dynamic Island** pill.

## Signature Dynamic Island UX
- **Top-center Dynamic Island**: Floats cleanly at the top center of your screen showing live `CPU%` and `RAM%` telemetry.
- **Click the Dynamic Island**: Smoothly expands/collapses the full 6-section Wintoys-style Linux control center.
- **Click the Red Circle (`#FF3B30`) on the Dynamic Island**: Immediately closes LinToys cleanly.

## Two Native Frontends (Same Pure C Core)
- **`lintoys`** (`make` / `make gtk`): 100% Pure C + GTK3 (`src/main.c` + `src/sysinfo.c`).
- **`lintoys-qt`** (`make qt`): Native Qt6 Widgets frontend (`src/main_qt.cpp` + `src/sysinfo.c`) for KDE Plasma & Qt desktops.

## Features (All 6 Wintoys Sections)
1. **Home** — Live CPU, RAM/Swap, Root Storage, Network I/O, OS/Kernel/Desktop/CPU/IP/Uptime/Battery overview, and quick DNS flush.
2. **Apps** — Browse, search, and launch installed Linux applications (System, User, Flatpak, Snap).
3. **Services** — Inspect `systemd` units and Start / Restart / Stop services (with `pkexec` elevation).
4. **Boost** — Switch power profiles (`powerprofilesctl`), tune `vm.swappiness`, and toggle `~/.config/autostart` startup apps.
5. **Health** — Measure and clear User Trash & Thumbnail Cache, flush DNS (`resolvectl`), and check failed `systemd` units.
6. **Tweaks** — GNOME/GTK dark mode, clock seconds, animations, recent files privacy (`gsettings`), and firewall status (`firewalld`/`ufw`).

## Build & Run

### Dependencies
- **Fedora / RHEL**: `sudo dnf install gcc gcc-c++ make pkgconf-pkg-config gtk3-devel qt6-qtbase-devel`
- **Ubuntu / Debian**: `sudo apt install build-essential pkg-config libgtk-3-dev qt6-base-dev`
- **Arch Linux**: `sudo pacman -S base-devel pkgconf gtk3 qt6-base`

### Compile
```bash
# Pure C + GTK3
make
./lintoys

# Qt6 frontend (links against the same C core)
make qt
./lintoys-qt

# Or compile both at once
make both
```

## Companion Project
Looking for Android? Check out **AndToys** (100% Pure Java).

## License
MIT
