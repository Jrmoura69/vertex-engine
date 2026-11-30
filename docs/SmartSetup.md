# Vertex Smart Setup

A Vertex olha um modelo e oferece perfis prontos. Em vez de configurar dez componentes, o desenvolvedor escolhe um perfil.

## Como usar

1. Arraste um modelo para a cena (do Navegador de Conteúdo para o viewport).
2. Aparece o cartão **Vertex Smart Setup**, com o que foi detectado: esqueleto, animações reconhecidas e tamanho.
3. Clique no perfil sugerido (**Criar Personagem Jogável**, **Inimigo**, **Veículo**, **Porta** ou **Coletável**), ajuste as opções e confirme.
4. Aperte Play.

Para um objeto que já está na cena: selecione-o e use o botão **Smart Setup…** no Inspetor. Tudo vira um passo só de desfazer (Ctrl+Z).

## O que a Vertex analisa

- **Tamanho:** a caixa do modelo inteiro (com os filhos) dá a altura da cápsula, o raio, as velocidades e a distância da câmera.
- **Esqueleto e animações:** os nomes dos clipes são ligados aos papéis Parado, Andando, Correndo, Pulando, Atacando e Morrendo. Entende inglês e português (Idle/Parado, Walk/Andar, Run/Correr, Jump/Pular, Attack/Ataque/Punch, Death/Morrer) e o prefixo do Mixamo, e evita variações como "Walk_Back" ou "Hit_React".
- **Nome:** nomes como Zumbi, Monster ou Goblin põem "Criar Inimigo" em primeiro.
- **Rodas:** peças com nome de roda (wheel, roda, pneu, tire) ou, sem nome, peças redondas, baixas e pequenas. Quatro rodas = "Criar Veículo". A frente é o lado comprido (+Z, ou X se o modelo for mais comprido em X).
- **Porta:** nome (door, porta, gate, portão) ou uma placa alta e fina sem esqueleto.
- **Item:** nome (coin/moeda, key/chave, potion/poção, gem/cristal…) ou um objeto pequeno; o nome e a categoria do item vêm daí.
- Objetos já montados não recebem a oferta de novo.

## Personagem Jogável

- Objeto novo com **cápsula** do tamanho do modelo e corpo **Character** (sobe degraus e rampas); o modelo vira filho dele **sem sair do lugar**.
- Mecânica **Controle de Personagem**: WASD/analógico anda (relativo à câmera), Shift corre, Espaço pula, clique ataca quem tem Vida na frente, e as animações são trocadas sozinhas (com troca suave).
- **Vida** (time 1) com **Barra de vida** na tela, e **Inventário**.
- **Câmera em terceira pessoa**: usa a que já existir na cena (mecânica ou o script antigo `CameraTerceiraPessoa.lua`, para não haver duas câmeras brigando). Se não houver, cria "Câmera do jogador".

## Inimigo

Cápsula com corpo Character, **Agente de navegação**, **Vida** (time 2), mecânica **Inimigo** (patrulha, persegue quando vê, ataca) com as animações ligadas, e barra de vida em cima.

## Veículo

- Objeto novo com **caixa de colisão** da lataria (sem as rodas), corpo **Dynamic** e massa; o modelo vira filho **sem sair do lugar**.
- Cada roda vai para dentro de um **pivô** ("Roda FE", "Roda FD", "Roda TE", "Roda TD") no centro dela: a física gira e esterça o pivô e a roda do modelo vai junto, sem mudar de posição nem de giro. Raio e largura são medidos nas rodas.
- Física de carro da Jolt (suspensão, motor, câmbio automático, freio; **4x4 por padrão**, porque com tração traseira e motor forte o pneu patina e o câmbio não troca de marcha).
- Mecânica **Controle de Veículo**: W/S acelera e ré (gatilhos no controle), A/D vira, Espaço freio de mão, R desvira; velocímetro na tela; volta ao início se cair do mapa.
- **Câmera em terceira pessoa** seguindo (a que existir, ou uma nova).
- Só funciona com a física Jolt (a física simples não simula carros).

## Porta

Pivô na **dobradiça** (ponta -X ou +X, no pé da porta), o modelo dentro sem sair do lugar, colisor que gira junto, **Interagível** (tecla E, opcional) e **Porta** (ângulo, tempo, trancada, item exigido, gastar o item, fechar sozinha).

## Coletável

Mecânica **Coletável** com item, categoria e quantidade detectados, raio de pegar, giro e flutuação; vai para o Inventário de quem encosta.

## Inventário entre cenas e no save

O **Inventário** guarda os itens e o item equipado no save do jogo (`Save.Set`, chave "inventario", opção "Guardar entre cenas e no save"). Assim os itens continuam ao trocar de cena (`Game.LoadScene`), são gravados com `Save.Write` e voltam com `Save.Read` + ação **Carregar**. Cada Play no editor começa do zero. Dois inventários diferentes precisam de "Nome no save" diferentes.

## Modelos glTF com peças repetidas

Ao importar um glTF sem esqueleto (até 128 peças), peças que dividem o mesmo material (as 4 rodas com o material "pneu", os dois braços) agora viram partes separadas, com o nome do nó, para poderem ser mexidas sozinhas. Cenas antigas que apontavam para a peça juntada continuam abrindo igual. Modelo de exemplo: `Assets/Models/carrinho.gltf`.

## Frente dos modelos

Na jogabilidade, a frente é **+Z** (padrão glTF/Mixamo e `obj.forward` no Lua). Para modelo virado para -Z, escolha "Frente do modelo: -Z" nas opções; o modelo é girado 180° dentro da cápsula.

## Lua (novo)

`obj:GetChildren()`, `obj:FindAnimated()` (o próprio objeto ou o primeiro filho com animador) e `obj:HasAnimation("Walk")`.

## Código

A análise e a montagem ficam em `Editor/SmartSetup.h/.cpp`, sem interface, e são testadas nos cenários 31 e 32. A interface (cartão, janela de opções, botão no Inspetor) fica em `Editor/EditorSmartSetup.cpp`.
