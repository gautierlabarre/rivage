# Rivage

A small desktop client for `transmission-daemon`, written in C++/Qt 6 + QML, with a KDE Plasma widget.

![Rivage downloading the Arch Linux ISO](docs/screenshot.png)

## Download

Every release (tag `v*`) ships an **AppImage** in the GitHub *Releases* tab: make it executable
(`chmod +x Rivage-*.AppImage`) and run it, nothing else to install (Qt is bundled).
The CI (`.github/workflows/build.yml`) builds, runs the tests and also produces the AppImage on every push
(*Actions* tab → artifact).

To publish a release: `git tag v0.1.0 && git push origin v0.1.0`.

## Building

Dependencies (Arch / Fedora / Debian, names vary a little):
- Qt 6.6 or later: `qt6-base`, `qt6-declarative`, and the translation tools (`lrelease`): `qt6-tools`
  (`-dev` / `-devel` packages on Debian/Fedora)
- QtKeychain for Qt 6, to keep the RPC password in KWallet / GNOME Keyring (recommended; without it the password
  is stored in the settings file, readable by your user only)
- `cmake`, a C++17 compiler, `gettext` (Plasma widget translations; optional)

On Debian/Ubuntu/KDE neon:

    sudo apt install cmake g++ gettext qt6-base-dev qt6-declarative-dev qt6-tools-dev qt6-l10n-tools qtkeychain-qt6-dev \
      qml6-module-qtquick-controls qml6-module-qtquick-layouts \
      qml6-module-qtquick-dialogs qml6-module-qtquick-window qml6-module-qtcore

On Arch: `sudo pacman -S cmake gettext qt6-base qt6-declarative qt6-tools qtkeychain-qt6`
On Fedora: `sudo dnf install cmake gcc-c++ gettext qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools-devel qtkeychain-qt6-devel`

Then:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j
    ./build/rivage

To install it (application menu, opening .torrent files and magnet links, and the Plasma widget, see below):

    sudo cmake --install build

Without root: `cmake -S . -B build -DCMAKE_INSTALL_PREFIX=~/.local` then `cmake --install build`
(`-DRIVAGE_INSTALL_PLASMOID=OFF` to skip the widget).

## Tests

    cmake -S . -B build -DRIVAGE_BUILD_TESTS=ON
    cmake --build build -j
    ctest --test-dir build --output-on-failure

Display formats, ignore rules, models, language selection, and the full RPC client against a fake local daemon
(session handshake, undoing a removal, paused add then file filtering, details panel…).
The tests open no window and touch neither a real daemon nor your settings.

## Connection

The ⚙ button sets the host, port (9091 by default) and RPC credentials.
Transmission only speaks HTTP: with a remote daemon, the password travels in clear text. If the daemon sits behind a
TLS reverse proxy (nginx, Caddy…), tick "Encrypted connection (HTTPS)"; the certificate must be trusted by the system.
If Transmission runs in a container or on another machine, check in its `settings.json` that `rpc-whitelist` allows
your IP (or `rpc-whitelist-enabled: false` with a password), and that port 9091 is published.

The password is kept in the desktop's secret store (KWallet, GNOME Keyring…) when Rivage is built with QtKeychain and
one is running. Otherwise it goes to `~/.config/rivage/rivage.conf`, which Rivage restricts to your user (mode 0600).
A password saved there by an older version moves to the secret store on the next start.
The Plasma widget keeps its own copy of the connection settings, password included, in Plasma's configuration.

## Changing the look

Everything is in `qml/Theme.qml`: colours, fonts, corner radii, spacing.
Edit, rebuild (`cmake --build build`), restart.

To iterate on the QML without rebuilding: configure with `-DRIVAGE_DEV_QML_DIR=ON`, then run with `RIVAGE_QML_DIR`
pointing to a directory containing a `Rivage/` subdirectory with the `.qml` files. Development only, off by default
(a package must not enable it).

## Features

- Torrent list refreshed every 2 s, with progress, speeds, ETA, ratio
- Filters (downloading, seeding, paused, errors) and search by name (Ctrl+F)
- Pause / resume per torrent or all at once
- Add by magnet link, .torrent file (Ctrl+N), drag and drop, or as a command-line argument
- Single window: launching Rivage again (launcher, magnet link, .torrent) hands what it was given to the running
  instance and brings it to the front
- Remove from the list (✕), or remove + move files to the **trash** (right click): no confirmation, but "Undo" for 8 s
  or Ctrl+Z (the torrent is re-added, files are put back). The trash is only offered when the daemon runs on this
  computer (`localhost`, a loopback address or this machine's name): a remote daemon may have a download directory at
  the same path as an unrelated local one
- Queue: the list follows Transmission's queue order; drag the ⋮⋮ handle (on hover) to reorder
- Files automatically unchecked when a torrent is added (Settings → "When adding a torrent"; `*.nfo` by default):
  a .torrent file is added paused, filtered, then started (nothing downloads before filtering); a magnet link has to
  start to receive its metadata, and is filtered as soon as they arrive
- Details panel (right click → Details…): files (with a "download" checkbox), peers, trackers, info;
  refreshed every 5 s, only for the visible tab
- Global speeds and free disk space in the header
- English or French: the system language by default (English if it is neither), can be changed in
  Settings → Language, applied without restarting

## Translations

Application: source strings are in English (`qsTr`/`tr`), translated in `i18n/rivage_fr.ts`;
`i18n/rivage_en.ts` only holds the English plural forms (`%n`). After adding or changing strings:

    cmake --build build --target update_translations   # Qt >= 6.7 (otherwise: rivage_lupdate)

then fill in the entries marked `unfinished` (Qt Linguist, or by hand). The `.qm` files are compiled and embedded in
the executable at build time.

Plasma widget: source strings in English (`i18n()`, the KDE convention), French translation in `plasmoid/po/fr.po`,
compiled by CMake and installed as `share/locale/fr/LC_MESSAGES/plasma_applet_io.github.gautierlabarre.rivage.monitor.mo`.

## Ideas for later

- System tray icon and KDE notifications when a download finishes
- Choosing the folder when adding
- Breeze icons instead of glyphs (`icon.name` in `IconButton.qml`)

## Plasma widget (plasmoid)

`plasmoid/io.github.gautierlabarre.rivage.monitor`: download speed, graph, and a single contextual button
(pause if torrents are active, resume if everything is paused).
Clicking the background opens the application. Settings (host, port, HTTPS, credentials)
are in the widget configuration.

`cmake --install` copies it to `<prefix>/share/plasma/plasmoids/`; then restart plasmashell
(`systemctl --user restart plasma-plasmashell`). By hand: `kpackagetool6 --type Plasma/Applet --install
plasmoid/io.github.gautierlabarre.rivage.monitor` (`--upgrade` to update; translations are then not installed).

The widget must stay a self-contained package: `Sparkline.qml` therefore exists in two identical copies
(`qml/` and `plasmoid/…/contents/ui/`), and a test checks they do not diverge.

The launcher script looks for `rivage` in `PATH`, then in `~/.local/bin`, `/usr/local/bin` and `/usr/bin`.
Runtime dependencies: `qdbus6`, `systemd-run`.

## Contributing and security

See [CONTRIBUTING.md](CONTRIBUTING.md) (English only, except for the French translation) and
[SECURITY.md](SECURITY.md) for private vulnerability reports. Changes per release: [CHANGELOG.md](CHANGELOG.md).
`rivage --version` prints the version.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). Each source file carries an SPDX header
(`SPDX-License-Identifier: GPL-3.0-or-later`).
