# LinuxLink

**English** · [Português](#português) · [Español](#español)

Link Android phones and tablets to a Linux PC (KDE Plasma) over your local network, similar to "Link to Windows". No USB debugging, no developer mode, no account.

> Both apps are available in English, Portuguese and Spanish, following your system language.
>
> **About the code:** this is a vibe-coded project. The code was written by AI and **no human has reviewed it**, and it has not had a security audit. It has been tested by using it, which shows that the features work, not that the code is free of bugs or security flaws.
>
> LinuxLink is not meant to collect your data: it is designed to talk only to your paired PC on your local network, with no external servers and no telemetry. Still, it asks for sensitive permissions (SMS, calls, photos, Accessibility), so enable only what you will use. The code is open: reviews and [reports](https://github.com/GGSuave/linux-link/issues) are very welcome.

## Features

- Phone notifications on the PC: reply, dismiss, mute per app; choose which apps send them and whether only with the screen off
- Follows the phone's Do Not Disturb: while it is on, notifications are only listed on the PC, with no pop-up
- The PC's wallpaper shows up in the Android app
- Pair the phone with several PCs and switch between them
- SMS: read and send; calls: answer, reject, dial
- Photos: browse and download
- File transfer in both directions, including from the file manager's context menu
- Share from the phone to the PC: pick which PC, then save the files or only copy them to the PC's clipboard
- "Copy to PC" in the menu of selected text on the phone
- Clipboard sync for text and images: automatic from the PC to the phone
- Screen mirroring with mouse and keyboard control
- Use the phone or tablet as a second monitor, with touch and pen
- Several devices paired at once

## Screenshots

> The screenshots show the Portuguese interface. The apps also come in English and Spanish.

### Second screen

The phone works as an extra monitor. Here it shows KDE's display settings, where it appears as a virtual output next to the two physical monitors.

<img src="docs/screenshots/second-screen.jpg" alt="A phone held in front of a monitor, working as a second screen" width="800">

### Home

On the PC: paired devices, battery, actions, recent notifications and files. On the phone: the connected PC with its wallpaper and the main actions.

<p>
  <img src="docs/screenshots/pc-home.png" alt="Home page of the PC app with one connected phone" width="600">
  <img src="docs/screenshots/android-home.png" alt="Android app connected to the PC" width="220">
</p>

### Notifications

Phone notifications show up on the PC grouped by app, where you can reply, dismiss them or mute an app.

<img src="docs/screenshots/notifications.png" alt="Notifications page with one phone notification" width="600">

### Sending files

Drag files onto the window, or right-click a file and choose "Send to phone".

From the phone, share a file or photo with LinuxLink, choose the PC, and tap "Save on PC" (goes to `Downloads/LinuxLink`) or "Copy only" (goes to the clipboard, ready to paste). If you choose another PC, the phone stays connected to it.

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
- If you use a firewall, allow TCP port 48484 from your local network, for example `sudo ufw allow from 192.168.0.0/16 to any port 48484 proto tcp` (covers any `192.168.x.x` network; if yours starts with `10.` or `172.`, change the range). Or click "Allow in firewall" on the pairing screen
- For touch and pen on the second screen, your user needs write access to `/dev/uinput`

## Install on Android

1. Download `LinuxLink.apk` from the [releases page](https://github.com/GGSuave/linux-link/releases) and open it. Allow installs from that source if asked.
2. On the PC, click **Add device**.
3. In the app, tap **Scan the PC's QR code**.
4. In the **Settings** tab, turn on what you want under **To enable**.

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
| Accessibility | controlling the device while mirroring (only on during mirroring) |
| Display over other apps | opening mirroring or second screen from the PC |

A paired PC has broad access to your device. Pair only computers you trust. Pairing data on the PC is stored in `~/.config/linuxlink/`.

## Known limitations

- SMS, calls and the second screen work with one device at a time.
- SMS does not include MMS or RCS.
- **Copying on the phone does not reach the PC by itself.** Android does not let background apps read the clipboard, so it is sent automatically only with LinuxLink open or while mirroring with control on. Otherwise, select the text and use "Copy to PC" (on Samsung phones, turn it on under "Manage apps" in that menu) or share it with LinuxLink. An always-on accessibility service would not solve it: banking apps block it. Copying from the PC to the phone is automatic.
- Banking apps block the device while an Accessibility service like this one is on, so LinuxLink turns it off when mirroring ends. To control the phone from the PC, turn it on again during each mirroring.

## Build the Android app

Needs JDK 17 or 21 and the Android SDK (`platforms;android-35`, `build-tools;35.0.0`), with `ANDROID_HOME` set.

    cd android && ./gradlew assembleRelease
    # android/app/build/outputs/apk/release/app-release.apk

Without a signing key of your own, the APK is signed with your Android debug key. To use your own, create `~/.android/linuxlink-signing.properties` with `storeFile`, `storePassword`, `keyAlias` and `keyPassword`. An app signed with a different key cannot update an installed one: uninstall it first and pair again.

## Contact

Questions, bugs or ideas: open an [issue](https://github.com/GGSuave/linux-link/issues), follow and message us on [X (Twitter)](https://x.com/linuxlinkofc), or find me on Discord: `ggsuave`.

## License

[MIT](LICENSE). Includes [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) by Project Nayuki (MIT).

---

## Português

Conecta celulares e tablets Android a um PC Linux (KDE Plasma) pela rede local, no estilo do "Vincular ao Windows". Sem depuração USB, sem modo desenvolvedor e sem conta.

> Os dois apps estão em inglês, português e espanhol, conforme o idioma do sistema.
>
> **Sobre o código:** é um projeto feito com vibe coding. O código foi escrito por IA e **nenhum humano o revisou**, nem houve auditoria de segurança. Ele foi testado pelo uso, o que mostra que as funções funcionam, não que o código esteja livre de erros ou falhas de segurança.
>
> O LinuxLink não foi feito para coletar seus dados: ele é projetado para conversar só com o seu PC pareado, na rede local, sem servidores externos e sem telemetria. Mesmo assim, pede permissões sensíveis (SMS, ligações, fotos, Acessibilidade), então ative só o que for usar. O código é aberto: revisões e [relatos](https://github.com/GGSuave/linux-link/issues) são muito bem-vindos.

### Funções

- Notificações do celular no PC: responder, dispensar, silenciar por app; escolha quais apps enviam e se só com a tela apagada
- Segue o Não Perturbe do celular: com ele ligado, o PC só lista as notificações, sem mostrar aviso
- O papel de parede do PC aparece no app Android
- Pareie o celular com vários PCs e troque entre eles
- SMS: ler e enviar; ligações: atender, recusar, discar
- Fotos: ver e baixar
- Envio de arquivos nos dois sentidos, inclusive pelo menu de contexto do gerenciador de arquivos
- Compartilhar do celular para o PC: escolha o PC e se os arquivos serão salvos ou só copiados para a área de transferência dele
- "Copiar pro PC" no menu do texto selecionado no celular
- Área de transferência com texto e imagens: automática do PC para o celular
- Espelhamento da tela com controle por mouse e teclado
- Celular ou tablet como segunda tela, com toque e caneta
- Vários aparelhos pareados ao mesmo tempo

### Capturas de tela

#### Segunda tela

O celular funcionando como monitor extra. Aqui ele mostra as configurações de tela do KDE, onde aparece como uma saída virtual ao lado dos dois monitores físicos.

<p>
  <img src="docs/screenshots/second-screen.jpg" alt="Celular na frente de um monitor, funcionando como segunda tela" width="800">
</p>

#### Início

No PC: aparelhos pareados, bateria, ações, notificações e arquivos recentes. No celular: o PC conectado, com o papel de parede dele, e as ações principais.

<p>
  <img src="docs/screenshots/pc-home.png" alt="Tela inicial do app no PC com um celular conectado" width="600">
  <img src="docs/screenshots/android-home.png" alt="App Android conectado ao PC" width="220">
</p>

#### Notificações

As notificações do celular aparecem no PC agrupadas por app, onde dá para responder, dispensar ou silenciar um app.

<p>
  <img src="docs/screenshots/notifications.png" alt="Aba de notificações com um aviso do celular" width="600">
</p>

#### Envio de arquivos

Arraste arquivos para a janela, ou clique com o botão direito num arquivo e escolha “Enviar para o celular”.

Do celular, compartilhe um arquivo ou foto com o LinuxLink, escolha o PC e toque em “Salvar no PC” (vai para `Downloads/LinuxLink`) ou “Só copiar” (vai para a área de transferência, pronto para colar). Se escolher outro PC, o celular continua conectado a ele.

<p>
  <img src="docs/screenshots/files.png" alt="Aba de arquivos depois de um envio" width="600">
  <img src="docs/screenshots/context-menu.png" alt="Menu de contexto com a opção Enviar para o celular" width="220">
</p>

#### Espelhamento

A tela do celular numa janela do PC, controlada com mouse e teclado.

<p>
  <img src="docs/screenshots/mirroring.png" alt="Tela do celular espelhada numa janela do PC" width="300">
</p>

### Requisitos

- **PC:** Linux com KDE Plasma 6 no Wayland
- **Aparelho:** Android 8.0 ou mais novo
- Os dois na mesma rede local

Testado com um Galaxy S24+ e um PC com CachyOS. Os pacotes de Debian, Ubuntu e Fedora são verificados automaticamente, mas ainda não foram usados num desktop de verdade.

### Instalação no PC

Baixe o pacote da sua distribuição na [página de releases](https://github.com/GGSuave/linux-link/releases):

| Distribuição | Comando |
|---|---|
| Debian 13 | `sudo apt install ./linuxlink_*_debian13.deb` |
| Ubuntu / Kubuntu 26.04 | `sudo apt install ./linuxlink_*_ubuntu2604.deb` |
| Fedora KDE | `sudo dnf install ./linuxlink-*.rpm` |
| Arch / CachyOS | `sudo pacman -U ./linuxlink-*.pkg.tar.zst` |

O LinuxLink passa a iniciar junto com o sistema; para abrir agora, use o menu de aplicativos. Depois:

- Ative a descoberta na rede: `sudo systemctl enable --now avahi-daemon`
- Com `firewalld`: `sudo firewall-cmd --permanent --add-service=linuxlink && sudo firewall-cmd --reload`
- Com `ufw`: `sudo ufw allow from 192.168.0.0/16 to any port 48484 proto tcp` (cobre qualquer rede `192.168.x.x`; se a sua começa com `10.` ou `172.`, ajuste a faixa). Ou clique em "Liberar no firewall" na tela de pareamento
- Opcional, para toque e caneta na segunda tela: `sudo cp /usr/share/linuxlink/60-linuxlink-uinput.rules /etc/udev/rules.d/ && sudo udevadm control --reload && sudo udevadm trigger`. Isso permite que qualquer programa da sua sessão simule entrada.
- No Fedora, o espelhamento precisa do FFmpeg completo do [RPM Fusion](https://rpmfusion.org/).

**Compilar do código** (nomes de pacotes de distros baseadas em Arch):

    sudo pacman -S --needed base-devel cmake ninja pkgconf qt6-base qt6-declarative qt6-websockets qt6-multimedia qt6-tools kguiaddons gstreamer gst-plugins-base-libs
    sudo pacman -S --needed openssl avahi libkscreen xdg-desktop-portal-kde gst-plugin-pipewire gst-plugins-bad-libs gst-libav

    git clone https://github.com/GGSuave/linux-link.git
    cd linux-link
    cmake -S desktop -B desktop/build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build desktop/build
    desktop/install.sh            # desfazer: desktop/install.sh --uninstall

Opcionais: `gst-plugins-ugly` (segunda tela sem placa NVIDIA) e `android-tools` (conexão por cabo, só para quem já usa depuração USB).

### Instalação no Android

1. Baixe o `LinuxLink.apk` na [página de releases](https://github.com/GGSuave/linux-link/releases) e abra o arquivo. Permita instalar dessa fonte, se o Android pedir.
2. No PC, clique em **Adicionar aparelho**.
3. No app, toque em **Ler QR code do PC**.
4. Na aba **Ajustes**, ative o que quiser em **Para ativar**.

Se o Android bloquear alguma permissão: **Configurações › Apps › LinuxLink › ⋮ › Permitir configurações restritas**.

### Permissões e privacidade

O app só conversa com o PC pareado, por conexão criptografada (TLS com o certificado fixado pelo QR code). Não há servidores externos nem telemetria.

| Permissão | Para quê |
|---|---|
| Acesso às notificações | mostrar as notificações no PC e ficar conectado em segundo plano |
| SMS e contatos | ler e enviar SMS pelo PC |
| Telefone e registro de chamadas | cuidar das ligações pelo PC |
| Fotos | ver suas fotos no PC |
| Câmera | ler o QR code de pareamento |
| Acessibilidade | controlar o aparelho no espelhamento (só fica ligada durante ele) |
| Sobrepor a outros apps | abrir o espelhamento ou a segunda tela a partir do PC |

O PC pareado tem acesso amplo ao aparelho: pareie só computadores de confiança. Os dados de pareamento ficam em `~/.config/linuxlink/`.

### Limites conhecidos

- SMS, ligações e segunda tela funcionam com um aparelho por vez.
- SMS não inclui MMS nem RCS.
- **O que você copia no celular não vai sozinho para o PC.** O Android não deixa apps em segundo plano lerem a área de transferência, então o envio só é automático com o LinuxLink aberto ou durante o espelhamento com controle. Fora disso, selecione o texto e use "Copiar pro PC" (em aparelhos Samsung, ative em "Gerenciar aplicativos", nesse mesmo menu) ou compartilhe com o LinuxLink. Um serviço de acessibilidade sempre ligado não resolve: os apps de banco o bloqueiam. Do PC para o celular a cópia é automática.
- Apps de banco bloqueiam o aparelho enquanto houver um serviço de Acessibilidade como este ligado, então o LinuxLink o desliga quando o espelhamento acaba. Para controlar o celular pelo PC, ligue de novo a cada espelhamento.

### Compilar o app Android

Precisa de JDK 17 ou 21 e do Android SDK (`platforms;android-35`, `build-tools;35.0.0`), com `ANDROID_HOME` definido.

    cd android && ./gradlew assembleRelease

Sem uma chave sua, o APK é assinado com a chave de depuração. Para usar a sua, crie `~/.android/linuxlink-signing.properties` com `storeFile`, `storePassword`, `keyAlias` e `keyPassword`.

### Contato e licença

Dúvidas, bugs ou ideias: abra uma [issue](https://github.com/GGSuave/linux-link/issues), fale com a gente no [X (Twitter)](https://x.com/linuxlinkofc) ou me chame no Discord: `ggsuave`.

Licença [MIT](LICENSE).

---

## Español

Conecta teléfonos y tabletas Android a un PC con Linux (KDE Plasma) por la red local, al estilo de "Enlace Móvil" de Windows. Sin depuración USB, sin modo desarrollador y sin cuenta.

> Las dos aplicaciones están en inglés, portugués y español, según el idioma del sistema.
>
> **Sobre el código:** es un proyecto hecho con vibe coding. El código fue escrito por IA y **ninguna persona lo ha revisado**, ni ha pasado una auditoría de seguridad. Se ha probado usándolo, lo que muestra que las funciones funcionan, no que el código esté libre de errores o fallos de seguridad.
>
> LinuxLink no está pensado para recopilar tus datos: está diseñado para comunicarse solo con tu PC vinculado, en la red local, sin servidores externos y sin telemetría. Aun así, pide permisos sensibles (SMS, llamadas, fotos, Accesibilidad), así que activa solo lo que vayas a usar. El código es abierto: las revisiones y los [reportes](https://github.com/GGSuave/linux-link/issues) son muy bienvenidos.

### Funciones

- Notificaciones del teléfono en el PC: responder, descartar, silenciar por app; elige qué apps las envían y si solo con la pantalla apagada
- Sigue el No molestar del teléfono: mientras está activo, el PC solo lista las notificaciones, sin mostrar aviso
- El fondo de pantalla del PC aparece en la app Android
- Vincula el teléfono con varios PCs y cambia entre ellos
- SMS: leer y enviar; llamadas: contestar, rechazar, marcar
- Fotos: ver y descargar
- Envío de archivos en ambos sentidos, también desde el menú contextual del gestor de archivos
- Compartir del teléfono al PC: elige el PC y si los archivos se guardan o solo se copian a su portapapeles
- "Copiar al PC" en el menú del texto seleccionado en el teléfono
- Portapapeles con texto e imágenes: automático del PC al teléfono
- Duplicación de pantalla con control por ratón y teclado
- Teléfono o tableta como segunda pantalla, con tacto y lápiz
- Varios dispositivos vinculados a la vez

### Capturas de pantalla

> Las capturas muestran la interfaz en portugués.

#### Segunda pantalla

El teléfono funcionando como monitor extra. Aquí muestra los ajustes de pantalla de KDE, donde aparece como una salida virtual junto a los dos monitores físicos.

<p>
  <img src="docs/screenshots/second-screen.jpg" alt="Teléfono delante de un monitor, funcionando como segunda pantalla" width="800">
</p>

#### Inicio

En el PC: dispositivos vinculados, batería, acciones, notificaciones y archivos recientes. En el teléfono: el PC conectado, con su fondo de pantalla, y las acciones principales.

<p>
  <img src="docs/screenshots/pc-home.png" alt="Inicio de la app del PC con un teléfono conectado" width="600">
  <img src="docs/screenshots/android-home.png" alt="App Android conectada al PC" width="220">
</p>

#### Notificaciones

Las notificaciones del teléfono aparecen en el PC agrupadas por app, donde puedes responder, descartarlas o silenciar una app.

<p>
  <img src="docs/screenshots/notifications.png" alt="Sección de notificaciones con un aviso del teléfono" width="600">
</p>

#### Envío de archivos

Arrastra archivos a la ventana, o haz clic derecho en un archivo y elige “Enviar al teléfono”.

Desde el teléfono, comparte un archivo o foto con LinuxLink, elige el PC y toca “Guardar en el PC” (va a `Downloads/LinuxLink`) o “Solo copiar” (va al portapapeles, listo para pegar). Si eliges otro PC, el teléfono sigue conectado a él.

<p>
  <img src="docs/screenshots/files.png" alt="Sección de archivos tras un envío" width="600">
  <img src="docs/screenshots/context-menu.png" alt="Menú contextual con la opción de enviar al teléfono" width="220">
</p>

#### Duplicación de pantalla

La pantalla del teléfono en una ventana del PC, controlada con ratón y teclado.

<p>
  <img src="docs/screenshots/mirroring.png" alt="Pantalla del teléfono duplicada en una ventana del PC" width="300">
</p>

### Requisitos

- **PC:** Linux con KDE Plasma 6 en Wayland
- **Dispositivo:** Android 8.0 o superior
- Ambos en la misma red local

Probado con un Galaxy S24+ y un PC con CachyOS. Los paquetes de Debian, Ubuntu y Fedora se verifican automáticamente, pero todavía no se han usado en un escritorio real.

### Instalación en el PC

Descarga el paquete de tu distribución desde la [página de releases](https://github.com/GGSuave/linux-link/releases):

| Distribución | Comando |
|---|---|
| Debian 13 | `sudo apt install ./linuxlink_*_debian13.deb` |
| Ubuntu / Kubuntu 26.04 | `sudo apt install ./linuxlink_*_ubuntu2604.deb` |
| Fedora KDE | `sudo dnf install ./linuxlink-*.rpm` |
| Arch / CachyOS | `sudo pacman -U ./linuxlink-*.pkg.tar.zst` |

A partir de entonces LinuxLink se inicia con el sistema; para abrirlo ya, usa el menú de aplicaciones. Después:

- Activa el descubrimiento en la red: `sudo systemctl enable --now avahi-daemon`
- Con `firewalld`: `sudo firewall-cmd --permanent --add-service=linuxlink && sudo firewall-cmd --reload`
- Con `ufw`: `sudo ufw allow from 192.168.0.0/16 to any port 48484 proto tcp` (cubre cualquier red `192.168.x.x`; si la tuya empieza por `10.` o `172.`, ajusta el rango). O pulsa "Permitir en el cortafuegos" en la pantalla de emparejamiento
- Opcional, para tacto y lápiz en la segunda pantalla: `sudo cp /usr/share/linuxlink/60-linuxlink-uinput.rules /etc/udev/rules.d/ && sudo udevadm control --reload && sudo udevadm trigger`. Esto permite que cualquier programa de tu sesión simule entrada.
- En Fedora, la duplicación necesita el FFmpeg completo de [RPM Fusion](https://rpmfusion.org/).

**Compilar desde el código** (nombres de paquetes de distribuciones basadas en Arch):

    sudo pacman -S --needed base-devel cmake ninja pkgconf qt6-base qt6-declarative qt6-websockets qt6-multimedia qt6-tools kguiaddons gstreamer gst-plugins-base-libs
    sudo pacman -S --needed openssl avahi libkscreen xdg-desktop-portal-kde gst-plugin-pipewire gst-plugins-bad-libs gst-libav

    git clone https://github.com/GGSuave/linux-link.git
    cd linux-link
    cmake -S desktop -B desktop/build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build desktop/build
    desktop/install.sh            # para deshacer: desktop/install.sh --uninstall

Opcionales: `gst-plugins-ugly` (segunda pantalla sin tarjeta NVIDIA) y `android-tools` (conexión por cable, solo si ya usas depuración USB).

### Instalación en Android

1. Descarga `LinuxLink.apk` desde la [página de releases](https://github.com/GGSuave/linux-link/releases) y abre el archivo. Permite instalar desde esa fuente si Android lo pide.
2. En el PC, haz clic en **Añadir dispositivo**.
3. En la app, toca **Escanear el QR del PC**.
4. En la pestaña **Ajustes**, activa lo que quieras en **Por activar**.

Si Android bloquea algún permiso: **Ajustes › Aplicaciones › LinuxLink › ⋮ › Permitir ajustes restringidos**.

### Permisos y privacidad

La app solo se comunica con el PC vinculado, mediante una conexión cifrada (TLS con el certificado fijado por el código QR). No hay servidores externos ni telemetría.

| Permiso | Para qué |
|---|---|
| Acceso a notificaciones | mostrarlas en el PC y seguir conectado en segundo plano |
| SMS y contactos | leer y enviar SMS desde el PC |
| Teléfono y registro de llamadas | gestionar llamadas desde el PC |
| Fotos | ver tus fotos en el PC |
| Cámara | escanear el código QR de vinculación |
| Accesibilidad | controlar el dispositivo al duplicar (solo está activa durante la duplicación) |
| Mostrar sobre otras apps | abrir la duplicación o la segunda pantalla desde el PC |

El PC vinculado tiene amplio acceso al dispositivo: vincula solo equipos de confianza. Los datos de vinculación se guardan en `~/.config/linuxlink/`.

### Limitaciones conocidas

- SMS, llamadas y segunda pantalla funcionan con un dispositivo a la vez.
- Los SMS no incluyen MMS ni RCS.
- **Lo que copias en el teléfono no llega solo al PC.** Android no permite que las apps en segundo plano lean el portapapeles, así que el envío solo es automático con LinuxLink abierto o durante la duplicación con control. Si no, selecciona el texto y usa "Copiar al PC" (en teléfonos Samsung, actívalo en "Gestionar aplicaciones", en ese mismo menú) o compártelo con LinuxLink. Un servicio de accesibilidad siempre activo no lo resuelve: las apps bancarias lo bloquean. Del PC al teléfono la copia es automática.
- Las apps bancarias bloquean el dispositivo mientras haya un servicio de Accesibilidad como este activo, así que LinuxLink lo desactiva al terminar la duplicación. Para controlar el teléfono desde el PC, actívalo de nuevo en cada duplicación.

### Compilar la app Android

Necesita JDK 17 o 21 y el Android SDK (`platforms;android-35`, `build-tools;35.0.0`), con `ANDROID_HOME` definido.

    cd android && ./gradlew assembleRelease

Sin una clave propia, el APK se firma con la clave de depuración. Para usar la tuya, crea `~/.android/linuxlink-signing.properties` con `storeFile`, `storePassword`, `keyAlias` y `keyPassword`.

### Contacto y licencia

Dudas, errores o ideas: abre un [issue](https://github.com/GGSuave/linux-link/issues), escríbenos en [X (Twitter)](https://x.com/linuxlinkofc) o por Discord: `ggsuave`.

Licencia [MIT](LICENSE).
