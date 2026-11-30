-- Mecanica "Área de gatilho" (Vertex Gameplay Composer)
--
-- Uma caixa invisivel em volta do objeto: avisa quando o jogador entra
-- e sai. Ligue os eventos a outras mecanicas (abrir porta, acender luz,
-- mostrar mensagem...).

local AreaGatilho = {
    mechanic = {
        name = "Área de gatilho",
        category = "Interação",
        icon = "zone",
        description = "Caixa invisível: avisa quando o jogador entra ou sai (abrir porta, acender luz...).",
        events = { "Entrou", "Saiu" },
        actions = { "Ligar", "Desligar" },
        params = {
            { "tamanho", Vec3(3, 3, 3), label = "Tamanho (metros)" },
            { "quem", "", label = "Quem ativa", tipo = "objeto", dica = "Vazio = o jogador (objeto com Inventário ou chamado Jogador)" },
            { "umaVez", false, label = "Só uma vez" },
            { "mensagem", "", label = "Mensagem ao entrar" },
        },
    },
}

function AreaGatilho:Start()
    self.ligado = true
    self.dentro = nil
    self.usado = false
    self.mensagemTempo = 0
end

function AreaGatilho:Dentro(ator)
    local d = ator.worldPosition - self.object.worldPosition
    local meio = self.tamanho * 0.5
    return math.abs(d.x) <= meio.x and math.abs(d.y) <= meio.y and math.abs(d.z) <= meio.z
end

function AreaGatilho:Update(dt)
    if self.mensagemTempo > 0 then
        self.mensagemTempo = self.mensagemTempo - dt
        UI.TextCentered(self.mensagem, UI.Height() * 0.25, 30)
    end

    if not self.ligado or (self.umaVez and self.usado) then return end

    local ator = self:FindActor(self.quem)
    local agora = (ator and self:Dentro(ator)) and ator or nil

    if agora and not self.dentro then
        self.dentro = agora
        self.usado = true
        if self.mensagem ~= "" then self.mensagemTempo = 2.5 end
        self:Emit("Entrou", agora)
    elseif not agora and self.dentro then
        local saiu = self.dentro
        self.dentro = nil
        self:Emit("Saiu", saiu)
    end
end

function AreaGatilho:Ligar()
    self.ligado = true
end

function AreaGatilho:Desligar()
    self.ligado = false
end

return AreaGatilho
