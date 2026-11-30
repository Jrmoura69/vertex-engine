-- Porta.lua: abre (sobe) quando o jogador chega perto com moedas suficientes.
--
-- Ligue a um objeto com colisor e corpo Kinematic (a porta se move pelo
-- script e empurra quem estiver no caminho).

local Porta = {
    props = {
        alvo = "Jogador",
        raio = 3.5,             -- distancia para abrir
        altura = 3.2,           -- quanto sobe
        velocidade = 2.5,       -- metros por segundo
        moedasNecessarias = 3,
    },
}

function Porta:Start()
    self.fechada = self.object.position
    self.alvoObj = Scene.Find(self.alvo)
end

function Porta:Update(dt)
    local alvo = self.alvoObj

    if not (alvo and alvo:IsValid()) then
        return
    end

    local perto = alvo.worldPosition:Distance(self.object.worldPosition) < self.raio
    local moedas = Game.data.moedas or 0
    local liberada = moedas >= self.moedasNecessarias

    local alturaAlvo = self.fechada.y
    if perto and liberada then
        alturaAlvo = self.fechada.y + self.altura
    end

    -- Anda ate a altura alvo sem passar dela.
    local p = self.object.position
    local passo = self.velocidade * dt
    local y = p.y + math.max(-passo, math.min(passo, alturaAlvo - p.y))
    self.object.position = Vec3(p.x, y, p.z)

    if perto and not liberada then
        UI.TextCentered("A porta precisa de " .. self.moedasNecessarias .. " moedas (voce tem " .. moedas .. ")",
                        UI.Height() * 0.75, 28, Vec3(1, 0.6, 0.4))
    end
end

return Porta
