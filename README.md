# LinuxLink

Vincula celulares e tablets Android a um PC Linux (KDE Plasma) pela rede local. Não precisa de depuração USB.

- `desktop/`: app do PC (Qt 6 / QML / C++)
- `android/`: app do aparelho (Kotlin / Compose)

## PC

    cmake -S desktop -B desktop/build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build desktop/build
    desktop/install.sh            # desfazer: desktop/install.sh --uninstall

Configuração e pareamentos ficam em `~/.config/linuxlink/`.

## Android

    cd android && ./gradlew assembleRelease

O APK é assinado com `~/.android/debug.keystore`. **Guarde essa chave**: sem ela não dá para atualizar o app por cima.

## Limites conhecidos

- SMS e ligações saem de um aparelho por vez; a segunda tela também.
- SMS não inclui MMS nem RCS.
- O Android não deixa apps lerem a área de transferência em segundo plano: use "Enviar para o PC", o botão dos Ajustes rápidos ou a cópia automática pela Acessibilidade.
