# Iluminação indireta, céu físico e LOD

## Céu físico (hora do dia)

Inspetor da cena → **Céu → Tipo: Físico (hora do dia)**.

- A atmosfera é calculada (espalhamento de Rayleigh e Mie): o céu fica azul ao meio-dia, laranja no pôr do sol e escuro à noite, com estrelas e lua.
- **Hora do dia** (0 a 24) e **Passar o tempo** (horas de jogo por minuto real; 0 = parado) controlam o ciclo de dia e noite.
- **O sol segue a hora**: a direção, a cor e a força do Sol (luz principal) vêm da hora. À noite a luz principal vira a lua, fraca e azulada.
- **Direção do sol** gira o caminho do sol. **Altura ao meio-dia** funciona como a latitude.
- **Névoa do ar** (turbidez), **Nuvens** (cobertura) e **Vento das nuvens**.
- A névoa da cena passa a usar a cor do horizonte, que muda com a hora.

Lua:

```lua
Scene.SetTimeOfDay(18.5)      -- pôr do sol
local h = Scene.GetTimeOfDay()
Scene.SetTimeSpeed(2)         -- 2 horas de jogo por minuto
Scene.SetClouds(0.8)
if Scene.IsNight() then ... end
```

## Luz ambiente do céu (iluminação indireta)

**Céu → Luz ambiente do céu.** A cena tira uma "foto 360" do céu e resume a luz dela em 9 cores (harmônicos esféricos). Com isso, cada superfície recebe a luz da parte do céu para onde está virada: azulada por cima, mais escura por baixo, alaranjada no fim da tarde. Funciona com os três tipos de céu (gradiente, foto 360 e físico) e substitui a "Luz ambiente" fixa. A força é ajustada em **Força da luz do céu**.

## Sondas de luz

**+ Criar → Sonda de luz** (ou **+ Sonda de luz** no Inspetor de qualquer objeto).

A sonda fotografa a cena nas 6 direções a partir do ponto onde está, em duas passadas. Quem está dentro do **Raio**:

- recebe a luz do lugar (por exemplo, uma sala fica escura e com a cor das paredes);
- reflete o lugar, e não o céu: um metal dentro de uma garagem mostra a garagem.

Ela é calculada sozinha na primeira vez que a cena é desenhada. Depois de mudar o cenário, use **Ferramentas → Calcular sondas de luz**. A luz calculada vai para o arquivo da cena; o reflexo é recalculado ao abrir a cena.

## SSAO (oclusão de ambiente)

**Pós-processamento → Oclusão de ambiente (SSAO).** Escurece cantos, frestas e o chão embaixo dos objetos. Os ajustes são **Raio** (em metros) e **Força**.

## LOD

**Objetos com malha:** Inspetor → **Nível de detalhe (LOD) → Simplificar de longe**. A engine gera sozinha duas versões com menos triângulos (média e simples) e troca entre elas pela distância até a câmera. **Some depois de** esconde o objeto de vez quando ele está muito longe; isso vale também para a sombra.

**Folhagem:** cada tipo de planta tem **Vira impostor depois de**. A partir dessa distância, a planta é desenhada como uma foto dela mesma, tirada de 8 lados, com cor e normal. Por isso ela continua recebendo luz e fazendo sombra, mas custa só 2 triângulos. Árvores, pinheiros e arbustos novos já vêm com o impostor ligado (70 m e 45 m).

A folhagem também agrupa pedaços vizinhos do terreno num só desenho. No mapa de corrida, isso reduziu as chamadas de desenho de cerca de 6.000 para cerca de 1.200.

## Limites

- A sonda é uma esfera de influência simples: não há projeção em caixa nem mistura de várias sondas, vale a mais próxima.
- O SSAO usa só a profundidade, então atinge a imagem inteira (luz direta incluída), e não apenas a luz ambiente.
- As nuvens são uma camada 2D (não volumétricas). A atmosfera não calcula o espalhamento múltiplo: o crepúsculo é uma aproximação.
- O LOD automático usa agrupamento de vértices. Fica bom de longe, mas não serve para ver de perto.
