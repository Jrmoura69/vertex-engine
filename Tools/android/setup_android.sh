#!/usr/bin/env bash
# =====================================================================
# Vertex Engine: prepara o ambiente Android (Linux x86_64) e testa.
#
#   bash Tools/android/setup_android.sh            instala, configura e testa
#   bash Tools/android/setup_android.sh --so-testar so os testes (nada instalado)
#
# Instala (versoes do android-project do SDL 3.4.16 que a Vertex usa):
#   JDK 17 (se nao houver JDK 17-23), Android SDK command-line tools,
#   platform-tools, build-tools 35.0.0, platform android-35,
#   NDK 28.2.13676358, o CMake mais novo do SDK.
# Configura JAVA_HOME, ANDROID_HOME, ANDROID_SDK_ROOT, ANDROID_NDK_HOME
# e PATH em ~/.config/vertex/android-env.sh (o ~/.bashrc so ganha uma
# linha "source", com copia de seguranca antes). Aceita as licencas.
# No fim compila Tools/android/teste-minimo (Java + C++) e confere o APK.
#
# Nao apaga nem troca nada que ja exista: um ANDROID_HOME ja configurado
# e reaproveitado; um JDK compativel ja instalado e usado.
# =====================================================================
set -euo pipefail

AQUI="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJETO="$AQUI/teste-minimo"
SO_TESTAR=0
[[ "${1:-}" == "--so-testar" ]] && SO_TESTAR=1

CMDLINE_ZIP="commandlinetools-linux-11076708_latest.zip"   # v12.0 (atualiza para "latest" logo depois)
PLATFORM="platforms;android-35"
BUILD_TOOLS="build-tools;35.0.0"
NDK_VERSAO="28.2.13676358"
ENV_ARQUIVO="$HOME/.config/vertex/android-env.sh"

passo() { printf '\n\033[1;36m== %s\033[0m\n' "$*"; }
ok()    { printf '   \033[32mok\033[0m  %s\n' "$*"; }
aviso() { printf '   \033[33maviso\033[0m %s\n' "$*"; }
erro()  { printf '\n\033[1;31mERRO:\033[0m %s\n' "$*" >&2; exit 1; }

# ---------------------------------------------------------------------
passo "1. Diagnostico"
SO="$(. /etc/os-release 2>/dev/null && echo "$PRETTY_NAME" || uname -s)"
ARQ="$(uname -m)"
echo "   sistema: $SO ($(uname -r))"
echo "   processador: $ARQ, $(nproc) nucleos, $(free -g | awk '/Mem:/{print $2}') GB de memoria"
[[ "$(uname -s)" == "Linux" ]] || erro "este script e para Linux. No Windows use Tools/android/setup_android.ps1."
[[ "$ARQ" == "x86_64" ]] || erro "o Google so publica o SDK/NDK para Linux x86_64 (aqui: $ARQ). Use um PC x86_64, o Windows ou o GitHub Actions."

ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
mkdir -p "$ANDROID_HOME"
LIVRE_GB=$(df -Pk "$ANDROID_HOME" | awk 'NR==2{print int($4/1024/1024)}')
echo "   SDK em: $ANDROID_HOME ($LIVRE_GB GB livres)"
if [[ $SO_TESTAR -eq 0 && $LIVRE_GB -lt 12 ]]; then
    erro "pouco espaco: o SDK + NDK + build pedem uns 12 GB livres (ha $LIVRE_GB GB)."
fi

for ferramenta in curl unzip; do
    command -v "$ferramenta" >/dev/null || erro "falta '$ferramenta' (Ubuntu/Debian: sudo apt install $ferramenta)."
done

if [[ $SO_TESTAR -eq 0 ]]; then
    for url in https://dl.google.com/android/repository/repository2-3.xml https://maven.google.com/web/index.html https://services.gradle.org/distributions/ https://repo.maven.apache.org/maven2/; do
        codigo=$(curl -s -o /dev/null -w '%{http_code}' --max-time 20 "$url" || true)
        if [[ "$codigo" =~ ^(2|3) ]]; then ok "internet: $url ($codigo)"; else erro "sem acesso a $url (codigo $codigo). O SDK, o NDK e o plugin Android vem desses enderecos."; fi
    done
fi

echo "   ja instalado:"
command -v java  >/dev/null && echo "     java:   $(java -version 2>&1 | grep -m1 version)" || echo "     java:   (nenhum)"
command -v gradle >/dev/null && echo "     gradle: $(gradle --version 2>/dev/null | grep -m1 Gradle)" || echo "     gradle: (nenhum; o projeto usa o Gradle Wrapper)"
command -v cmake >/dev/null && echo "     cmake:  $(cmake --version | head -1) (o Android usa o CMake do SDK)" || true
[[ -n "${ANDROID_NDK_HOME:-}" ]] && echo "     ANDROID_NDK_HOME ja definido: $ANDROID_NDK_HOME"

