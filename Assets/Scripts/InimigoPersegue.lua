-- InimigoPersegue.lua: inimigo que corre atras do alvo quando chega perto.
--
-- Ligue a um objeto com colisor e corpo Dynamic ("Travar rotacao" marcado).
-- Longe do alvo, volta para onde comecou. Encostou no alvo: chama
-- Renascer() no script dele (o JogadorPlataforma tem essa funcao).

local Inimigo = {
    props = {
        alvo = "Jogador",
        velocidade = 2.5,
        raioVisao = 6.0,
        corParado = Vec3(0.55, 0.25, 0.25),
        corCacando = Vec3(0.95, 0.15, 0.1),
    },
}

function Inimigo:Start()
    self.casa = self.object.position
    self.alvoObj = Scene.Find(self.alvo)
end

function Inimigo:Update(dt)
    local o = self.object
    local alvo = self.alvoObj

    if not (alvo and alvo:IsValid()) then
        return
    end

    local paraAlvo = (alvo.worldPosition - o.worldPosition):Flat()
    local cacando = paraAlvo:Length() < self.raioVisao

    local destino
    if cacando then
        destino = paraAlvo
    else
        destino = (self.casa - o.worldPosition):Flat()
    end

    local direcao = Vec3.zero
    if destino:Length() > 0.2 then
        direcao = destino:Normalized()
    end

    local v = o.velocity
    o.velocity = Vec3(direcao.x * self.velocidade, v.y, direcao.z * self.velocidade)

    if cacando then
        o.color = self.corCacando
    else
        o.color = self.corParado
    end
end

function Inimigo:OnCollisionEnter(outro)
    if outro.name == self.alvo and outro.script and outro.script.Renascer then
        outro.script:Renascer()
    end
end

return Inimigo
