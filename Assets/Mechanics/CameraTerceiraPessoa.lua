-- Mecanica "Câmera em terceira pessoa" (Vertex Gameplay Composer)
--
-- A câmera do jogo segue o alvo por trás. Botão direito + mouse (ou
-- analógico direito) gira em volta; a roda do mouse aproxima. Se uma
-- parede ficar no meio, a câmera chega mais perto.
-- Coloque num objeto vazio (o Smart Setup cria "Câmera do jogador").

local Camera3P = {
    mechanic = {
        name = "Câmera em terceira pessoa",
        category = "Personagem",
        icon = "camera",
        description = "A câmera do jogo segue o alvo por trás; mouse/analógico gira, roda aproxima, desvia de paredes.",
        events = {},
        actions = { "Ligar", "Desligar", "Trocar alvo" },
        params = {
            { "alvo", "Jogador", label = "Alvo", tipo = "objeto" },
            { "distancia", 6.0, label = "Distância", min = 0.5, max = 100 },
            { "alturaOlhar", 0.6, label = "Olha acima do alvo (m)", min = -5, max = 20 },
            { "inclinacao", 20, label = "Inclinação inicial (graus)", min = -30, max = 85 },
            { "sensibilidade", 0.2, label = "Sensibilidade do mouse", min = 0.01, max = 2 },
            { "girarSemBotao", false, label = "Girar sem segurar o botão" },
            { "suavidade", 10, label = "Suavidade", min = 1, max = 60, dica = "Maior = segue mais rápido" },
            { "zoom", true, label = "Roda do mouse aproxima" },
            { "minDistancia", 2, label = "Distância mínima", min = 0.3, max = 50 },
            { "maxDistancia", 14, label = "Distância máxima", min = 1, max = 200 },
            { "desviarParedes", true, label = "Desviar de paredes" },
            { "seguirAtras", false, label = "Ficar atrás do alvo (carros)", dica = "Volta sozinha para trás do alvo quando ele vira" },
            { "giroAtras", 3, label = "Rapidez de voltar para trás", min = 0.1, max = 20 },
        },
    },
}

function Camera3P:Start()
    self.ligado = true
    self.giro = 0
    self.atual = self.distancia
    self.alvoObj = Scene.Find(self.alvo)
    if self.alvoObj then
        -- Comeca atras do alvo (frente = +Z: a camera fica do lado -Z).
        self.giro = self.alvoObj.rotation.y + 180
    end
end

function Camera3P:Update(dt)
    if not self.ligado then return end

    if not (self.alvoObj and self.alvoObj:IsValid()) then
        self.alvoObj = Scene.Find(self.alvo)
        if not self.alvoObj then return end
    end

    local mexeu = false
    if self.girarSemBotao or Input.IsMouseDown(3) then
        local dx, dy = Input.MouseDelta()
        self.giro = self.giro - dx * self.sensibilidade
        self.inclinacao = self.inclinacao + dy * self.sensibilidade
        mexeu = dx ~= 0 or dy ~= 0
    end

    -- Carros: a camera volta sozinha para tras do alvo (pelo menor caminho).
    if self.seguirAtras and not mexeu then
        local atras = self.alvoObj.rotation.y + 180
        local diff = ((atras - self.giro + 540) % 360) - 180
        self.giro = self.giro + diff * math.min(1, self.giroAtras * dt)
    end

    local sx, sy = Input.RightStick()
    self.giro = self.giro - sx * 140 * dt
    self.inclinacao = math.max(-10, math.min(80, self.inclinacao - sy * 90 * dt))

    if self.zoom then
        local roda = Input.MouseWheel()
        if roda ~= 0 then
            self.distancia = math.max(self.minDistancia, math.min(self.maxDistancia, self.distancia * (roda > 0 and 0.9 or 1.1)))
        end
    end

    local centro = self.alvoObj.worldPosition + Vec3(0, self.alturaOlhar, 0)
    local g = math.rad(self.giro)
    local i = math.rad(self.inclinacao)
    local direcao = Vec3(math.sin(g) * math.cos(i), math.sin(i), math.cos(g) * math.cos(i))

    local distancia = self.distancia
    if self.desviarParedes then
        local hit = Scene.Raycast(centro, direcao, distancia, self.alvoObj)
        if hit then distancia = math.max(hit.distance - 0.3, 0.4) end
    end

    -- Aproxima rapido (parede) e se afasta suave.
    local k = math.min(1, (distancia < self.atual and 30 or self.suavidade * 0.5) * dt)
    self.atual = self.atual + (distancia - self.atual) * k

    local camera = Scene.camera
    local desejada = centro + direcao * self.atual
    camera.position = camera.position:Lerp(desejada, math.min(1, self.suavidade * dt))
    camera:LookAt(centro)
end

function Camera3P:Ligar()
    self.ligado = true
end

function Camera3P:Desligar()
    self.ligado = false
end

Camera3P["Trocar alvo"] = function(self, nome)
    if type(nome) == "string" and nome ~= "" then
        self.alvo = nome
        self.alvoObj = Scene.Find(nome)
    elseif type(nome) == "userdata" then
        self.alvoObj = nome
    end
end

return Camera3P
