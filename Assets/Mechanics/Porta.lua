-- Mecanica "Porta" (Vertex Gameplay Composer)
--
-- Abre e fecha girando, deslizando ou tocando uma animação. Pode começar
-- trancada e exigir um item do Inventário de quem abre (a chave).
-- Com "Interagível" no mesmo objeto, abre com a tecla de interagir.
--
-- Pelo script: porta:GetMechanic("Porta"):Abrir()   ou   porta:Send("Abrir")

local Porta = {
    mechanic = {
        name = "Porta",
        category = "Interação",
        icon = "door",
        description = "Abre e fecha (girando, deslizando ou com animação). Pode ficar trancada e exigir uma chave.",
        events = { "Abriu", "Fechou", "Trancou", "Destrancou", "Tentou abrir trancada" },
        actions = { "Abrir", "Fechar", "Alternar", "Trancar", "Destrancar" },
        params = {
            { "movimento", "girar", label = "Movimento", opcoes = { "girar", "deslizar", "animação" } },
            { "angulo", 90, label = "Ângulo (graus)", min = -180, max = 180, dica = "Girar: quanto a porta gira em volta do próprio eixo" },
            { "deslocamento", Vec3(0, 2.5, 0), label = "Deslocar (metros)", dica = "Deslizar: para onde a porta vai ao abrir" },
            { "animacao", "Open", label = "Animação de abrir", tipo = "animacao", dica = "Animação: nome da animação do modelo" },
            { "animacaoFechar", "", label = "Animação de fechar", tipo = "animacao" },
            { "tempo", 0.6, label = "Tempo (s)", min = 0.05, max = 10 },
            { "abrirAoInteragir", true, label = "Abrir com Interagível" },
            { "comecaAberta", false, label = "Começa aberta" },
            { "trancada", false, label = "Começa trancada" },
            { "chave", "", label = "Exige item", tipo = "item", dica = "Nome do item no Inventário de quem abre (vazio = só a ação Destrancar)" },
            { "gastarChave", false, label = "Gasta o item" },
            { "fecharSozinha", 0, label = "Fecha sozinha após (s)", min = 0, max = 120, dica = "0 = fica aberta" },
            { "somAbrir", "", label = "Som ao abrir", tipo = "som" },
            { "somTrancada", "", label = "Som trancada", tipo = "som" },
        },
    },
}

local function Suave(t)
    return t * t * (3 - 2 * t)
end

function Porta:Start()
    self.posicaoFechada = self.object.position
    self.rotacaoFechada = self.object.rotation
    self.aberta = self.comecaAberta
    self.t = self.aberta and 1 or 0
    self.abertaHa = 0
    self.mensagem = nil
    self.mensagemTempo = 0

    -- Com colisor parado, vira Kinematic: a física acompanha a porta.
    if self.movimento ~= "animação" and self.object.bodyType == "static" then
        self.object.bodyType = "kinematic"
    end

    self:Aplicar()
end

function Porta:Aplicar()
    local k = Suave(self.t)

    if self.movimento == "girar" then
        self.object.rotation = self.rotacaoFechada + Vec3(0, self.angulo * k, 0)
    elseif self.movimento == "deslizar" then
        self.object.position = self.posicaoFechada + self.deslocamento * k
    end
end

function Porta:Update(dt)
    local alvo = self.aberta and 1 or 0

    if self.t ~= alvo and self.movimento ~= "animação" then
        local passo = dt / math.max(self.tempo, 0.01)
        if alvo > self.t then self.t = math.min(alvo, self.t + passo) else self.t = math.max(alvo, self.t - passo) end
        self:Aplicar()
    end

    if self.aberta and self.fecharSozinha > 0 then
        self.abertaHa = self.abertaHa + dt
        if self.abertaHa >= self.fecharSozinha then self:Fechar() end
    end

    -- Texto do Interagível do mesmo objeto.
    local inter = self:Sibling("Interagível")
    if inter then
        if self.trancada then
            inter.prompt = self.chave ~= "" and ("Trancada (precisa de " .. self.chave .. ")") or "Trancada"
        else
            inter.prompt = self.aberta and "Fechar" or "Abrir"
        end
    end

    if self.mensagem then
        self.mensagemTempo = self.mensagemTempo - dt
        UI.TextCentered(self.mensagem, UI.Height() * 0.72, 26, Vec3(1.0, 0.6, 0.45))
        if self.mensagemTempo <= 0 then self.mensagem = nil end
    end
end

-- Quem esta abrindo: o objeto passado pelo evento (o jogador).
local function QuemAbre(arg, from)
    if type(arg) == "userdata" and arg.IsValid and arg:IsValid() then return arg end
    return nil
end

function Porta:TentarDestrancar(ator)
    if not self.trancada then return true end

    if self.chave ~= "" and ator then
        local inventario = ator:GetMechanic("Inventário")
        if inventario and inventario:Has(self.chave) then
            if self.gastarChave then inventario:Remove(self.chave, 1) end
            self:Destrancar()
            return true
        end
    end

    self.mensagem = self.chave ~= "" and ("Trancada. Precisa de: " .. self.chave) or "Trancada."
    self.mensagemTempo = 2
    if self.somTrancada ~= "" then Audio.PlayAt(self.somTrancada, self.object.worldPosition) end
    self:Emit("Tentou abrir trancada", ator)
    return false
end

function Porta:Abrir(arg, from)
    if self.aberta then return end
    if not self:TentarDestrancar(QuemAbre(arg, from)) then return end

    self.aberta = true
    self.abertaHa = 0

    if self.movimento == "animação" and self.object:HasAnimator() then
        self.object:PlayAnimation(self.animacao)
        self.object.animationLoop = false
    end

    if self.somAbrir ~= "" then Audio.PlayAt(self.somAbrir, self.object.worldPosition) end
    self:Emit("Abriu", QuemAbre(arg, from))
end

function Porta:Fechar(arg, from)
    if not self.aberta then return end
    self.aberta = false

    if self.movimento == "animação" and self.object:HasAnimator() then
        local nome = self.animacaoFechar ~= "" and self.animacaoFechar or self.animacao
        self.object:PlayAnimation(nome)
        self.object.animationLoop = false
    end

    self:Emit("Fechou", QuemAbre(arg, from))
end

function Porta:Alternar(arg, from)
    if self.aberta then self:Fechar(arg, from) else self:Abrir(arg, from) end
end

function Porta:Trancar()
    if self.trancada then return end
    self.trancada = true
    self:Emit("Trancou")
end

function Porta:Destrancar()
    if not self.trancada then return end
    self.trancada = false
    self:Emit("Destrancou")
end

-- Interagível no mesmo objeto: a tecla abre/fecha.
function Porta:OnMechanicEvent(mecanica, evento, valor)
    if mecanica == "Interagível" and evento == "Interagiu" and self.abrirAoInteragir then
        self:Alternar(valor)
    end
end

return Porta
