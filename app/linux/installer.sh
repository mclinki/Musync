#!/bin/sh
# Installe Musync pour cet utilisateur et l'ajoute au menu des applications. `./installer.sh retire` l'enlève.
set -e
id=com.musync.musync2; ici=$(cd "$(dirname "$0")" && pwd); d=${XDG_DATA_HOME:-$HOME/.local/share}
but=$d/musync-appli; menu=$d/applications/$id.desktop; icone=$d/icons/hicolor/256x256/apps/$id.png
if [ "$1" = retire ]; then
  rm -rf "$but"; rm -f "$menu" "$icone"; echo "Musync est retiré. Réglages et listes gardés."; exit 0
fi
[ "$ici" = "$but" ] && { echo "Musync est déjà installé ici."; exit 0; }
[ -x "$ici/musync2" ] || { echo "musync2 est introuvable à côté de ce fichier."; exit 1; }
rm -rf "$but.neuf"; mkdir -p "$but.neuf" "$(dirname "$menu")" "$(dirname "$icone")"
cp -r "$ici/musync2" "$ici/lib" "$ici/data" "$ici/musync.png" "$ici/installer.sh" "$but.neuf/"
rm -rf "$but"; mv "$but.neuf" "$but"; cp "$but/musync.png" "$icone"
cat > "$menu" <<F
[Desktop Entry]
Type=Application
Name=Musync
Comment=La même musique, au même instant, sur plusieurs appareils
Exec="$but/musync2"
Icon=$id
Terminal=false
Categories=AudioVideo;Audio;Player;
StartupWMClass=$id
F
update-desktop-database "$d/applications" 2>/dev/null || true
gtk-update-icon-cache -q -t "$d/icons/hicolor" 2>/dev/null || true
echo "Musync est installé : cherche-le dans tes applications."
