# Movimento

O personagem escolhe sozinho a animação pelo que o corpo está fazendo, e o IK ajeita os pés no chão, a cabeça olhando para um alvo e as mãos (ou pés) indo até um ponto. Ninguém precisa escrever "se a velocidade for maior que 3, toque Run".

Fica no Inspetor de qualquer objeto com animador, na seção **Movimento**. O Smart Setup já liga sozinho quando o modelo tem pernas de verdade (coxa, canela e pé).

## Estados automáticos

Ligue **Animar sozinho**. As animações de cada estado são achadas pelo nome (Idle/Walk/Run/Jump/Fall/Land, em português ou do Mixamo) e podem ser trocadas na lista.

| Estado | Quando |
|---|---|
| Parado | quase sem andar |
| Andando / Correndo | pela velocidade; entre as duas, **mistura** andar e correr com os passos sincronizados |
| Pulando | saiu do chão subindo (toca uma vez) |
| Caindo | no ar descendo, ou caiu de um lugar alto sem pular |
| Aterrissando | tocou o chão depois de uma queda grande (toca uma vez; andar interrompe) |

Quem anda é o corpo (Character ou Dynamic) do próprio objeto ou do pai: o modelo pode ser filho da cápsula. A velocidade é a do deslocamento de verdade, então bater numa parede volta a Parado.

- **Andando a / Correndo a (m/s):** velocidade em que cada animação toca normal.
- **Pés sem patinar:** acelera ou desacelera a animação para acompanhar o corpo.
- Faltou uma animação? Usa a vizinha: sem Correr usa Andar, sem Caindo segura o fim do Pulo.

## Pés no chão (IK)

Cada pé procura o chão embaixo dele: num degrau o pé sobe; com um pé fora da beirada o quadril desce para ele alcançar. Também inclina o pé junto com a rampa.

- **Alcance:** maior diferença de altura que um pé alcança (padrão 0,5 m).
- Desliga sozinho no ar e quando um script toca outra animação por cima.

## Olhar

**Olhar para um alvo:** a cabeça vira (o pescoço e o peito ajudam) até o limite em graus. Se o alvo for outro boneco, olha para a cabeça dele. Atrás do limite desiste devagar e volta a olhar para a frente.

## Script

```lua
local m = self.object:FindAnimated()
print(m.movementState, m.movementSpeed)   -- "parado", "andando", "correndo", "pulando", "caindo", "aterrissando"

m:HeadLookAt(Scene.Find("Jogador"))       -- objeto, nome ou Vec3; segundo número = peso
m:StopHeadLook()

m:SetIKTarget("maoDireita", Scene.Find("Alavanca"))   -- maoEsquerda, maoDireita, peEsquerdo, peDireito
m:ClearIKTarget("maoDireita")                          -- sem nome: todas

m:PlayAnimationOnce("Attack")             -- uma vez por cima; depois volta sozinho
m:PlayAnimationOnce("Death", 0.2, true)   -- segura no fim
m:PlayAnimation("Dance")                  -- por cima até m:StopAnimation()
m.autoAnimate = false                     -- desliga
m.feetIK = false
```

O **Controle de Personagem** e o **Inimigo** já sabem: com o Movimento ligado eles só tocam o ataque e a morte por cima.

## Ossos

Achados pelo nome e pela hierarquia (`Foot.L`, `mixamorig:LeftFoot`, `Pe_Esq`, `LegL`...): o pai do pé é a canela, o pai dela a coxa. Sem lado no nome, decide pela posição. O Inspetor mostra quantos achou; sem coxa, canela e pé dos dois lados, os pés não usam IK, mas os estados funcionam.

`Assets/Models/aventureiro.glb` (gerado por `tools/gerar_aventureiro.py`) é um boneco de teste com esqueleto completo e as seis animações.

## Código

`Engine/Animation/Humanoid.h/.cpp` (ossos, IK de duas juntas, mirar, nomes das animações), `Engine/Scenes/Locomotion.h/.cpp` (estados, raios no chão, olhar), mistura e "tocar uma vez" no `Animator`, `Editor/EditorMovement.cpp` (Inspetor).
