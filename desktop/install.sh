#!/usr/bin/env bash
# Instala ícone, atalho no menu e início automático do LinuxLink (somente no $HOME).
# Uso: ./install.sh [--no-autostart]   |   desfazer: ./install.sh --uninstall
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
BIN="$DIR/build/linuxlink"
ICON="$HOME/.local/share/icons/hicolor/scalable/apps/linuxlink.svg"
APP="$HOME/.local/share/applications/linuxlink.desktop"
AUTO="$HOME/.config/autostart/linuxlink.desktop"

if [ "$1" = "--uninstall" ]; then
  rm -f "$ICON" "$APP" "$AUTO"
  gtk-update-icon-cache -q "$HOME/.local/share/icons/hicolor" 2>/dev/null || true
  update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
  echo "Removido."; exit 0
fi

mkdir -p "$(dirname "$ICON")" "$(dirname "$APP")"
cp "$DIR/packaging/linuxlink.svg" "$ICON"
cat > "$APP" <<DESK
[Desktop Entry]
Type=Application
Name=LinuxLink
Comment=Conecte seu celular Android ao Linux
Exec=$BIN
Icon=linuxlink
Terminal=false
Categories=Utility;
StartupWMClass=linuxlink
DESK
if [ "$1" != "--no-autostart" ]; then
  mkdir -p "$(dirname "$AUTO")"
  sed "s|^Exec=.*|Exec=$BIN --minimized|" "$APP" > "$AUTO"
  echo "X-GNOME-Autostart-enabled=true" >> "$AUTO"
fi
gtk-update-icon-cache -q "$HOME/.local/share/icons/hicolor" 2>/dev/null || true
update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
echo "Instalado: $APP ${AUTO:+e autostart}"
