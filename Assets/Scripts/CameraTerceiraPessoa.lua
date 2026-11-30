-- CameraTerceiraPessoa.lua: camera que segue um objeto por tras.
--
-- Ligue a qualquer objeto (um vazio chamado "Camera", por exemplo).
-- Botao direito + mouse (ou analogico direito) gira em volta do alvo.
-- Se uma parede ficar no meio, a camera chega mais perto.

local Camera = {
    props = {
        alvo = "Jogador",
        distancia = 7.0,
        alturaOlhar = 1.0,       -- olha um pouco acima do pe do alvo
        sensibilidade = 0.2,     -- graus por pixel do mouse
        suavidade = 10.0,        -- maior = segue mais rapido
        anguloInicial = 20.0,    -- inclinacao para baixo, em graus
    },
}

function Camera:Start()
    self.giro = 0
    self.inclinacao = self.anguloInicial
    self.alvoObj = Scene.Find(self.alvo)

    if not self.alvoObj then
        Log("CameraTerceiraPessoa: nao achei o objeto '" .. self.alvo .. "'")
    end
end

function Camera:Update(dt)
    if not (self.alvoObj and self.alvoObj:IsValid()) then
        self.alvoObj = Scene.Find(self.alvo)
        return
    end

    -- Girar: mouse com botao direito, ou analogico direito.
    if Input.IsMouseDown(3) then
        local dx, dy = Input.MouseDelta()
        self.giro = self.giro - dx * self.sensibilidade
        self.inclinacao = self.inclinacao + dy * self.sensibilidade
    end

    local sx, sy = Input.RightStick()
    self.giro = self.giro - sx * 140 * dt
    self.inclinacao = self.inclinacao - sy * 90 * dt
    self.inclinacao = math.max(-10, math.min(70, self.inclinacao))

    local centro = self.alvoObj.worldPosition + Vec3(0, self.alturaOlhar, 0)
    local g = math.rad(self.giro)
    local i = math.rad(self.inclinacao)
    local direcao = Vec3(math.sin(g) * math.cos(i), math.sin(i), math.cos(g) * math.cos(i))

    -- Parede no caminho? Fica na frente dela.
    local distancia = self.distancia
    local hit = Scene.Raycast(centro, direcao, distancia, self.alvoObj)

    if hit then
        distancia = math.max(hit.distance - 0.3, 0.5)
    end

    local camera = Scene.camera
    local desejada = centro + direcao * distancia
    camera.position = camera.position:Lerp(desejada, math.min(1, self.suavidade * dt))
    camera:LookAt(centro)
end

return Camera
