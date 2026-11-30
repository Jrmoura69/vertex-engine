-- JogadorAnimado.lua: personagem com CONTROLADOR (corpo "Character")
-- e modelo com esqueleto (Idle / Walk / Jump).
--
-- Ligue a um objeto com colisor capsula e corpo Character. O modelo
-- animado fica num objeto filho (prop "modelo"); este script gira o
-- modelo para onde anda e troca as animacoes com mistura suave.
-- O controlador sobe degraus e rampas sozinho.

local Jogador = {
    props = {
        velocidade = 4.0,        -- metros por segundo
        forcaPulo = 6.0,         -- velocidade para cima ao pular
        modelo = "HeroiModelo",  -- filho com o animador
        alturaQueda = -10.0,
        dica = "WASD anda, Espaco pula - suba a escada e a rampa",
    },
}

function Jogador:Start()
    self.inicio = self.object.position
    self.modeloObj = Scene.Find(self.modelo)
end

function Jogador:Update(dt)
    local o = self.object

    -- Direcao relativa a camera (so no plano do chao).
    local camera = Scene.camera
    local frente = camera.forward:Flat():Normalized()
    local direita = camera.right:Flat():Normalized()
    local mover = direita * Input.GetAxis("Horizontal") + frente * Input.GetAxis("Vertical")

    if mover:Length() > 1 then
        mover = mover:Normalized()
    end

    -- Character: voce manda a velocidade; a gravidade e os degraus sao com a engine.
    local v = o.velocity
    o.velocity = Vec3(mover.x * self.velocidade, v.y, mover.z * self.velocidade)

    if o.grounded and (Input.WasKeyPressed("Space") or Input.WasButtonPressed("A")) then
        o.velocity = Vec3(o.velocity.x, self.forcaPulo, o.velocity.z)
    end

    -- Modelo: vira para onde anda e escolhe a animacao.
    local m = self.modeloObj

    if m and m:IsValid() then
        if mover:Length() > 0.1 then
            m.rotation = Vec3(0, math.deg(math.atan(mover.x, mover.z)), 0)
        end

        if not o.grounded then
            m:PlayAnimation("Jump", 0.1)
        elseif mover:Length() > 0.1 then
            m:PlayAnimation("Walk", 0.2)
            m.animationSpeed = 0.6 + mover:Length() * 0.6
        else
            m:PlayAnimation("Idle", 0.3)
            m.animationSpeed = 1.0
        end
    end

    if o.worldPosition.y < self.alturaQueda then
        o.position = self.inicio
        o.velocity = Vec3.zero
    end

    if self.dica ~= "" then
        UI.Rect(16, 14, 12 + #self.dica * 10, 44, Vec3(0, 0, 0), 0.45)
        UI.Text(self.dica, 28, 24, 20, Vec3(1, 1, 1))
    end
end

return Jogador
