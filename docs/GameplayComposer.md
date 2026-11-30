# Vertex Gameplay Composer

Mecânicas prontas que se colocam nos objetos e se configuram no Inspetor, sem programar. Por trás de cada uma há um script Lua que pode ser aberto e personalizado.

## Como usar

1. Selecione um objeto e clique em **Adicionar mecânica** (fim do Inspetor).
2. Ajuste os parâmetros (tecla, distância, item exigido, sons...).
3. Em **Conexões**, ligue um evento a uma ação em outro objeto: *Quando* `Abriu` → *Alvo* `Lâmpada` → *Faz* `Ligar/Desligar → Ligar`.
4. Aperte Play.

Um objeto pode ter várias mecânicas (ex.: Interagível + Porta). Elas também conversam entre si sem conexão: a Porta ouve o "Interagiu" do Interagível do mesmo objeto.

## Biblioteca (Assets/Mechanics)

| Mecânica | Faz | Eventos | Ações |
|---|---|---|---|
| Interagível | chegar perto + tecla (E / botão X) | Interagiu, Entrou no alcance, Saiu do alcance | Ligar, Desligar |
| Porta | gira, desliza ou toca animação; trancada; exige item; fecha sozinha; sons | Abriu, Fechou, Trancou, Destrancou, Tentou abrir trancada | Abrir, Fechar, Alternar, Trancar, Destrancar |
| Coletável | gira, flutua, vai para o Inventário de quem encosta | Coletado | Mostrar, Esconder |
| Inventário | itens com quantidade e categoria, item equipado, lista na tela (tecla I), limite; guardado entre cenas e no save | Item adicionado, Item removido, Equipou, Cheio | Adicionar, Remover, Equipar, Limpar, Carregar |
| Área de gatilho | caixa invisível que avisa entrada e saída | Entrou, Saiu | Ligar, Desligar |
| Ligar/Desligar | liga/desliga o objeto, a luz ou as partículas | Ligou, Desligou | Ligar, Desligar, Alternar |
| Inimigo | patrulha entre pontos (ou vaga), persegue quando vê/ouve, ataca de perto, desiste se perder o alvo; animações opcionais | Viu o alvo, Perdeu o alvo, Atacou, Chegou ao ponto, Morreu | Perseguir, Patrulhar, Parar |
| Causar dano | espinhos, lava, armadilhas, projéteis (raio, intervalo, times, empurrão, sumir ao acertar) | Acertou, Matou | Ligar, Desligar |
| Barra de vida | barra em cima do objeto ou no canto da tela | Vida baixa | Mostrar, Esconder |
| Controle de Personagem | WASD/analógico relativo à câmera, correr, pular, atacar, troca de animações | Pulou, Atacou, Caiu do mapa, Morreu | Ligar, Desligar, Voltar ao início |
| Controle de Veículo | W/S/gatilhos acelera e ré, A/D vira, freio de mão, desvirar, velocímetro, volta se cair | Desvirou, Caiu do mapa | Ligar, Desligar, Voltar ao início |
| Câmera em terceira pessoa | segue o alvo; mouse/analógico gira, roda aproxima, desvia de paredes | — | Ligar, Desligar, Trocar alvo |

"Quem interage/pega" vazio = o jogador: o objeto mais perto com **Inventário** (ou chamado "Jogador").

Inimigo, Causar dano e Barra de vida usam os sistemas de Vida, percepção e navegação da engine (veja `docs/VidaNavegacao.md`).

## Código

- **Abrir código** abre o `.lua` da mecânica.
- **Personalizar** copia o script para `Assets/Scripts/Mecanicas/` no projeto; só aquele objeto passa a usar a cópia. **Usar a da biblioteca** volta ao original (a cópia não é apagada).
- Mecânicas novas: crie um `.lua` em `Assets/Mechanics/` do projeto com a tabela `mechanic`:

```lua
local Alavanca = {
    mechanic = {
        name = "Alavanca", category = "Interação", icon = "power",
        description = "Liga e desliga ao interagir.",
        events = { "Ligou", "Desligou" },
        actions = { "Alternar" },
        params = {
            { "ligada", false, label = "Começa ligada" },
            { "som", "", label = "Som", tipo = "som" },
        },
    },
}
function Alavanca:Alternar() self.ligada = not self.ligada; self:Emit(self.ligada and "Ligou" or "Desligou") end
function Alavanca:OnMechanicEvent(mecanica, evento, quem) if evento == "Interagiu" then self:Alternar() end end
return Alavanca
```

Tipos de parâmetro: número (com `min`/`max`), `true/false`, texto (com `opcoes = {...}` vira lista), `Vec3(...)`. `tipo` muda o campo: `"objeto"` (lista de objetos da cena), `"som"` (arraste um som), `"item"`, `"tecla"`, `"animacao"`. `dica` vira a dica do campo.

## Nos scripts Lua

```lua
local porta = Scene.Find("Porta")
porta:Send("Abrir")                       -- chama a ação em todas as mecânicas do objeto
porta:GetMechanic("Porta").trancada       -- lê o estado
porta:HasMechanic("Porta")
local inv = Scene.Find("Jogador"):GetMechanic("Inventário")
inv:Add("Moeda", 5, "Moeda")  inv:Has("Chave")  inv:Count("Moeda")  inv:Remove("Poção", 1)  inv:Equip("Espada")
Gameplay.FindWithMechanic("Coletável")    -- lista de objetos
```

Dentro de uma mecânica: `self:Emit(evento, valor)`, `self:Sibling("Outra")`, `self:FindActor(nome, distancia)`, `self:Nearest("Mecânica", distancia)`.

O script comum do objeto (Script Lua) recebe `OnMechanicEvent(mecanica, evento, valor)` das mecânicas do mesmo objeto.

## Arquivo e jogo exportado

A cena guarda as mecânicas em `"mechanics"` (tipo, script, parâmetros mudados, conexões). A exportação leva só os scripts das mecânicas usadas. Conexões para um objeto que não existe avisam uma vez no console; conexões em círculo param depois de 16 repasses.
