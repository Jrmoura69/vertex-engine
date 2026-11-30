# Vida e dano, percepção e navegação

Três sistemas da engine (C++, com API em Lua e no Inspetor). As mecânicas Inimigo, Causar dano e Barra de vida são montadas em cima deles.

## Vida e dano

Componente **Vida** (Inspetor → botão "Vida"): vida máxima, tempo invulnerável após um golpe, regeneração, time (o mesmo time diferente de 0 não se fere), sumir ao morrer (com espera para a animação).

- C++: `scene.Damage(alvo, 10, &quem)` devolve o dano aplicado (0 = invulnerável, morto, mesmo time ou sem Vida). Também `scene.Heal`, `scene.Revive` e `scene.AddDamageListener`.
- Lua: `obj:Damage(10, quem)`, `obj:Heal(5)`, `obj:Revive()`, `obj.health`, `obj.maxHealth`, `obj.isDead`, `obj.team`, `obj:HasHealth()`, `obj:AddHealth(100)`.
- Eventos nos scripts e mecânicas do objeto: `OnDamage(dano, quem)`, `OnHeal(cura, quem)`, `OnDeath(quem)`, `OnRevive()`. Quem matou recebe `OnKill(alvo)`.
- Jogando, o Inspetor mostra a vida ao vivo e tem botões "Dano 10", "Curar 10" e "Reviver" para testar.

## Percepção

"Eu vejo aquele objeto?" considera a distância, o cone de visão a partir da frente do objeto (+Z, a mesma de `obj.forward` no Lua e dos modelos glTF) e se há algo bloqueando no meio (raycast na física).

- C++: `scene.CanSee(observador, alvo, SightSettings{ distancia, angulo, alturaOlhos, linhaDeVisao })`.
- Lua: `local ve, distancia = obj:CanSee(alvo, 15, 120, 0.6)`.

## Navegação

A engine descobre por onde dá para andar e acha caminhos que contornam paredes, caixas e buracos.

- **Como funciona:** a área da cena vira uma grade. Para cada célula, um raycast de cima acha o chão. A célula é andável se o chão não for inclinado demais e houver espaço livre acima. Vizinhas se ligam se o degrau couber e nada bloquear entre elas. As bordas são afastadas pelo raio do agente. Os caminhos usam A* e depois são esticados (ficam retos onde dá).
- **Configuração:** Inspetor sem nada selecionado → **Navegação**: tamanho da célula, raio e altura do agente, degrau e rampa máximos, área automática ou manual, "Gerar agora" e "Mostrar no viewport" (células em azul e caminho de cada agente em laranja).
- **Quando é gerada:** no Play, sozinha, na primeira vez que um agente pede caminho. Uma cena de 100×100 células foi gerada em cerca de 5 ms no teste.
- **O que ela ignora:** corpos dinâmicos, personagens e gatilhos, porque se movem.

**Agente de navegação** (Inspetor → botão "Agente de navegação"): velocidade, giro, distância de parada, virar para onde anda. Com corpo **Character**, anda pelo controlador de personagem (gravidade, degraus). Sem corpo, desliza pela grade colado no chão.

- C++: `scene.MoveTo(agente, destino)`, `scene.StopAgent(agente)`, `scene.GetNavigation().FindPath(a, b, caminho)`.
- Lua: `obj:MoveTo(Vec3(...))` ou `obj:MoveTo(outroObjeto)`, `obj:StopMoving()`, `obj.isMoving`, `obj.moveSpeed`, `obj:RemainingDistance()`, `obj:AddNavAgent(3.5)`; evento `OnArrive()`.
- `Navigation.FindPath(a, b)` (lista de Vec3 ou nil), `Navigation.IsWalkable(p)`, `Navigation.ClosestPoint(p)`, `Navigation.Build()`.

Extra: `Scene.camera:WorldToScreen(posicao)` devolve x, y e se está visível (para barras e nomes em cima de objetos). `Gameplay.FindWithHealth()` lista quem tem Vida.

## Limites

- Uma altura por célula: não há andares sobrepostos, como uma ponte sobre um caminho (vale o andar de cima).
- A grade é gerada uma vez. Obstáculos que se movem não abrem nem fecham caminhos; gere de novo com `Navigation.Build()` se o cenário mudar.
- Na versão de física simples (sem Jolt), o corpo Character não sobe degraus. Com a Jolt (padrão), sobe. (O raycast da física simples agora segue o relevo do terreno, em vez de tratá-lo como uma caixa.)
