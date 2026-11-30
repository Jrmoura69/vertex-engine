-- Mecanica "Controle de Personagem" (Vertex Gameplay Composer)
--
-- WASD / analogico anda (relativo a camera), Shift corre, Espaco pula,
-- clique esquerdo ataca quem tem Vida na frente. Troca as animacoes do
-- modelo (parado, andando, correndo, pulando, atacando, morrendo).
--
-- Use num objeto com colisor capsula e corpo "Character" (o Smart Setup
-- monta isso sozinho). O modelo animado pode ser o proprio objeto ou um
-- filho: a mecanica acha.

local Controle = {
    mechanic = {
        name = "Controle de Personagem",
        category = "Personagem",
        icon = "player",
        description = "WASD/analógico anda, Shift corre, Espaço pula, clique ataca. Troca as animações do modelo.",
        events = { "Pulou", "Atacou", "Caiu do mapa", "Morreu" },
        actions = { "Ligar", "Desligar", "Voltar ao início" },
        params = {
            { "velocidade", 4.0, label = "Velocidade (m/s)", min = 0, max = 30 },
            { "correr", 7.0, label = "Correndo (m/s)", min = 0, max = 40 },
            { "pulo", 1.2, label = "Altura do pulo (m)", min = 0, max = 20 },
            { "giro", 720, label = "Giro (graus/s)", min = 30, max = 2000 },
            { "teclaCorrer", "Shift", label = "Tecla correr", tipo = "tecla" },
            { "teclaPular", "Space", label = "Tecla pular", tipo = "tecla" },
            { "atacar", true, label = "Pode atacar", dica = "Clique esquerdo (ou botão X do controle)" },
            { "dano", 15, label = "Dano do ataque", min = 0, max = 10000 },
            { "alcance", 1.6, label = "Alcance do ataque", min = 0.2, max = 20 },
            { "intervaloAtaque", 0.5, label = "Intervalo do ataque (s)", min = 0.05, max = 10 },
            { "alturaQueda", -20, label = "Volta ao início abaixo de (y)", min = -1000, max = 1000 },
            { "animParado", "Idle", label = "Animação parado", tipo = "animacao" },
            { "animAndar", "Walk", label = "Animação andando", tipo = "animacao" },
            { "animCorrer", "Run", label = "Animação correndo", tipo = "animacao" },
            { "animPular", "Jump", label = "Animação pulando", tipo = "animacao" },
            { "animAtacar", "Attack", label = "Animação atacando", tipo = "animacao" },
            { "animMorrer", "Death", label = "Animação morrendo", tipo = "animacao" },
            { "dica", "", label = "Texto de ajuda na tela" },
        },
    },
}

function Controle:Start()
    self.ligado = true
    self.inicio = self.object.position
    self.modelo = self.object:FindAnimated()
    self.animAtual = nil
    self.recarga = 0
    self.atacando = 0
    self.morto = false
end

-- O modelo com o Movimento ligado (no Inspetor) escolhe sozinho parado,
-- andando, correndo, pulando, caindo e aterrissando; aqui so ataque e morte.
function Controle:Automatico()
    local m = self.modelo
    return m and m:IsValid() and m.autoAnimate
end

-- Toca uma animacao por cima do Movimento (uma vez; segurar = fica no fim).
function Controle:PorCima(nome, segurar)
    local m = self.modelo
    if nome ~= "" and m:HasAnimation(nome) then m:PlayAnimationOnce(nome, 0.12, segurar) end
end

-- Toca a animacao se o modelo tiver (senao tenta a de andar, depois nada).
function Controle:Animar(nome, alternativa, velocidade)
    local m = self.modelo
    if not (m and m:IsValid()) then return end
    if nome == "" or not m:HasAnimation(nome) then nome = alternativa or "" end
    if nome == "" or not m:HasAnimation(nome) then return end
    if velocidade then m.animationSpeed = velocidade end
    if nome ~= self.animAtual then
        self.animAtual = nome
        m:PlayAnimation(nome, 0.2)
    end
end

