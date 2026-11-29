# Rivage

[English](README.md) · **Français**

Petit client de bureau pour `transmission-daemon`, en C++/Qt 6 + QML.

## Télécharger

Chaque version publiée (tag `v*`) fournit un **AppImage** dans l'onglet *Releases* de GitHub : il suffit de le rendre
exécutable (`chmod +x Rivage-*.AppImage`) puis de le lancer, sans rien installer d'autre (Qt est inclus).
La CI (`.github/workflows/build.yml`) compile, lance les tests et produit aussi l'AppImage à chaque push (onglet *Actions* → artefact).

Pour publier une version : `git tag v0.1.0 && git push origin v0.1.0`.

## Compiler

Dépendances (Arch / Fedora / Debian, les noms varient un peu) :
- Qt 6 : `qt6-base`, `qt6-declarative`, et les outils de traduction (`lrelease`) : `qt6-tools`
  (paquets `-dev` / `-devel` sur Debian/Fedora)
- `cmake`, un compilateur C++17, `gettext` (traductions du widget Plasma ; facultatif)

Sur Debian/Ubuntu/KDE neon :

    sudo apt install cmake g++ gettext qt6-base-dev qt6-declarative-dev qt6-tools-dev qt6-l10n-tools \
      qml6-module-qtquick-controls qml6-module-qtquick-layouts \
      qml6-module-qtquick-dialogs qml6-module-qtquick-window qml6-module-qtcore

Sur Arch : `sudo pacman -S cmake gettext qt6-base qt6-declarative qt6-tools`
Sur Fedora : `sudo dnf install cmake gcc-c++ gettext qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools-devel`

Puis :

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j
    ./build/rivage

Pour l'installer (menu KDE, ouverture des .torrent et des liens magnet, et le widget Plasma, voir plus bas) :

    sudo cmake --install build

Sans droits root : `cmake -S . -B build -DCMAKE_INSTALL_PREFIX=~/.local` puis `cmake --install build`
(`-DRIVAGE_INSTALL_PLASMOID=OFF` pour ne pas installer le widget).

## Tests

    cmake -S . -B build -DRIVAGE_BUILD_TESTS=ON
    cmake --build build -j
    ctest --test-dir build --output-on-failure

