-- PilotoIA.lua: piloto do computador para a corrida.
--
-- Segue a rota (Game.data.rota: pontos com a velocidade de cada trecho,
-- montada pelo CorridaDados.lua), olhando mais longe quanto mais rapido.
-- Freia antes das curvas. Se ficar preso ou cair, volta para a rota.

local PilotoIA = {
    props = {
        ritmo = 0.9,          -- 1 = velocidade maxima da rota; menos = mais calmo
        olhar = 9,            -- metros a frente (mais a velocidade)
    },
}

function PilotoIA:Start()
    self.i = nil
    self.preso = 0
end

local function plano(v) return Vec3(v.x, 0, v.z) end

function PilotoIA:MaisPerto(rota)
    local p = plano(self.object.position)
    local melhor, idx = 1e9, 1
    for k, q in ipairs(rota) do
        local d = (Vec3(q.x, 0, q.z) - p):Length()
        if d < melhor then melhor, idx = d, k end
    end
    return idx
end

function PilotoIA:Update(dt)
    local o = self.object
    local rota = Game.data.rota
    if not rota or not o:HasVehicle() then return end
    if not self.i then self.i = self:MaisPerto(rota) end

    if not Game.data.largada then
        o.vehicleThrottle = 0
        o.vehicleSteering = 0
        o.vehicleHandbrake = 1
        return
    end
    o.vehicleHandbrake = 0

    local n = #rota
    local pos = plano(o.position)
    -- avanca os pontos que ja passaram
    for _ = 1, 8 do
        local q = rota[self.i]
        local prox = rota[self.i % n + 1]
        local seg = Vec3(prox.x - q.x, 0, prox.z - q.z)
        if (pos - Vec3(q.x, 0, q.z)):Dot(seg) > 0 then self.i = self.i % n + 1 else break end
    end

    local vel = math.abs(o.vehicleSpeed) / 3.6
    local passos = math.max(1, math.floor((self.olhar + vel * 0.6) / 6))
    local alvo = rota[(self.i + passos - 1) % n + 1]
    local dir = Vec3(alvo.x, 0, alvo.z) - pos
    local frente = plano(o.forward):Normalized()
    local esquerda = plano(o.right):Normalized()          -- eixo +X do carro = esquerda
    local angulo = math.atan(dir:Dot(esquerda), dir:Dot(frente))
    o.vehicleSteering = math.max(-1, math.min(1, -angulo * 2.2))

    -- velocidade: a menor dos proximos trechos (freia antes da curva)
    local desejada = 1e9
    for k = 0, passos + 4 do desejada = math.min(desejada, rota[(self.i + k - 1) % n + 1].v) end
    desejada = desejada * self.ritmo
    local erro = desejada - vel
    if erro > 0 then
        o.vehicleThrottle = math.min(1, erro / 4 + 0.3)
        o.vehicleBrake = 0
    else
        o.vehicleThrottle = 0
        o.vehicleBrake = math.min(1, -erro / 5)
    end

    -- preso (bateu) ou caiu: volta para a rota
    if vel < 1.5 then self.preso = self.preso + dt else self.preso = 0 end
    if self.preso > 3 or o.position.y < (Game.data.agua or -100) - 0.8 or o.up.y < 0.2 then
        local q = rota[self.i]
        local prox = rota[self.i % n + 1]
        o.position = Vec3(q.x, q.y + 1.2, q.z)
        o.rotation = Vec3(0, math.deg(math.atan(prox.x - q.x, prox.z - q.z)), 0)
        o.velocity = Vec3.zero
        o.angularVelocity = Vec3.zero
        self.preso = 0
    end
end

return PilotoIA