function Controle:Atacar()
    self.recarga = self.intervaloAtaque
    self.atacando = 0.35
    if self:Automatico() then self:PorCima(self.animAtacar, false) end
    local aqui = self.object.worldPosition
    local frente = self.object.forward:Flat():Normalized()

    for _, alvo in ipairs(Gameplay.FindWithHealth()) do
        if alvo ~= self.object and not alvo.isDead then
            local d = alvo.worldPosition - aqui
            local plano = Vec3(d.x, 0, d.z)
            local distancia = plano:Length()
            -- Na frente (cone de ~120 graus) e perto.
            if distancia <= self.alcance and (distancia < 0.3 or plano:Normalized():Dot(frente) > 0.5) then
                alvo:Damage(self.dano, self.object)
            end
        end
    end

    self:Emit("Atacou")
end

function Controle:Update(dt)
    local o = self.object

    if o:HasHealth() and o.isDead then
        if not self.morto then
            self.morto = true
            o.velocity = Vec3(0, o.velocity.y, 0)
            if self:Automatico() then self:PorCima(self.animMorrer, true)
            else self:Animar(self.animMorrer, nil, 1.0) end
            self:Emit("Morreu")
        end
        return
    end
    if self.morto and self:Automatico() then self.modelo:StopAnimation() end
    self.morto = false

    if not self.ligado then return end

    -- Direcao relativa a camera (no plano do chao).
    local camera = Scene.camera
    local frente = camera.forward:Flat():Normalized()
    local direita = camera.right:Flat():Normalized()
    local mover = direita * Input.GetAxis("Horizontal") + frente * Input.GetAxis("Vertical")
    if mover:Length() > 1 then mover = mover:Normalized() end

    local correndo = Input.IsKeyDown(self.teclaCorrer) or (Input.HasGamepad() and Input.IsButtonDown("b"))
    local velocidade = correndo and self.correr or self.velocidade
    local v = o.velocity
    o.velocity = Vec3(mover.x * velocidade, v.y, mover.z * velocidade)

    if o.grounded and self.pulo > 0 and (Input.WasKeyPressed(self.teclaPular) or (Input.HasGamepad() and Input.WasButtonPressed("a"))) then
        o.velocity = Vec3(o.velocity.x, math.sqrt(2 * 9.81 * self.pulo), o.velocity.z)
        self:Emit("Pulou")
    end

    -- Vira para onde anda (frente = +Z, como os modelos glTF), girando suave.
    if mover:Length() > 0.1 then
        local desejado = math.deg(math.atan(mover.x, mover.z))
        local atual = o.rotation.y
        local delta = (desejado - atual + 180) % 360 - 180
        local passo = self.giro * dt
        o.rotation = Vec3(0, atual + math.max(-passo, math.min(passo, delta)), 0)
    end

    -- Ataque
    self.recarga = math.max(0, self.recarga - dt)
    self.atacando = math.max(0, self.atacando - dt)
    if self.atacar and self.recarga <= 0 and (Input.WasMousePressed(1) or (Input.HasGamepad() and Input.WasButtonPressed("x"))) then
        self:Atacar()
    end

    -- Animacao
    local quanto = mover:Length()
    if self:Automatico() then
        -- o Movimento cuida
    elseif self.atacando > 0 then
        self:Animar(self.animAtacar, nil, 1.0)
    elseif not o.grounded then
        self:Animar(self.animPular, nil, 1.0)
    elseif quanto > 0.1 then
        if correndo then self:Animar(self.animCorrer, self.animAndar, 1.0)
        else self:Animar(self.animAndar, nil, 0.6 + quanto * 0.6) end
    else
        self:Animar(self.animParado, nil, 1.0)
    end

    if o.worldPosition.y < self.alturaQueda then
        self:Emit("Caiu do mapa")
        self["Voltar ao início"](self)
    end

    if self.dica ~= "" then
        UI.Rect(16, 14, 12 + #self.dica * 10, 44, Vec3(0, 0, 0), 0.45)
        UI.Text(self.dica, 28, 24, 20, Vec3(1, 1, 1))
    end
end

function Controle:Ligar()
    self.ligado = true
end

function Controle:Desligar()
    self.ligado = false
    self.object.velocity = Vec3(0, self.object.velocity.y, 0)
end

Controle["Voltar ao início"] = function(self)
    self.object.position = self.inicio
    self.object.velocity = Vec3.zero
end

return Controle
