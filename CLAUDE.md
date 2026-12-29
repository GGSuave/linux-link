# LinuxLink

"Vincular ao Windows" para Linux: app desktop (KDE Plasma, Wayland) + app Android. Só rede local. Comentários e commits em português.

## Idiomas
Inglês é o padrão, com português e espanhol; segue o idioma do sistema. Texto novo entra nos três.
- PC: inglês no código (`qsTr`/`tr`), traduções em `desktop/i18n/*.ts` (atualizar com `/usr/lib/qt6/bin/lupdate desktop/src desktop/qml -locations none -ts desktop/i18n/*.ts`)
- Android: `res/values/strings.xml` (inglês), `values-pt`, `values-es`
- Nunca decidir nada comparando texto mostrado ao usuário.

## Decisões do projeto (não reverter sem pedir)
- Área de transferência automática (texto e imagem), sem botões de envio (exceção pedida pelo dono: "Copiar pro PC" no menu do texto selecionado). Do aparelho para o PC só é automática durante o espelhamento (ou com o app aberto), por causa da regra abaixo.
- **A Acessibilidade só fica ligada durante o espelhamento**, sem opção para mudar: ligada, os apps de banco não abrem (visto no Nubank).
  - Testado e descartado: um serviço mínimo só para a área de transferência (sem ler a tela nem tocar) também é bloqueado pelo banco.
- **Nada pode exigir depuração USB / modo desenvolvedor.** Permissões só pelas telas do Android. O `adb reverse` (cabo) é um extra silencioso: sem `adb` ou sem depuração, nada muda.
- Android sem serviço em primeiro plano permanente (sem notificação fixa); o processo vive pelo `NotificationListenerService`. A exceção é o espelhamento enquanto dura.
- "Compartilhar" um arquivo abre a tela `SharePanel`: escolhe o PC (e o celular fica nele) e entre "Salvar no PC" (só salva) e "Só copiar" (`purpose` `copy`: vai para `~/.cache/linuxlink/copied` e para a área de transferência; PC antigo salva nos downloads). Texto continua indo direto.
- SMS, ligações e segunda tela saem de/para um aparelho por vez. Enviar SMS por todos duplicaria a mensagem; dois monitores virtuais do portal teriam o mesmo nome de saída.
- `WRITE_SECURE_SETTINGS` e `READ_LOGS` continuam no manifest só para quem já as tinha; nunca depender delas.

## Mapa
- `desktop/src/Backend.cpp`: servidor WSS, pareamento, sessões, notificações (D-Bus), clipboard (KSystemClipboard), mDNS (Avahi)
- `desktop/src/Features.cpp`: arquivos, fotos, SMS, chamadas, espelhamento, segunda tela, cabo
- `desktop/src/VirtualMonitor.cpp`: portal ScreenCast (VIRTUAL) + GStreamer (nvh264enc, com x264enc de reserva)
- `desktop/src/VirtualInput.cpp`: toque e caneta por uinput, presos ao monitor pelo KWin
- `desktop/src/MirrorReceiver.cpp`: decodifica o H.264 do aparelho
- `desktop/qml/`: interface. `DevicePanel`, na barra lateral, é o filtro global de aparelhos (`backend.scope`, vazio = todos; área de transferência e chamadas ignoram o filtro), com a imagem que o dono escolhe no app (`CardPicture`; ler o papel de parede exigiria "Acesso a todos os arquivos", e `getWallpaperColors` não devolve nada no S24+); listas com campos editáveis usam `SyncModel` para não recriar itens
- `android/app/src/main/java/com/linuxlink/app/`: `LinkClient` (conexão), `Sync` (liga as funções), `Transfers`, `SharePanel`, `PhoneData`, `NotifListener`, `ClipSync`, `CastService`, `ControlService`, `MonitorActivity`, `MainActivity` (abas Início, PCs e Ajustes), `PcWallpaper` (papel de parede do PC, recebido em `pc_wallpaper`)