# ---------------------------------------------------------------------
passo "2. Java (JDK 17 a 23: o plugin Android 8.7 pede 17 ou mais)"
versao_java() { "$1" -version 2>&1 | sed -nE 's/.*version "([0-9]+).*/\1/p' | head -1; }
JAVA_BIN=""
for candidato in "${JAVA_HOME:-}/bin/java" "$(command -v java || true)" /usr/lib/jvm/java-17-openjdk-*/bin/java /usr/lib/jvm/java-21-openjdk-*/bin/java; do
    [[ -x "$candidato" ]] || continue
    v=$(versao_java "$candidato")
    if [[ -n "$v" && $v -ge 17 && $v -le 23 ]]; then JAVA_BIN="$candidato"; break; fi
done
if [[ -z "$JAVA_BIN" ]]; then
    [[ $SO_TESTAR -eq 1 ]] && erro "nenhum JDK 17-23 encontrado."
    if command -v apt-get >/dev/null; then
        echo "   instalando openjdk-17-jdk (pede a senha do sudo)..."
        sudo apt-get update && sudo apt-get install -y openjdk-17-jdk
        JAVA_BIN=$(ls /usr/lib/jvm/java-17-openjdk-*/bin/java 2>/dev/null | head -1 || true)
        [[ -x "$JAVA_BIN" ]] || erro "o openjdk-17-jdk nao instalou."
    else
        erro "instale um JDK 17 (ex.: Temurin 17) e rode de novo."
    fi
fi
JAVA_HOME="$(dirname "$(dirname "$(readlink -f "$JAVA_BIN")")")"
export JAVA_HOME PATH="$JAVA_HOME/bin:$PATH"
ok "JAVA_HOME=$JAVA_HOME ($(java -version 2>&1 | grep -m1 version))"

# ---------------------------------------------------------------------
SDKMANAGER="$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager"
if [[ $SO_TESTAR -eq 0 ]]; then
    passo "3. Android SDK command-line tools"
    if [[ -x "$SDKMANAGER" ]]; then
        ok "ja existe: $SDKMANAGER"
    else
        TMP="$(mktemp -d)"
        curl -fL --retry 3 -o "$TMP/$CMDLINE_ZIP" "https://dl.google.com/android/repository/$CMDLINE_ZIP"
        unzip -tq "$TMP/$CMDLINE_ZIP" >/dev/null || erro "o zip das command-line tools veio quebrado."
        unzip -q "$TMP/$CMDLINE_ZIP" -d "$TMP"
        mkdir -p "$ANDROID_HOME/cmdline-tools"
        rm -rf "$ANDROID_HOME/cmdline-tools/latest"
        mv "$TMP/cmdline-tools" "$ANDROID_HOME/cmdline-tools/latest"
        rm -rf "$TMP"
        ok "instalado em $ANDROID_HOME/cmdline-tools/latest"
    fi

    passo "4. Licencas do Android SDK"
    yes | "$SDKMANAGER" --sdk_root="$ANDROID_HOME" --licenses >/dev/null
    ok "licencas aceitas"

    passo "5. Pacotes do SDK (platform-tools, build-tools, platform, NDK, CMake)"
    "$SDKMANAGER" --sdk_root="$ANDROID_HOME" --install "cmdline-tools;latest" "platform-tools" "$BUILD_TOOLS" "$PLATFORM" "ndk;$NDK_VERSAO"
    CMAKE_PKG=$("$SDKMANAGER" --sdk_root="$ANDROID_HOME" --list 2>/dev/null | grep -oE 'cmake;[0-9]+\.[0-9]+\.[0-9]+' | sort -uV | tail -1 || true)
    [[ -n "$CMAKE_PKG" ]] || erro "o sdkmanager nao listou nenhum CMake."
    "$SDKMANAGER" --sdk_root="$ANDROID_HOME" --install "$CMAKE_PKG"
    ok "instalados (CMake: ${CMAKE_PKG#cmake;})"
fi

