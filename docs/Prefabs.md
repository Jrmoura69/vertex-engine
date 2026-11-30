# Prefabs ligados

Um prefab (`.vprefab`) é um objeto pronto (com filhos, material, colisor, scripts e mecânicas) para criar cópias. Desde esta versão, cada cópia fica **ligada** ao arquivo, como na Unity.

## Criar

- Selecione um objeto e clique em **Salvar como prefab** no Inspetor. O arquivo vai para `Prefabs/` e o próprio objeto vira a primeira cópia ligada.
- Arraste o `.vprefab` do Navegador de Conteúdo para a cena para criar mais cópias.

Na Hierarquia, as cópias aparecem com o ícone de prefab e o nome em azul.

## Mudar todas as cópias

- **Dois cliques no `.vprefab`** (ou **Editar prefab** no menu, ou **Abrir** no Inspetor) abre o **modo prefab**: só o prefab na cena, com moldura azul.
- Mude o que quiser. **Ctrl+S** grava o prefab.
- Clique em **Voltar à cena** (barra de cima): a cena volta como estava, e todas as cópias pegam as mudanças.

## Overrides (o que cada cópia tem de diferente)

O que você muda numa cópia vira um **override** e é preservado quando o prefab muda. Exemplo: o prefab muda de vermelho para verde, mas a cópia em que você pintou a tampa de azul continua com a tampa azul.

- Sempre são da cópia: a **posição**, o **giro**, o **nome** e o ligado/desligado da raiz (cada caixote fica num lugar).
- O **tamanho** da raiz segue o prefab, a não ser que você o mude na cópia.
- Objetos que você acrescenta numa cópia continuam nela. Objetos que saem do prefab saem das cópias.

A barra **Prefab** no topo do Inspetor mostra quantas mudanças a cópia tem (passe o mouse para ver quais) e tem quatro botões:

| Botão | O que faz |
|---|---|
| Abrir | edita o prefab sozinho (modo prefab) |
| Aplicar | grava as mudanças desta cópia no prefab (e elas chegam nas outras cópias) |
| Reverter | volta esta cópia a ser igual ao prefab (o lugar dela fica) |
| Desligar | vira objetos comuns; mudanças no prefab não chegam mais |

Ao abrir uma cena, as cópias pegam o prefab como ele está no disco (mesmo que ele tenha mudado com a cena fechada).

## Limites

- **Prefab dentro de prefab** não é suportado: ao gravar, a ligação interna vira objetos comuns.
- **Aplicar** grava o arquivo na hora: Ctrl+Z desfaz a cena, mas não o arquivo do prefab.
- Prefabs antigos (sem os números de ligação) são atualizados sozinhos na primeira vez que são colocados na cena.

## Código

A lógica (comparar, remontar, aplicar) fica em `Engine/Scenes/Prefabs.h/.cpp`, testada no cenário 33. O editor (barra no Inspetor, modo prefab) fica em `Editor/EditorPrefabs.cpp`.
