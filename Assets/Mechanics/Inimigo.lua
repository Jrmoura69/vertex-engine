-- Mecanica "Inimigo" (Vertex Gameplay Composer)
--
-- Patrulha entre pontos (ou vaga por perto), persegue o alvo quando o vê
-- ou ouve, ataca de perto e desiste se perder o alvo de vista.
-- Usa as peças da engine: Agente de navegação (anda desviando de
-- obstáculos), percepção (obj:CanSee) e Vida/dano (alvo:Damage).
--
-- Se o objeto não tiver Agente de navegação, a mecânica coloca um.

local Inimigo = {
    mechanic = {
        name = "Inimigo",
        category = "Combate",
        icon = "enemy",
        description = "Patrulha, persegue quando vê o alvo, ataca de perto e desiste se o perder de vista.",
        events = { "Viu o alvo", "Perdeu o alvo", "Atacou", "Chegou ao ponto", "Morreu" },
        actions = { "Perseguir", "Patrulhar", "Parar" },
        params = {
            { "alvo", "", label = "Alvo", tipo = "objeto", dica = "Vazio = o jogador (objeto com Inventário ou chamado Jogador)" },
            { "pontos", "", label = "Pontos de patrulha", dica = "Nomes de objetos separados por vírgula (ex.: P1, P2, P3)" },
            { "vagar", 0, label = "Vagar (raio)", min = 0, max = 50, dica = "Sem pontos: anda a esmo até esta distância de onde começou (0 = fica parado)" },
            { "espera", 1.0, label = "Espera no ponto (s)", min = 0, max = 30 },
            { "velocidadePatrulha", 2.0, label = "Velocidade patrulhando", min = 0, max = 20 },
            { "velocidadePerseguir", 4.5, label = "Velocidade perseguindo", min = 0, max = 30 },
            { "visao", 15, label = "Distância da visão", min = 0, max = 200 },
            { "angulo", 120, label = "Ângulo da visão", min = 10, max = 360 },
            { "alturaOlhos", 0.6, label = "Altura dos olhos", min = -2, max = 5 },
            { "ouvir", 3, label = "Ouve até (metros)", min = 0, max = 50, dica = "Percebe o alvo por perto mesmo sem ver" },
            { "esquecer", 3, label = "Desiste após (s)", min = 0, max = 60, dica = "Tempo sem ver o alvo até voltar a patrulhar" },
            { "alcance", 1.6, label = "Alcance do ataque", min = 0.2, max = 50 },
            { "dano", 10, label = "Dano", min = 0, max = 10000 },
            { "intervalo", 1.0, label = "Intervalo dos ataques (s)", min = 0.05, max = 30 },
            { "animParado", "Idle", label = "Animação parado", tipo = "animacao" },
            { "animAndar", "Walk", label = "Animação andando", tipo = "animacao" },
            { "animCorrer", "Run", label = "Animação correndo", tipo = "animacao" },
            { "animAtacar", "Attack", label = "Animação atacando", tipo = "animacao" },
            { "animMorrer", "Death", label = "Animação morrendo", tipo = "animacao" },
        },
    },
}

local function Separar(texto)
    local lista = {}
    for parte in tostring(texto or ""):gmatch("[^,]+") do
        local nome = parte:match("^%s*(.-)%s*$")
        if nome ~= "" then table.insert(lista, nome) end
    end
    return lista
end

function Inimigo:Start()
    if not self.object:HasNavAgent() then self.object:AddNavAgent(self.velocidadePatrulha) end
    self.inicio = self.object.worldPosition
    self.estado = "patrulha"
    self.ponto = 0
    self.esperando = 0
    self.semVer = 0
    self.recarga = 0
    self.repath = 0
    self.morto = false
    self.animAtual = nil
    self.modelo = self.object:FindAnimated()
    self.nomesPontos = Separar(self.pontos)
    self:ProximoPonto()
end

-- O modelo animado pode ser o proprio objeto ou um filho (Smart Setup).
function Inimigo:Animar(nome, alternativa)
    local m = self.modelo
    if not (m and m:IsValid()) then return end

    -- Com o Movimento ligado no modelo, parado/andando/correndo sao automaticos:
    -- aqui so o ataque (de novo a cada golpe) e a morte (fica no fim).
    if m.autoAnimate then
        if (nome == self.animAtacar or nome == self.animMorrer) and nome ~= "" and m:HasAnimation(nome) then
            if nome ~= self.animAtual or m.animation ~= nome then
                self.animAtual = nome
                m:PlayAnimationOnce(nome, 0.15, nome == self.animMorrer)
            end
        else
            self.animAtual = nil
        end
        return
    end
    if nome == "" or not m:HasAnimation(nome) then nome = alternativa or "" end
    if nome == "" or nome == self.animAtual or not m:HasAnimation(nome) then return end
    self.animAtual = nome
    m:PlayAnimation(nome, 0.2)
