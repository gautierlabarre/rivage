# Rivage

Petit client de bureau pour `transmission-daemon`, en C++/Qt 6 + QML.

## Compiler

Dépendances (Arch / Fedora / Debian, les noms varient un peu) :
- Qt 6 : `qt6-base`, `qt6-declarative` (paquets `-dev` / `-devel` sur Debian/Fedora)
- `cmake`, un compilateur C++17

Sur Debian/Ubuntu/KDE neon :

    sudo apt install cmake g++ qt6-base-dev qt6-declarative-dev \
      qml6-module-qtquick-controls qml6-module-qtquick-layouts \
      qml6-module-qtquick-dialogs qml6-module-qtquick-window qml6-module-qtcore

Sur Arch : `sudo pacman -S cmake qt6-base qt6-declarative`
Sur Fedora : `sudo dnf install cmake gcc-c++ qt6-qtbase-devel qt6-qtdeclarative-devel`

Puis :

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j
    ./build/rivage

Pour l'installer (menu KDE, ouverture des .torrent et des liens magnet) :

    sudo cmake --install build

## Connexion

Le bouton ⚙ règle l'hôte, le port (9091 par défaut) et les identifiants RPC.
Si Transmission tourne dans un conteneur ou sur une autre machine, vérifie dans
son `settings.json` que `rpc-whitelist` autorise ton IP (ou `rpc-whitelist-enabled: false`
avec un mot de passe), et que le port 9091 est publié.

## Changer le style

Tout est dans `qml/Theme.qml` : couleurs, polices, arrondis, espacements.
Modifie, recompile (`cmake --build build`), relance.

## Ce que fait le prototype

- Liste des torrents rafraîchie toutes les 2 s, avec progression, vitesses, ETA, ratio
- Filtres (en cours, partage, pause, erreurs) et recherche par nom (Ctrl+F)
- Pause / reprise par torrent ou pour tout
- Ajout par lien magnet, fichier .torrent (Ctrl+N), glisser-déposer, ou en argument
- Suppression avec option « supprimer aussi les fichiers »
- Vitesses globales et espace disque libre dans l'en-tête

## Pistes pour la suite

- Mot de passe dans KWallet (aujourd'hui en clair dans `~/.config/rivage/rivage.conf`)
- Icône dans la zone de notification et notifications KDE de fin de téléchargement
- Panneau de détails (fichiers, pairs, trackers) et choix du dossier à l'ajout
- Icônes Breeze à la place des glyphes (`icon.name` dans `IconButton.qml`)

## Widget Plasma (plasmoid)

`plasmoid/org.rivage.monitor` : débit de réception, courbe, et un seul bouton
contextuel (pause si des torrents sont actifs, reprise si tout est en pause).
Le clic sur le fond ouvre l'application. Les réglages (hôte, port, identifiants)
se font dans la configuration du widget.

    kpackagetool6 --type Plasma/Applet --install plasmoid/org.rivage.monitor
    # mise à jour : remplacer --install par --upgrade, puis relancer plasmashell
    #   systemctl --user restart plasma-plasmashell

Dépendances d'exécution du script d'ouverture : `qdbus6`, `systemd-run`.
