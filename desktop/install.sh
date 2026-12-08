#!/usr/bin/env bash
# Instala ícone, atalho no menu, menu de contexto e início automático do LinuxLink (somente no $HOME).
# Uso: ./install.sh [--no-autostart]   |   desfazer: ./install.sh --uninstall
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
BUILT="$DIR/build/linuxlink"
BIN="$HOME/.local/bin/linuxlink"
ICON="$HOME/.local/share/icons/hicolor/scalable/apps/linuxlink.svg"
APP="$HOME/.local/share/applications/linuxlink.desktop"
AUTO="$HOME/.config/autostart/linuxlink.desktop"
MENU="$HOME/.local/share/kio/servicemenus/linuxlink.desktop"

if [ "$1" = "--uninstall" ]; then
  rm -f "$ICON" "$APP" "$AUTO" "$MENU" "$BIN"
  gtk-update-icon-cache -q "$HOME/.local/share/icons/hicolor" 2>/dev/null || true
  update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
  echo "Removido."; exit 0
fi

[ -x "$BUILT" ] || { echo "Compile antes: cmake -S $DIR -B $DIR/build && cmake --build $DIR/build"; exit 1; }
mkdir -p "$(dirname "$ICON")" "$(dirname "$APP")" "$(dirname "$BIN")"
install -m755 "$BUILT" "$BIN"
cp "$DIR/packaging/linuxlink.svg" "$ICON"
cat > "$APP" <<DESK
[Desktop Entry]
Type=Application
Name=LinuxLink
Comment=Connect your Android phone to Linux
Comment[pt]=Conecte seu celular Android ao Linux
Comment[es]=Conecta tu teléfono Android a Linux
Exec=$BIN
Icon=linuxlink
Terminal=false
Categories=Utility;
StartupWMClass=linuxlink
DESK
# "Send to phone" no menu de contexto (o KDE exige o arquivo executável)
mkdir -p "$(dirname "$MENU")"
cat > "$MENU" <<DESK
[Desktop Entry]
Type=Service
MimeType=all/allfiles;
Actions=enviar;
X-KDE-Priority=TopLevel

[Desktop Action enviar]
Name=Send to phone
Name[pt]=Enviar para o celular
Name[es]=Enviar al teléfono
Icon=linuxlink
Exec="$BIN" --send %F
DESK
chmod +x "$MENU"
if [ "$1" != "--no-autostart" ]; then
  mkdir -p "$(dirname "$AUTO")"
  sed "s|^Exec=.*|Exec=$BIN --minimized|" "$APP" > "$AUTO"
  echo "X-GNOME-Autostart-enabled=true" >> "$AUTO"
fi
gtk-update-icon-cache -q "$HOME/.local/share/icons/hicolor" 2>/dev/null || true
update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
echo "Instalado: $BIN"