Formats d'affichage, règles d'ignore, modèles, choix de la langue, et le client RPC complet face à un faux démon local
(poignée de main de session, annulation d'un retrait, ajout en pause puis tri, panneau de détails…).
Les tests n'ouvrent pas de fenêtre et n'utilisent ni le vrai démon ni tes réglages.

## Connexion

Le bouton ⚙ règle l'hôte, le port (9091 par défaut) et les identifiants RPC.
Transmission ne parle qu'en HTTP : avec un démon distant, le mot de passe circule en clair. Si le démon est derrière un
reverse proxy TLS (nginx, Caddy…), cocher « Connexion chiffrée (HTTPS) » ; le certificat doit être reconnu par le système.
Si Transmission tourne dans un conteneur ou sur une autre machine, vérifie dans
son `settings.json` que `rpc-whitelist` autorise ton IP (ou `rpc-whitelist-enabled: false`
avec un mot de passe), et que le port 9091 est publié.

## Changer le style

Tout est dans `qml/Theme.qml` : couleurs, polices, arrondis, espacements.
Modifie, recompile (`cmake --build build`), relance.

Pour itérer sur le QML sans recompiler : `-DRIVAGE_DEV_QML_DIR=ON`, puis lancer avec `RIVAGE_QML_DIR` pointant sur un
dossier qui contient un sous-dossier `Rivage/` avec les `.qml`. Option réservée au développement, désactivée par défaut
(un paquet ne doit pas l'activer).

## Fonctionnalités

- Liste des torrents rafraîchie toutes les 2 s, avec progression, vitesses, ETA, ratio
- Filtres (en cours, partage, pause, erreurs) et recherche par nom (Ctrl+F)
- Pause / reprise par torrent ou pour tout
- Ajout par lien magnet, fichier .torrent (Ctrl+N), glisser-déposer, ou en argument
- Une seule fenêtre : relancer Rivage (lanceur, lien magnet, .torrent) ajoute ce qu'on lui donne à l'instance
  ouverte et la ramène au premier plan
- Retrait de la liste (✕), ou retrait + fichiers mis à la **corbeille** (clic droit) : sans confirmation, avec « Annuler »
  pendant 8 s ou Ctrl+Z (le torrent est ré-ajouté, fichiers remis en place). La corbeille n'est proposée que si le démon
  tourne sur ce PC (`localhost`, adresse de bouclage ou nom de la machine) : un démon distant peut avoir un dossier de
  téléchargement au même chemin qu'un dossier local sans rapport
- File d'attente : la liste suit l'ordre de la file de Transmission ; glisser la poignée ⋮⋮ (au survol) pour réordonner
- Fichiers décochés automatiquement à l'ajout d'un torrent (Réglages → « À l'ajout d'un torrent » ; par défaut `*.nfo`) :
  un fichier .torrent est ajouté en pause, trié, puis démarré (rien ne se télécharge avant le tri) ; un lien magnet
  doit démarrer pour recevoir ses métadonnées, il est trié dès qu'elles arrivent
- Panneau de détails (clic droit → Détails…) : fichiers (avec case « télécharger »), pairs, trackers, infos ;
  rafraîchi toutes les 5 s, et seulement l'onglet affiché
- Vitesses globales et espace disque libre dans l'en-tête
- Français ou anglais : la langue du système par défaut (anglais si elle n'est ni l'une ni l'autre), modifiable dans
  Réglages → Langue, appliquée sans redémarrer

## Traductions

Application : les textes sources sont en français (`qsTr`/`tr`), traduits dans `i18n/rivage_en.ts` ;
`i18n/rivage_fr.ts` ne contient que les formes du pluriel (`%n`). Après avoir ajouté ou modifié des textes :

    cmake --build build --target update_translations   # Qt >= 6.7 (sinon : rivage_lupdate)

puis compléter les entrées marquées `unfinished` (Qt Linguist, ou à la main). Les `.qm` sont compilés et embarqués
dans l'exécutable à la compilation.

Widget Plasma : textes sources en anglais (`i18n()`, convention KDE), traduction française dans `plasmoid/po/fr.po`,
compilée par CMake et installée dans `share/locale/fr/LC_MESSAGES/plasma_applet_org.rivage.monitor.mo`.

## Pistes pour la suite

- Mot de passe dans KWallet (aujourd'hui en clair dans `~/.config/rivage/rivage.conf`)
- Icône dans la zone de notification et notifications KDE de fin de téléchargement
- Choix du dossier à l'ajout
- Icônes Breeze à la place des glyphes (`icon.name` dans `IconButton.qml`)

## Widget Plasma (plasmoid)

`plasmoid/org.rivage.monitor` : débit de réception, courbe, et un seul bouton
contextuel (pause si des torrents sont actifs, reprise si tout est en pause).
Le clic sur le fond ouvre l'application. Les réglages (hôte, port, HTTPS, identifiants)
se font dans la configuration du widget.

`cmake --install` le copie dans `<prefix>/share/plasma/plasmoids/` ; puis relancer plasmashell
(`systemctl --user restart plasma-plasmashell`). À la main : `kpackagetool6 --type Plasma/Applet --install
plasmoid/org.rivage.monitor` (`--upgrade` pour une mise à jour ; les traductions ne sont alors pas installées).

Le widget doit rester un paquet autonome : `Sparkline.qml` y existe donc en deux copies identiques
(`qml/` et `plasmoid/…/contents/ui/`), dont un test vérifie qu'elles ne divergent pas.

Le script d'ouverture cherche `rivage` dans le `PATH`, puis dans `~/.local/bin`, `/usr/local/bin` et `/usr/bin`.
Dépendances d'exécution : `qdbus6`, `systemd-run`.

## Licence

GPL-3.0-or-later, voir [LICENSE](LICENSE). Chaque fichier source porte un en-tête SPDX
(`SPDX-License-Identifier: GPL-3.0-or-later`).