## Protocolo
WSS na porta 48484. Certificado autoassinado fixado pelo SHA-256 que vai no QR (`linuxlink://pair?h=&p=&f=&t=&n=`). Primeira mensagem: `hello` com `token` (parear) ou `secret`. Mensagens JSON com `type`. Binário: 4 bytes big-endian de `tid` + dados; `tid` 0 é vídeo. O PC manda ping a cada 10 s e derruba após 35 s de silêncio. Ao mudar o protocolo, manter compatível com apps já instalados.

## Dependências do PC (Arch/CachyOS)
Compilar:

    sudo pacman -S --needed base-devel cmake ninja pkgconf qt6-base qt6-declarative qt6-websockets qt6-multimedia qt6-tools kguiaddons gstreamer gst-plugins-base-libs

Rodar:

    sudo pacman -S --needed openssl avahi libkscreen xdg-desktop-portal-kde gst-plugin-pipewire gst-plugins-bad-libs gst-libav

Opcionais:
- `gst-plugins-ugly` (x264enc): segunda tela em PCs sem NVIDIA
- `python-websockets`: testes
- `android-tools`: só para a conexão por cabo

Sistema:
- `avahi-daemon` ativo (descoberta na rede)
- Firewall, se houver: `sudo ufw allow from 192.168.0.0/16 to any port 48484 proto tcp` (cobre qualquer `192.168.x.x`; ajustar se a rede for `10.` ou `172.`)
- Acesso de escrita a `/dev/uinput` para toque e caneta na segunda tela

## Dependências do Android
- JDK 17 ou 21 (testado com Temurin 21)
- Android SDK: `cmdline-tools`, `platform-tools`, `platforms;android-35`, `build-tools;35.0.0`
- Gradle 8.10.2 vem pelo `./gradlew`; AGP 8.7.3 e Kotlin 2.0.21 são baixados no primeiro build
- `export ANDROID_HOME=/caminho/do/sdk` (ou `sdk.dir=` em `android/local.properties`)

Instalar o SDK, com o `cmdline-tools` em `$ANDROID_HOME/cmdline-tools/latest`:

    sdkmanager "platform-tools" "platforms;android-35" "build-tools;35.0.0"

## Compilar, testar, instalar

    cmake -S desktop -B desktop/build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build desktop/build
    desktop/install.sh                 # ~/.local/bin + atalho + início automático
    dbus-run-session --config-file=tests/bus.conf -- python3 -I tests/server_test.py "$(mktemp -d)" "$PWD/desktop/build/linuxlink"

    cd android && ./gradlew assembleRelease
    # APK em android/app/build/outputs/apk/release/app-release.apk

Atualizar o aparelho sem cabo: enviar o APK pela aba Arquivos, ou baixar da release no GitHub.

## Assinatura do APK
O release é assinado com `~/.android/linuxlink-release.p12`, descrito em `~/.android/linuxlink-signing.properties` (nenhum dos dois está no repositório). Sem o `.properties`, o build cai na chave de depuração: conferir antes de publicar. Com outra chave, o Android exige desinstalar o app antes (perde o pareamento).

## Cuidados ao testar
- Usar sempre `XDG_CONFIG_HOME` e `TMPDIR` separados: não mexer em `~/.config/linuxlink/devices.json`.
- Num `dbus-run-session` com ativação de serviços, as notificações travam a chamada; usar `tests/bus.conf`.
- O Qt manda o log para o journal; `QT_FORCE_STDERR_LOGGING=1` traz para o terminal.

## Estado (v2.1)
- 2.1 conferida pelo dono no S24+ e no PC: compartilhar (salvar e só copiar) e "Copiar pro PC".
- PC testado com aparelhos simulados e com um Galaxy S24+.
- App Android 2.0 no S24+: abas novas, papel de parede do PC e Não Perturbe conferidos.
- Não testado em aparelho: troca do papel de parede do PC com o app conectado.
- SMS não inclui MMS nem RCS.