end

function Inimigo:ProximoPonto()
    self.object.moveSpeed = self.velocidadePatrulha

    if #self.nomesPontos > 0 then
        for _ = 1, #self.nomesPontos do
            self.ponto = self.ponto % #self.nomesPontos + 1
            local ponto = Scene.Find(self.nomesPontos[self.ponto])
            if ponto and self.object:MoveTo(ponto.worldPosition) then return end
        end
    elseif self.vagar > 0 then
        for _ = 1, 6 do
            local a = math.random() * 6.2832
            local r = math.sqrt(math.random()) * self.vagar
            local destino = self.inicio + Vec3(math.cos(a) * r, 0, math.sin(a) * r)
            if self.object:MoveTo(destino) then return end
        end
    end
end

-- Viu ou ouviu o alvo?
function Inimigo:Percebe(alvo)
    if not alvo or alvo.isDead then return false, math.huge end
    local ve, distancia = self.object:CanSee(alvo, self.visao, self.angulo, self.alturaOlhos)
    if not ve then distancia = (alvo.worldPosition - self.object.worldPosition):Length() end
    return ve or distancia <= self.ouvir, distancia
end

function Inimigo:Update(dt)
    if self.morto then return end

    if self.object.isDead then
        self.morto = true
        self.object:StopMoving()
        self:Animar(self.animMorrer)
        self:Emit("Morreu")
        return
    end

    self.recarga = math.max(0, self.recarga - dt)
    local alvo = self:FindActor(self.alvo)
    local percebe, distancia = self:Percebe(alvo)

    if self.estado == "parado" then
        self:Animar(self.animParado)
        return
    end

    if percebe then
        self.semVer = 0
        if self.estado ~= "perseguir" then
            self.estado = "perseguir"
            self:Emit("Viu o alvo", alvo)
        end
    elseif self.estado == "perseguir" then
        self.semVer = self.semVer + dt
        if self.semVer >= self.esquecer then
            self.estado = "patrulha"
            self:Emit("Perdeu o alvo", alvo)
            self:ProximoPonto()
        end
    end

    if self.estado == "perseguir" and alvo then
        if distancia <= self.alcance then
            -- Ataca: para, vira para o alvo e bate a cada intervalo.
            self.object:StopMoving()
            local d = alvo.worldPosition - self.object.worldPosition
            local rot = self.object.rotation
            self.object.rotation = Vec3(rot.x, math.deg(math.atan(d.x, d.z)), rot.z)
            self:Animar(self.animAtacar)

            if self.recarga <= 0 then
                self.recarga = self.intervalo
                local aplicado = alvo:Damage(self.dano, self.object)
                self:Emit("Atacou", alvo)
                self.ultimoDano = aplicado
            end
        else
            self.object.moveSpeed = self.velocidadePerseguir
            self.repath = self.repath - dt
            if self.repath <= 0 or not self.object.isMoving then
                self.repath = 0.4
                self.object:MoveTo(alvo)
            end
            self:Animar(self.animCorrer, self.animAndar)
        end
        return
    end

    -- Patrulha
    if self.object.isMoving then
        self:Animar(self.animAndar)
    else
        self:Animar(self.animParado)
        if self.esperando > 0 then
            self.esperando = self.esperando - dt
            if self.esperando <= 0 then self:ProximoPonto() end
        elseif #self.nomesPontos > 0 or self.vagar > 0 then
            self.esperando = math.max(self.espera, 0.01)
        end
    end
end

function Inimigo:OnArrive()
    if self.estado == "patrulha" then
        self.esperando = math.max(self.espera, 0.01)
        self:Emit("Chegou ao ponto")
    end
end

-- Levou dano: vai atrás de quem bateu.
function Inimigo:OnDamage(dano, quem)
    if self.morto then return end
    if quem and quem ~= self.object then
        self.estado = "perseguir"
        self.semVer = 0
    end
end

function Inimigo:Perseguir()
    self.estado = "perseguir"
    self.semVer = 0
end

function Inimigo:Patrulhar()
    self.estado = "patrulha"
    self:ProximoPonto()
end

function Inimigo:Parar()
    self.estado = "parado"
    self.object:StopMoving()
end

return Inimigo
