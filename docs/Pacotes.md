# Builds e instalador (Windows e Linux)

A engine instalada é a mesma pasta da build: executáveis, SDL, `Shaders/` e `Assets/` lado a lado. O que o usuário grava (preferências, arranjos de janelas, projetos) nunca vai para a pasta instalada. Vai para a pasta de dados do usuário (`SDL_GetPrefPath`) e para os próprios projetos. Por isso a engine roda instalada em `/usr`, `/opt` ou *Arquivos de Programas* sem precisar de administrador para usar.

## Gerar os pacotes

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cd build
cpack -C Release
```

| Sistema | Arquivo | O que é |
|---|---|---|
| Linux | `vertex-engine_0.9.0_amd64.deb` | Ubuntu/Debian: `sudo apt install ./vertex-engine_0.9.0_amd64.deb` |
| Linux | `VertexEngine-0.9.0-Linux-x86_64.tar.gz` | Copiar e rodar: extraia e abra `bin/vertex-editor` |
| Windows | `VertexEngine-0.9.0-Windows-x64.exe` | Instalador (NSIS) com atalhos no Menu Iniciar e na Área de Trabalho e desinstalador |
| Windows | `VertexEngine-0.9.0-Windows-x64.zip` | Copiar e rodar: extraia e abra `Vertex_Editor.exe` |

Cada pacote sai com um `.sha256` ao lado.

- **Instalador do Windows**: precisa do [NSIS](https://nsis.sourceforge.io) instalado (o `cpack` usa o `makensis`). Sem o NSIS, rode `cpack -G ZIP -C Release`.
- **Linux**: o `.deb` instala em `/usr/lib/vertex-engine/` e cria `/usr/bin/vertex-editor`, o item "Vertex Editor" no menu de aplicativos e o ícone. As dependências do sistema são achadas pelo `dpkg-shlibdeps`; o SDL vai dentro do pacote.
- O SDL é compilado com o que a máquina de build tiver. Para um pacote completo (áudio, Wayland, cursor do X11...), instale antes as dependências listadas em `.github/workflows/build.yml`.

## Versão

A versão vem de `project(VertexEngine VERSION 0.9.0)` no `CMakeLists.txt`. Ela vai para o nome dos pacotes, para a barra de status do editor, para `vertex-editor --version` e para a chave `"engine"` dos arquivos salvos ([Arquivos.md](Arquivos.md)).

## GitHub Actions

`.github/workflows/build.yml` compila no Windows e no Linux a cada push e pull request:

- **Linux**: compila, roda os testes e o autoteste do editor (OpenGL e Vulkan por software) e gera o `.deb` e o `.tar.gz`.
- **Windows**: instala o Vulkan SDK (para o `glslangValidator`), compila com o Visual Studio 2022, roda os testes (a máquina do GitHub não tem placa de vídeo, então os cenários que desenham podem falhar lá) e gera o instalador e o `.zip`.

Os pacotes ficam em *Artifacts*. Numa tag `v*` (ex.: `git tag v0.9.0 && git push --tags`) eles também vão para a página de *Releases*.

## Celular (depois da 1.0)

O layout "tudo numa pasta" e a pasta de dados do usuário (`FileSystem::UserDataPath`) já servem para Android e iOS, onde a pasta do app não aceita gravação. O pacote do celular (APK/AAB) entra quando a versão mobile do editor for feita.
