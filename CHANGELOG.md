# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/)
and the project uses [Semantic Versioning](https://semver.org/).

To release: update the version in `CMakeLists.txt`, `plasmoid/*/metadata.json` and the `<releases>` of the AppStream
file (a test checks that they agree), move the "Unreleased" entries below, then tag `vX.Y.Z`.

## [Unreleased]

## [0.1.0] - 2026-12-05

First public release.

- Qt 6 / QML client for transmission-daemon: torrent list with progress, speeds, ETA and ratio, filters and search,
  pause and resume, queue reordering, magnet links, .torrent files and drag and drop.
- Files matching user patterns (default `*.nfo`) are unchecked when a torrent is added.
- Removal with undo, and optional move to the trash for a local daemon.
- Details panel with files, peers, trackers and information.
- English and French interface, following the system language.
- HTTPS option for a daemon behind a TLS reverse proxy.
- RPC password kept in the desktop secret store (QtKeychain) when available, otherwise in a settings file readable by
  its owner only.
- Optional Plasma widget with the download speed and a pause/resume button.
- AppImage built by CI for every tagged release.

[Unreleased]: https://github.com/gautierlabarre/rivage/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/gautierlabarre/rivage/releases/tag/v0.1.0
