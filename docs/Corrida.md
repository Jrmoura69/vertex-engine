# Jogo de corrida de exemplo

`Assets/Scenes/corrida.vscene` é um jogo de corrida completo feito só com a engine:
na tela inicial, escolha o modelo **Corrida realista**, ou abra a cena e aperte Play.

## Como se joga

| Tecla | Ação |
|---|---|
| W / S | acelerar / frear e dar ré |
| A / D | virar |
| Espaço | freio de mão |
| R | desvirar o carro |
| Backspace | voltar à pista (último checkpoint) |
| Enter (no fim) | correr de novo |

São 3 voltas contra dois rivais (azul e amarelo). O HUD mostra volta, tempo, melhor
volta (fica salva), última volta, posição e um minimapa com os três carros. Andar na
contramão mostra um aviso; cair no lago ou ficar de cabeça para baixo devolve o carro
ao último checkpoint.

## O que tem no mapa

- Terreno de 640 × 640 m (257 × 257 pontos, até 80 m de altura) com 8 camadas pintadas:
  grama, grama seca, terra, pedra, areia, cascalho, neve e terra escura de mata.
- Pista de 1494 m com asfalto (faixas pintadas e normal map), inclinação nas curvas,
  zebras, guard-rail por fora das curvas e balizas nas margens.
- Lago no meio do circuito, com água refletiva e areia na margem.
- 104 mil plantas: grama, grama seca, flores, pinheiros, árvores, arbustos e pedras
  (pedras com colisão).
- Pórtico de largada quadriculado, arquibancada com torcida, placas de patrocínio.
- Céu físico às 16h com nuvens, luz ambiente vinda do céu, SSAO, árvores distantes como impostores, sombras em cascata, névoa na cor do horizonte, bloom e vinheta. Mude a hora no Inspetor da cena (Céu → Hora do dia) ou com `Scene.SetTimeOfDay(h)` no Lua.

## Peças da engine usadas

| Peça | Onde |
|---|---|
| Smart Setup → Veículo | os 3 carros (`carro_esportivo.gltf`, rodas achadas sozinhas) |
| Mecânica *Controle de Veículo* | carro do jogador, com som de motor (`somMotor`) e pneu (`somPneu`) |
| Mecânica *Câmera em terceira pessoa* | opção nova `seguirAtras`: a câmera volta para trás do carro |
| `Assets/Scripts/Corrida.lua` | regras: contagem, voltas, checkpoints, posição, contramão, volta à pista, fim |
| `Assets/Scripts/PilotoIA.lua` | IA dos rivais: segue a rota, freia antes das curvas, se desvira |
| `Assets/Scripts/CorridaDados.lua` | rota da IA (gerado) |
| `Assets/Telas/corrida_hud.vui` | HUD (abre no Editor de UI) |
| `Audio.Loop / SetPitch / SetVolume / Stop` | API nova de som em loop, usada no motor |

## Como gerar de novo

Tudo é procedural (nenhum arquivo baixado). São duas etapas:

```
python3 Tools/corrida/texturas.py Assets/Textures        # asfalto, zebra, roda (opcional: já estão em Assets)
python3 Tools/corrida/sons.py Assets/Sounds              # motor.wav e pneu.wav (opcional)
python3 Tools/corrida/carro_esportivo.py Assets/Models  # carro_esportivo.gltf (opcional)
python3 Tools/corrida/gerar_dados.py /tmp/corrida Assets
Vertex_GerarCorrida /tmp/corrida .
```

`gerar_dados.py` calcula o relevo, o traçado (curva Catmull-Rom com 20 pontos), a
pintura, a vegetação, as malhas da pista e o minimapa. `Vertex_GerarCorrida`
(`Tools/corrida/GerarCorrida.cpp`) monta a cena com a API da engine — terreno, Smart
Setup, scripts, HUD — e salva pelo serializador. Mude os pontos `CTRL` em
`gerar_dados.py` para outro traçado.

## Limites

- Os modelos são simples (carro com ~4.800 triângulos, árvores e pedras low-poly da
  folhagem da engine); o visual é estilizado, não fotorrealista.
- A IA não desvia de outros carros: só segue a rota.
- Sem placa de vídeo dedicada a cena fica pesada (≈1.200 chamadas de desenho, já
  com a folhagem agrupada e os impostores).
