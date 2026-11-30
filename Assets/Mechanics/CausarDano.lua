-- Mecanica "Causar dano" (Vertex Gameplay Composer)
--
-- Machuca quem tem Vida e encosta: espinhos, lava, armadilha, bala.
-- Usa a área em volta do objeto (raio), então não precisa de colisor.

local CausarDano = {
    mechanic = {
        name = "Causar dano",
        category = "Combate",
        icon = "damage",
        description = "Machuca quem tem Vida e encosta (espinhos, lava, armadilhas, projéteis).",
        events = { "Acertou", "Matou" },
        actions = { "Ligar", "Desligar" },
        params = {
            { "dano", 10, label = "Dano", min = 0, max = 10000 },
            { "raio", 1.0, label = "Raio", min = 0.05, max = 50 },
            { "intervalo", 0.5, label = "Repetir a cada (s)", min = 0, max = 30, dica = "0 = só uma vez por objeto" },
            { "quem", "todos", label = "Atinge", opcoes = { "todos", "o jogador", "outro time" } },
            { "time", 0, label = "Time desta armadilha", min = 0, max = 16, dica = "Com 'outro time': não fere quem tem este time na Vida" },
            { "sumirAoAcertar", false, label = "Some ao acertar", dica = "Projéteis" },
            { "empurrar", 0, label = "Empurrão", min = 0, max = 50, dica = "Velocidade do empurrão em quem tem corpo físico" },
            { "som", "", label = "Som ao acertar", tipo = "som" },
        },
    },
}

function CausarDano:Start()
    self.ligado = true
    self.ultimo = {}   -- quando cada objeto foi atingido
    self.tempo = 0
end

function CausarDano:Pode(alvo)
    if alvo == self.object or not alvo:HasHealth() or alvo.isDead then return false end
    if self.quem == "o jogador" then
        return alvo:HasMechanic("Inventário") or alvo.name == "Jogador"
    elseif self.quem == "outro time" then
        return self.time == 0 or alvo.team ~= self.time
    end
    return true
end

function CausarDano:Update(dt)
    if not self.ligado then return end
    self.tempo = self.tempo + dt
    local aqui = self.object.worldPosition

    -- Colisor tocando a esfera, ou o centro de quem tem Vida dentro do raio.
    for _, alvo in ipairs(Scene.OverlapSphere(aqui, self.raio)) do
        self:Tentar(alvo)
    end

    for _, alvo in ipairs(Gameplay.FindWithHealth()) do
        if (alvo.worldPosition - aqui):Length() <= self.raio then self:Tentar(alvo) end
    end
end

function CausarDano:Tentar(alvo)
    if not self.ligado or not self:Pode(alvo) then return end
    local id = alvo.id
    local antes = self.ultimo[id]
    if antes and (self.intervalo <= 0 or self.tempo - antes < self.intervalo) then return end

    local aplicado = alvo:Damage(self.dano, self.object)
    if aplicado <= 0 then return end
    self.ultimo[id] = self.tempo

    if self.empurrar > 0 and alvo.bodyType ~= "static" then
        local d = alvo.worldPosition - self.object.worldPosition
        d = Vec3(d.x, 0, d.z)
        if d:Length() > 0.001 then
            local v = d:Normalized() * self.empurrar
            alvo.velocity = Vec3(v.x, math.max(alvo.velocity.y, self.empurrar * 0.4), v.z)
        end
    end

    if self.som ~= "" then Audio.PlayAt(self.som, self.object.worldPosition) end
    self:Emit("Acertou", alvo)
    if alvo.isDead then self:Emit("Matou", alvo) end
    if self.sumirAoAcertar then self.ligado = false; self.object:Destroy() end
end

function CausarDano:Ligar()
    self.ligado = true
end

function CausarDano:Desligar()
    self.ligado = false
end

return CausarDano
