# Contributing

Thanks for helping. Bug reports, translations and patches are welcome.

## Language

Everything in the repository is in **English**: code, comments, commit messages, pull requests and issues.
The only French is the French translation of the interface (`i18n/rivage_fr.ts`, `plasmoid/po/fr.po`) and the
`[fr]` entries of the desktop and AppStream files.

## Building and testing

See the README for dependencies. In short:

    cmake -S . -B build -DRIVAGE_BUILD_TESTS=ON
    cmake --build build -j
    ctest --test-dir build --output-on-failure

Qt 6.6 or later is required. The tests open no window and never touch a real daemon or your settings.
Please add or update a test for any behaviour you change; `tests/fakedaemon.h` is a fake RPC daemon for that.

## Translations

Source strings in `qsTr()` / `tr()` are English. To add or fix a translation, update the `.ts` files with
`cmake --build build --target update_translations` (Qt 6.7 or later, otherwise run `lupdate` by hand) and fill in the
entries marked `unfinished`. Plasma widget strings use `i18n()` and live in `plasmoid/po/<lang>.po`.
To add a language, also add it to `Language::supportedLanguages()` and to the language selector in
`qml/SettingsDialog.qml`.

## Pull requests

- One topic per pull request, with a short description of what changes and why.
- Commit messages: a short imperative summary line ("Add …", "Fix …"), then a body if the reason is not obvious.
- New files carry the SPDX header used elsewhere (`GPL-3.0-or-later`).
- Do not commit local settings or credentials.
- CI builds the AppImage and runs the tests; it must be green.

## Versions and releases

The version lives in `CMakeLists.txt`; `CHANGELOG.md` describes the release steps.

## Reporting security problems

Not in a public issue: see [SECURITY.md](SECURITY.md).
