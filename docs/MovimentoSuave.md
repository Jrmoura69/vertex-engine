# Movimento suave

Faz um objeto, um elemento de tela, a câmera ou um número ir de um valor a outro com uma curva, em uma linha de Lua. Serve para o que não precisa de uma Linha do Tempo inteira: um botão que cresce, uma moeda que sobe e some, um menu que entra deslizando, uma plataforma que vai e volta.

```lua
-- a moeda sobe 1 m, cresce e some ao mesmo tempo, depois é destruída
Suave(self.gameObject)
    :MoverPor(Vec3(0, 1, 0), 0.4):Curva("saida")
    :Junto():Escalar(1.5, 0.4):Curva("voltar")
    :Junto():Sumir(0.4)
    :Depois(function() self.gameObject:Destroy() end)
```

Cada passo espera o anterior terminar. `Junto()` faz o próximo passo rodar ao mesmo tempo que o anterior.

## Alvos

| | |
|---|---|
| `Suave(objeto)` ou `Suave("Nome")` | um objeto da cena |
| `Suave.UI("botaoJogar")` | um elemento das telas de UI (pelo id) |
| `Suave.Camera()` | a câmera do jogo |
| `Suave.Valor(de, para, segundos, function(v) ... end)` | um número qualquer (barra de vida, contador, volume) |
| `Suave.Parar(alvo)` | para tudo de um objeto (ou de um id de UI) |

`Tween` é o mesmo que `Suave`, e todos os passos têm nome em inglês também (`MoveTo`, `FadeOut`, `Ease`, `With`, `Loop`...).

## Passos

| | |
|---|---|
| `Mover(destino, s)` / `MoverPor(deslocamento, s)` | posição (na UI: `Mover(x, y, s)`, em pixels a partir do lugar original) |
| `Girar(graus, s)` / `GirarPor(graus, s)` | rotação em graus |
| `Escalar(tamanho, s)` | número ou `Vec3` |
| `Cor(Vec3, s)` | cor do material ou da luz |
| `Luz(intensidade, s)` | brilho da luz |
| `Transparencia(a, s)`, `Sumir(s)`, `Aparecer(s)` | opacidade (objetos e UI) |
| `Zoom(graus, s)` | campo de visão da câmera |
| `De(posição)` | põe na posição de partida na hora (UI: `De(x, y)`) |
| `Esperar(s)` | pausa |
| `Depois(function)` | chama uma função nesse ponto |

## Jeito de tocar

| | |
|---|---|
| `Curva(nome)` | `suave` (padrão), `linear`, `entrada`, `saida`, `voltar`, `mola`, `quicar`, `pular` |
| `Repetir(n)` | repete n vezes a mais (sem número: para sempre) |
| `VaiEVolta(n)` | vai e volta ao começo |
| `TempoReal()` | anda mesmo com o jogo pausado (menus de pausa) |
| `Pausar()`, `Continuar()`, `Parar()`, `Rodando()` | controle |

Se o objeto for destruído no meio, o movimento simplesmente para. Ao sair do Play tudo volta como era.

## Menu animado

```lua
function Menu:Start()
    UI.Show("Telas/menu.vui")
    -- o título cai de 80 px acima aparecendo; o botão pulsa (até no menu de pausa)
    Suave.UI("titulo"):De(0, -80):Transparencia(0, 0):Mover(0, 0, 0.6):Curva("voltar"):Junto():Aparecer(0.6)
    Suave.UI("botaoJogar"):Esperar(0.3):Escalar(1.08, 0.5):VaiEVolta():TempoReal()
end
```

## Sem código

- **Script Visual:** blocos *Mover suave*, *Girar suave*, *Escalar suave* (com curva, "relativo" e "esperar terminar") e *Parar movimento*.
- **Reações:** passos *Mover suave*, *Girar suave*, *Escalar suave*. O Coletável sugere "Quando coletado: crescer e sumir".
- **Mecânica Movimento contínuo** (Gameplay Composer → Movimento): ir e voltar, girar sempre, flutuar, pulsar ou balançar, com pausa nas pontas e eventos *Chegou ao fim* / *Voltou ao começo*. Ações: Ligar, Desligar, Alternar.

## Código

`Engine/Scenes/Tween.h/.cpp` (o tocador, que usa a mesma leitura/escrita de propriedades da Linha do Tempo e as curvas de `Engine/Math/Easing.h`), `Engine/Scripting/ScriptSystem.cpp` (`BindTween`), o deslocamento dos elementos de UI em `Engine/UI/UILayout.cpp` (`UIElementMotion`) e `Assets/Mechanics/MovimentoContinuo.lua`.