# ---------------------------------------------------------------------
passo "6. Variaveis de ambiente"
ANDROID_NDK_HOME="$ANDROID_HOME/ndk/$NDK_VERSAO"
CMAKE_DIR=$(ls -d "$ANDROID_HOME"/cmake/*/ 2>/dev/null | sort -V | tail -1 || true)
CMAKE_VERSAO=$(basename "${CMAKE_DIR%/}")
mkdir -p "$(dirname "$ENV_ARQUIVO")"
cat > "$ENV_ARQUIVO" <<EOF
# Gerado por Tools/android/setup_android.sh (Vertex Engine). Pode apagar para desfazer.
export JAVA_HOME="$JAVA_HOME"
export ANDROID_HOME="$ANDROID_HOME"
export ANDROID_SDK_ROOT="$ANDROID_HOME"
export ANDROID_NDK_HOME="$ANDROID_NDK_HOME"
export VERTEX_ANDROID_CMAKE="$CMAKE_VERSAO"
export PATH="\$JAVA_HOME/bin:\$ANDROID_HOME/cmdline-tools/latest/bin:\$ANDROID_HOME/platform-tools:\$ANDROID_HOME/build-tools/${BUILD_TOOLS#build-tools;}:\$ANDROID_HOME/cmake/$CMAKE_VERSAO/bin:\$PATH"
EOF
LINHA="[ -f \"$ENV_ARQUIVO\" ] && . \"$ENV_ARQUIVO\"   # Android (Vertex)"
for rc in "$HOME/.bashrc" "$HOME/.profile"; do
    [[ -f "$rc" ]] || continue
    if ! grep -qF "$ENV_ARQUIVO" "$rc"; then
        cp "$rc" "$rc.antes-android.bak"
        printf '\n%s\n' "$LINHA" >> "$rc"
        ok "$rc ganhou a linha do ambiente (copia: $rc.antes-android.bak)"
    else
        ok "$rc ja carrega o ambiente"
    fi
done
# shellcheck disable=SC1090
. "$ENV_ARQUIVO"
ok "JAVA_HOME, ANDROID_HOME, ANDROID_SDK_ROOT, ANDROID_NDK_HOME e PATH em $ENV_ARQUIVO"

# ---------------------------------------------------------------------
passo "7. Testes das ferramentas"
FALHAS=0
testar() { local nome="$1"; shift; if saida=$("$@" 2>&1); then ok "$nome: $(echo "$saida" | grep -v JAVA_TOOL | head -1)"; else aviso "$nome FALHOU: $(echo "$saida" | tail -2)"; FALHAS=$((FALHAS+1)); fi; }
testar "java -version"     bash -c 'java -version 2>&1 | grep version'
testar "sdkmanager"        bash -c "\"$SDKMANAGER\" --version"
testar "adb"               adb --version
testar "build-tools"       bash -c "ls \"$ANDROID_HOME/build-tools/${BUILD_TOOLS#build-tools;}/aapt2\" >/dev/null && aapt2 version"
testar "platform"          test -f "$ANDROID_HOME/platforms/${PLATFORM#platforms;}/android.jar"
testar "NDK"               bash -c "grep Pkg.Revision \"$ANDROID_NDK_HOME/source.properties\""
NDK_BIN="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
testar "clang do NDK"      bash -c "\"$NDK_BIN/clang\" --version | head -1"
testar "CMake do SDK"      bash -c "\"$ANDROID_HOME/cmake/$CMAKE_VERSAO/bin/cmake\" --version | head -1"
TMPC="$(mktemp -d)"
printf '#include <vector>\nint soma(){ std::vector<int> v{1,2,3}; int s=0; for(int x:v) s+=x; return s; }\n' > "$TMPC/a.cpp"
testar "C++20 para arm64-v8a" bash -c "\"$NDK_BIN/aarch64-linux-android24-clang++\" -std=c++20 -fPIC -shared \"$TMPC/a.cpp\" -o \"$TMPC/liba.so\" && file \"$TMPC/liba.so\" | grep -o 'ARM aarch64'"
rm -rf "$TMPC"
testar "Gradle (wrapper)"  bash -c "cd \"$PROJETO\" && ./gradlew --version | grep -m1 Gradle"
[[ $FALHAS -eq 0 ]] || erro "$FALHAS teste(s) de ferramenta falharam (veja acima)."

# ---------------------------------------------------------------------
passo "8. Projeto de teste (Java + C++): compilar e gerar o APK"
printf 'sdk.dir=%s\n' "$ANDROID_HOME" > "$PROJETO/local.properties"
( cd "$PROJETO" && ./gradlew --no-daemon assembleDebug )
APK="$PROJETO/app/build/outputs/apk/debug/app-debug.apk"
[[ -f "$APK" ]] || erro "o Gradle terminou mas o APK nao apareceu em $APK."
ok "APK criado: $APK ($(du -h "$APK" | cut -f1))"
unzip -l "$APK" | grep -q "lib/arm64-v8a/libvertexteste.so" && ok "dentro do APK: lib/arm64-v8a/libvertexteste.so (C++ para celular)" || erro "o APK nao tem a biblioteca arm64-v8a."
unzip -l "$APK" | grep -q "lib/arm64-v8a/libc++_shared.so" && ok "dentro do APK: libc++_shared.so" || aviso "libc++_shared.so nao encontrada no APK."
"$ANDROID_HOME/build-tools/${BUILD_TOOLS#build-tools;}/apksigner" verify "$APK" && ok "assinatura de depuracao valida (instalavel)"
aapt2 dump badging "$APK" | grep -E "^package|native-code|sdkVersion|targetSdkVersion" | sed 's/^/   /'

passo "Pronto"
echo "   Abra um terminal novo (ou rode: . $ENV_ARQUIVO) para ter as variaveis."
echo "   Instalar no celular (depuracao USB ligada): adb install -r \"$APK\""
