# LinuxLink

**English** · [Português](#português) · [Español](#español)

Link Android phones and tablets to a Linux PC (KDE Plasma) over your local network, similar to "Link to Windows". No USB debugging, no developer mode, no account.

> Both apps are available in English, Portuguese and Spanish, following your system language.
>
> This is a vibe-coded project, shared as is. Read the code before trusting it with your data.

## Features

- Phone notifications on the PC: reply, dismiss, mute per app
- SMS: read and send; calls: answer, reject, dial
- Photos: browse and download
- File transfer in both directions, including from the file manager's context menu
- Automatic clipboard sync for text and images
- Screen mirroring with mouse and keyboard control
- Use the phone or tablet as a second monitor, with touch and pen
- Several devices paired at once

## Screenshots

> The screenshots show the Portuguese interface. The apps also come in English and Spanish.

### Second screen

The phone works as an extra monitor. Here it shows KDE's display settings, where it appears as a virtual output next to the two physical monitors.

<img src="docs/screenshots/second-screen.jpg" alt="A phone held in front of a monitor, working as a second screen" width="800">

### Home

On the PC: paired devices, connection type, battery and shortcuts. On the phone: connection status and the main actions.

<p>
  <img src="docs/screenshots/pc-home.png" alt="Home page of the PC app with one connected phone" width="600">
  <img src="docs/screenshots/android-home.png" alt="Android app connected to the PC" width="220">
</p>

### Notifications

Phone notifications show up on the PC, where you can dismiss them or mute an app.

<img src="docs/screenshots/notifications.png" alt="Notifications page with one phone notification" width="600">

### Sending files

Drag files onto the window, or right-click a file and choose "Send to phone".

<p>
  <img src="docs/screenshots/files.png" alt="Files page after sending a file" width="600">
  <img src="docs/screenshots/context-menu.png" alt="File context menu with the Send to phone entry" width="220">
</p>

### Screen mirroring

The phone screen in a window on the PC, controlled with mouse and keyboard.

<img src="docs/screenshots/mirroring.png" alt="Phone screen mirrored in a PC window" width="300">

## Requirements

- **PC:** Linux with KDE Plasma on Wayland, Qt 6.5 or newer
- **Device:** Android 8.0 or newer
- Both on the same local network

Tested with a Galaxy S24+ and a CachyOS PC. Other devices and distributions may need adjustments.

## Install on the PC

Needs KDE Plasma 6 on Wayland. Download the package for your distribution from the [releases page](https://github.com/GGSuave/linux-link/releases):

| Distribution | Install |
|---|---|
| Debian 13 | `sudo apt install ./linuxlink_*_debian13.deb` |
| Ubuntu / Kubuntu 26.04 | `sudo apt install ./linuxlink_*_ubuntu2604.deb` |
| Fedora KDE | `sudo dnf install ./linuxlink-*.rpm` |
| Arch / CachyOS | `sudo pacman -U ./linuxlink-*.pkg.tar.zst` |

LinuxLink then starts on login; to start it right away, open it from the application menu. Then:

- Enable device discovery: `sudo systemctl enable --now avahi-daemon`
- With `firewalld`: `sudo firewall-cmd --permanent --add-service=linuxlink && sudo firewall-cmd --reload`
- Optional, for touch and pen on the second screen: `sudo cp /usr/share/linuxlink/60-linuxlink-uinput.rules /etc/udev/rules.d/ && sudo udevadm control --reload && sudo udevadm trigger`. This lets any program in your session simulate input.
- On Fedora, screen mirroring needs the full FFmpeg from [RPM Fusion](https://rpmfusion.org/).

### Build from source

Package names below are for Arch-based distributions.

Build dependencies:

    sudo pacman -S --needed base-devel cmake ninja pkgconf qt6-base qt6-declarative qt6-websockets qt6-multimedia qt6-tools kguiaddons gstreamer gst-plugins-base-libs

Runtime dependencies:

    sudo pacman -S --needed openssl avahi libkscreen xdg-desktop-portal-kde gst-plugin-pipewire gst-plugins-bad-libs gst-libav

Optional:

- `gst-plugins-ugly`: second screen on PCs without an NVIDIA GPU
- `android-tools`: connection over USB cable (only if USB debugging is already on)

Build and install into your home directory:

    git clone https://github.com/GGSuave/linux-link.git
    cd linux-link
    cmake -S desktop -B desktop/build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build desktop/build
    desktop/install.sh            # undo with: desktop/install.sh --uninstall

`install.sh` also starts LinuxLink on login; pass `--no-autostart` to skip that.

System setup:

- Enable device discovery: `sudo systemctl enable --now avahi-daemon`
- If you use a firewall, allow TCP port 48484 from your local network, for example `sudo ufw allow from 192.168.0.0/24 to any port 48484 proto tcp`
- For touch and pen on the second screen, your user needs write access to `/dev/uinput`

## Install on Android

1. Download `LinuxLink.apk` from the [releases page](https://github.com/GGSuave/linux-link/releases) and open it. Allow installs from that source if asked.
2. On the PC, click **Add device**.
3. In the app, tap **Scan the PC's QR code**.
4. Turn on what you want under **To enable**.

Android may block some permissions for apps installed outside a store. If it does, go to **Settings › Apps › LinuxLink › ⋮ › Allow restricted settings** and try again.

## Permissions and privacy

The app talks only to your paired PC, over an encrypted connection (TLS with the certificate pinned through the QR code). There are no external servers and no telemetry.

| Permission | Used for |
|---|---|
| Notification access | showing notifications on the PC and staying connected in the background |
| SMS and contacts | reading and sending SMS from the PC |
| Phone and call log | handling calls from the PC |
| Photos | browsing your photos on the PC |
| Camera | scanning the pairing QR code |
| Accessibility | controlling the device while mirroring, and sending what you copy to the PC |
| Display over other apps | opening mirroring or second screen from the PC |

A paired PC has broad access to your device. Pair only computers you trust. Pairing data on the PC is stored in `~/.config/linuxlink/`.

## Known limitations

- SMS, calls and the second screen work with one device at a time.
- SMS does not include MMS or RCS.
- Android does not let background apps read the clipboard. LinuxLink uses Accessibility to notice a copy (a "Copy" button or a "copied" message, in English, Portuguese or Spanish), so some apps may be missed. Opening LinuxLink sends the current clipboard.

## Build the Android app

Needs JDK 17 or 21 and the Android SDK (`platforms;android-35`, `build-tools;35.0.0`), with `ANDROID_HOME` set.

    cd android && ./gradlew assembleRelease
    # android/app/build/outputs/apk/release/app-release.apk

Without a signing key of your own, the APK is signed with your Android debug key. To use your own, create `~/.android/linuxlink-signing.properties` with `storeFile`, `storePassword`, `keyAlias` and `keyPassword`. An app signed with a different key cannot update an installed one: uninstall it first and pair again.

## Contact

Questions, bugs or ideas: open an [issue](https://github.com/GGSuave/linux-link/issues) or find me on Discord: `ggsuave`.

## License

[MIT](LICENSE). Includes [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki (MIT).

---

## Português

Conecta celulares e tablets Android a um PC Linux (KDE Plasma) pela rede local, no estilo do "Vincular ao Windows". Sem depuração USB, sem modo desenvolvedor e sem conta. É um projeto feito com vibe coding, disponibilizado como está.

[Ver capturas de tela](#screenshots).

**O que faz:** notificações no PC, SMS e ligações, fotos, envio de arquivos, área de transferência compartilhada, espelhamento com controle, segunda tela com toque e caneta, vários aparelhos pareados.

**Requisitos:** KDE Plasma no Wayland e Android 8.0 ou mais novo, na mesma rede. Testado com um Galaxy S24+ e um PC com CachyOS.

**Instalação no PC:** instale as dependências e siga os comandos de [Install on the PC](#install-on-the-pc).

**Instalação no Android:**

1. Baixe o `LinuxLink.apk` na [página de releases](https://github.com/GGSuave/linux-link/releases) e abra o arquivo.
2. No PC, clique em **Adicionar aparelho**.
3. No app, toque em **Ler QR code do PC**.
4. Ative o que quiser em **Para ativar**. Se o Android bloquear: **Configurações › Apps › LinuxLink › ⋮ › Permitir configurações restritas**.

**Privacidade:** o app só conversa com o PC pareado, por conexão criptografada. Não há servidores externos nem telemetria. O PC pareado tem acesso amplo ao aparelho, então pareie só computadores de confiança.

**Limites:** SMS, ligações e segunda tela funcionam com um aparelho por vez; SMS não inclui MMS nem RCS.

**Contato:** abra uma [issue](https://github.com/GGSuave/linux-link/issues) ou me chame no Discord: `ggsuave`.

---

## Español

Conecta teléfonos y tabletas Android a un PC con Linux (KDE Plasma) por la red local, al estilo de "Enlace Móvil" de Windows. Sin depuración USB, sin modo desarrollador y sin cuenta. Es un proyecto hecho con vibe coding y se ofrece tal cual.

> Las aplicaciones están en inglés, portugués y español, según el idioma del sistema.

[Ver capturas de pantalla](#screenshots) (interfaz en portugués).

**Funciones:** notificaciones en el PC, SMS y llamadas, fotos, envío de archivos, portapapeles compartido, duplicación de pantalla con control, segunda pantalla con tacto y lápiz, varios dispositivos vinculados.

**Requisitos:** KDE Plasma en Wayland y Android 8.0 o superior, en la misma red. Probado con un Galaxy S24+ y un PC con CachyOS.

**Instalación en el PC:** instala las dependencias y sigue los comandos de [Install on the PC](#install-on-the-pc).

**Instalación en Android:**

1. Descarga `LinuxLink.apk` desde la [página de releases](https://github.com/GGSuave/linux-link/releases) y abre el archivo.
2. En el PC, haz clic en **Añadir dispositivo**.
3. En la app, toca **Escanear el QR del PC**.
4. Activa lo que quieras en **Por activar**. Si Android lo bloquea: **Ajustes › Aplicaciones › LinuxLink › ⋮ › Permitir ajustes restringidos**.

**Privacidad:** la app solo se comunica con el PC vinculado, mediante una conexión cifrada. No hay servidores externos ni telemetría. El PC vinculado tiene amplio acceso al dispositivo: vincula solo equipos de confianza.

**Limitaciones:** SMS, llamadas y segunda pantalla funcionan con un dispositivo a la vez; los SMS no incluyen MMS ni RCS.

**Contacto:** abre un [issue](https://github.com/GGSuave/linux-link/issues) o escríbeme por Discord: `ggsuave`.
