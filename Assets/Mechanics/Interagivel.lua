-- Mecanica "Interagível" (Vertex Gameplay Composer)
--
-- O jogador chega perto, aperta uma tecla e o objeto reage. Sozinha ela
-- so avisa "Interagiu"; outras mecanicas do mesmo objeto (Porta,
-- Ligar/Desligar...) ou as conexoes do inspetor decidem o que acontece.
--
-- Outras mecanicas podem trocar o texto na tela: inter.prompt = "Abrir".

local Interagivel = {
    mechanic = {
        name = "Interagível",
        category = "Interação",
        icon = "hand",
        description = "O jogador chega perto, aperta uma tecla e o objeto reage (abre, liga, fala...).",
        events = { "Interagiu", "Entrou no alcance", "Saiu do alcance" },
        actions = { "Ligar", "Desligar" },
        params = {
            { "tecla", "E", label = "Tecla", tipo = "tecla" },
            { "botao", "x", label = "Botão do controle", opcoes = { "a", "b", "x", "y" } },
            { "distancia", 2.5, label = "Distância", min = 0.5, max = 30, dica = "Metros entre o jogador e o objeto" },
            { "texto", "Interagir", label = "Texto na tela" },
            { "quem", "", label = "Quem interage", tipo = "objeto", dica = "Vazio = o jogador (objeto com Inventário ou chamado Jogador)" },
            { "umaVez", false, label = "Só uma vez" },
        },
    },
}

function Interagivel:Start()
    self.ligado = true
    self.usado = false
    self.dentro = false
    self.ator = nil
end

function Interagivel:Update(dt)
    if not self.ligado or (self.umaVez and self.usado) then
        return
    end

    local ator = self:FindActor(self.quem, self.distancia)
    local dentro = ator ~= nil

    if dentro ~= self.dentro then
        self.dentro = dentro
        self:Emit(dentro and "Entrou no alcance" or "Saiu do alcance", ator or self.ator)
    end

    self.ator = ator

    if not dentro then
        return
    end

    UI.TextCentered("[" .. self.tecla .. "]  " .. (self.prompt or self.texto), UI.Height() * 0.80, 26, Vec3(0.9, 0.97, 1.0))

    local pressed = Input.WasKeyPressed(self.tecla)
    if not pressed and Input.HasGamepad() then
        pressed = Input.WasButtonPressed(self.botao)
    end

    if pressed then
        self.usado = true
        self:Emit("Interagiu", ator)
    end
end

function Interagivel:Ligar()
    self.ligado = true
end

function Interagivel:Desligar()
    self.ligado = false
end

return Interagivel
