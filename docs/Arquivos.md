# Arquivos, versões e recuperação

## Versão nos arquivos

Todo arquivo JSON da engine começa com três chaves:

```json
{
  "format": "vertex-scene",
  "version": 1,
  "engine": "0.9.0",
  ...
}
```

- `format` diz o que é o arquivo (`vertex-scene`, `vertex-prefab`, `vertex-material`, `vertex-project`, `vertex-ui`, `vertex-graph`, `vertex-game`, `vertex-save`).
- `version` é a versão do **formato**, que só muda quando a estrutura muda.
- `engine` é a versão da engine que gravou por último (vem de `project(Vertex VERSION ...)` no CMake).

Um arquivo sem `version` (todos os de antes) é tratado como versão 1.

### Ao abrir

`FileVersion::Upgrade` olha a versão do arquivo e aplica as conversões registradas, uma por vez (1 → 2 → 3 ...), até chegar à versão atual. O console mostra o que foi feito, por exemplo:

```
Cena convertida do formato 1 para o 3 (Scenes/main.vscene): 'range' virou 'alcance'; cor nova, branca
```

- Arquivo de uma engine **mais nova**: abre do mesmo jeito, com um aviso no console. Chaves desconhecidas são ignoradas.
- Falta uma conversão no meio do caminho: o arquivo não abre, e o erro diz qual passo falta. Nada é gravado.

### Ao salvar

Se o arquivo no disco é de outra versão do formato, o original é copiado antes para `<arquivo>.v<N>.bak` (uma vez só). Assim, abrir um projeto numa versão nova da engine nunca perde o arquivo antigo.

### Como mudar um formato

1. Aumente a versão do formato na tabela `Formats` em `Engine/Core/FileVersion.cpp`.
2. Registre a conversão em `RegisterBuiltInMigrations`:

```cpp
RegisterMigration("vertex-scene", 1, [](Json& j) {
    // de 1 para 2: renomeia "fog" para "nevoa" em environment
    auto& env = j["environment"];
    if (env.contains("fog")) { env["nevoa"] = env["fog"]; env.erase("fog"); }
}, "'fog' virou 'nevoa'");
```

3. Acrescente um caso ao cenário 49 dos testes com um arquivo do formato antigo.

A conversão recebe o JSON inteiro e mexe nele direto; não precisa tocar em `version`, que a engine atualiza.

## Formatos e versões atuais

| Formato | Extensão | Versão |
|---|---|---|
| vertex-scene | .vscene | 1 |
| vertex-prefab | .vprefab | 1 |
| vertex-material | .vmat | 1 |
| vertex-project | Projeto.vproject | 1 |
| vertex-ui | .vui | 1 |
| vertex-graph | .vgraph | 1 |
| vertex-game | game.vgame | 1 |
| vertex-save | .vsave | 1 |

## Salvamento automático e recuperação

- A cada 3 minutos (Preferências → Aparência → *Salvamento automático*: desligado, 1, 3, 5 ou 10 minutos), se a cena tem alterações, uma cópia vai para `<projeto>/.vertex/autosave/`. O arquivo da cena só muda com Ctrl+S.
- A cópia é gravada num `.tmp` e renomeada; uma queda no meio da gravação não estraga a cópia anterior.
- No Play, a cópia é a cena de antes do Play. No modo prefab, é a cena guardada por trás do prefab. Com a prévia da Linha do Tempo ligada, espera.
- Enquanto o projeto está aberto existe `.vertex/session.lock` com o número do processo. Fechar direito apaga o lock e as cópias.
- Ao abrir o projeto, cópias mais novas que a cena salva aparecem na janela **Recuperar trabalho não salvo** (*Recuperar* abre a cena com as alterações por salvar; *Descartar* apaga as cópias). Cópias mais velhas que a cena são apagadas sozinhas.
- Se o `session.lock` é de um editor que ainda está rodando, o projeto está aberto em outra janela: nada é oferecido nem apagado, e o salvamento automático fica desligado na segunda janela.
- Salvar de verdade (ou escolher *Não salvar*) apaga a cópia daquela cena.
- O ponto da barra de status mostra a hora da última cópia.
- Celular (versão futura): o sistema pode fechar o app em segundo plano sem aviso, por isso a cópia também sai na hora quando o app vai para segundo plano (`SDL_EVENT_WILL_ENTER_BACKGROUND`), vai ser encerrado ou está com pouca memória.

A parte de arquivos fica em `Editor/Autosave.h/.cpp` (sem interface, testada no cenário 50). A janela e o momento de gravar ficam em `Editor/EditorAutosave.cpp`. O autoteste do editor simula uma queda, reabre o projeto e recupera.
