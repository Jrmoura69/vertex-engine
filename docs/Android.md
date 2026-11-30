# Ambiente Android

Ferramentas para compilar a Vertex (e o projeto de teste) para Android.

## Instalar e testar tudo de uma vez

| Sistema | Comando |
|---|---|
| Linux x86_64 | `bash Tools/android/setup_android.sh` |
| Windows x64 | `powershell -ExecutionPolicy Bypass -File Tools\android\setup_android.ps1` |

O script faz, na ordem:

1. **Diagnóstico**: sistema, processador, espaço livre (pede uns 12 GB) e acesso aos servidores do Google, do Gradle e do Maven.
2. **Java**: usa um JDK 17 a 23 que já exista. Se não houver, instala o JDK 17 (`apt` no Ubuntu, `winget` no Windows).
3. **Android SDK**: command-line tools (atualizadas para a última), platform-tools, build-tools 35.0.0, platform android-35, **NDK 28.2.13676358** e o CMake mais novo do SDK.
4. **Licenças** do SDK aceitas.
5. **Variáveis**: `JAVA_HOME`, `ANDROID_HOME`, `ANDROID_SDK_ROOT`, `ANDROID_NDK_HOME` e `PATH`.
   - Linux: ficam em `~/.config/vertex/android-env.sh`. O `~/.bashrc` e o `~/.profile` ganham só uma linha `source`, com cópia `.antes-android.bak` antes.
   - Windows: viram variáveis do usuário. As que já existem são mantidas, e o `PATH` só ganha o que falta.
6. **Testes**:
   - `java -version`, `sdkmanager`, `adb`, `aapt2`, a platform, o NDK, o clang do NDK, o CMake do SDK e o Gradle;
   - uma biblioteca C++20 compilada para **arm64-v8a**.
7. **APK de teste**:
   - compila `Tools/android/teste-minimo` (Java + C++ com CMake, arm64-v8a e x86_64);
   - confere se o APK existe, se tem `lib/arm64-v8a/libvertexteste.so` e se a assinatura de depuração é válida.

O script não apaga nem troca nada que já exista. Um `ANDROID_HOME` já configurado é reaproveitado.

## Versões

São as do `android-project` do SDL 3.4.16, que a Vertex usa. Assim o app da engine (etapa 3 da versão mobile) usa o mesmo conjunto:

| Ferramenta | Versão |
|---|---|
| Plugin Android (AGP) | 8.7.3 |
| Gradle (wrapper) | 8.12 |
| compileSdk / targetSdk | 35 |
| NDK | 28.2.13676358 |
| Build-tools | 35.0.0 |
| JDK | 17 (17 a 23 funcionam) |
| minSdk do teste | 24 (Android 7.0) |

## Sem PC: GitHub Actions

O job `android-teste` em `.github/workflows/build.yml` faz a mesma coisa numa máquina do GitHub, que já vem com o Android SDK. O APK de teste fica em *Artifacts*.

## Instalar no celular

Ligue a *Depuração USB* (Opções do desenvolvedor) e rode `adb install -r Tools/android/teste-minimo/app/build/outputs/apk/debug/app-debug.apk`. Outra opção é copiar o APK para o celular e abrir (é preciso permitir "instalar apps desconhecidos").

O app mostra um texto que vem do C++: a ABI (arm64-v8a no celular), a versão do Clang e a API mínima.

## App do Vertex Editor (`android/`)

O editor inteiro roda no celular.

**Como funciona:**
- O C++ (engine + editor) é o mesmo `CMakeLists.txt` da raiz. No Android, o editor vira a `libmain.so`, que o app Java (`VertexActivity`, filho do `SDLActivity` do SDL 3.4.16) carrega.
- Gráficos: OpenGL ES 3.0. ABI: arm64-v8a. Android mínimo: 7.0 (API 24).
- `Shaders/`, `Assets/` e `docs/` vão dentro do APK. Na primeira abertura (e depois de cada atualização), o app copia tudo para a memória dele (`Engine/Platform/AndroidFiles.cpp`).
- Os projetos ficam em `Android/data/com.vertex.editor/files/Projetos`.
- `std::cout` vai para o logcat: `adb logcat -s Vertex`.
- O modo toque já abre ligado, com o tamanho da interface pela densidade da tela.

**Compilar:**
- No GitHub, o job `android-editor` gera o `app-release.apk`, em *Artifacts*.
- No PC, com o ambiente do `setup_android`, rode `cd android && ./gradlew assembleRelease`. O APK fica em `android/app/build/outputs/apk/release/`.

O APK sai assinado com a chave de depuração: instala direto no celular, mas não serve para a Play Store.

**Ainda não funciona no celular:**
- "Testar em janela separada": no celular, use o Play.
- Exportar o jogo: chega na etapa 4.
