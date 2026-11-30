-- Mecanica "Controle de Veículo" (Vertex Gameplay Composer)
--
-- Dirige o veiculo do objeto (secao "Veiculo"): W/S (ou gatilhos)
-- aceleram e dao re, A/D (ou analogico) viram, Espaco = freio de mao,
-- R desvira. Mostra o velocimetro. O Smart Setup monta tudo sozinho.

local ControleVeiculo = {
    mechanic = {
        name = "Controle de Veículo",
        category = "Veículos",
        icon = "car",
        description = "W/S acelera e dá ré, A/D vira, Espaço freio de mão, R desvira. Mostra o velocímetro.",
        events = { "Desvirou", "Caiu do mapa" },
        actions = { "Ligar", "Desligar", "Voltar ao início" },
        params = {
            { "velocimetro", true, label = "Mostrar velocímetro" },
            { "teclaFreio", "Space", label = "Tecla freio de mão", tipo = "tecla" },
            { "teclaDesvirar", "R", label = "Tecla desvirar", tipo = "tecla" },
            { "alturaQueda", -20, label = "Volta ao início abaixo de (y)", min = -1000, max = 1000 },
            { "somMotor", "", label = "Som do motor (loop)", tipo = "som" },
            { "somPneu", "", label = "Som do pneu cantando (loop)", tipo = "som" },
        },
    },
}

function ControleVeiculo:Start()
    self.ligado = true
    self.inicio = self.object.position
    self.rotacaoInicio = self.object.rotation
    -- Motor e pneu: sons em loop com rotacao (pitch) e volume ajustados todo frame.
    if self.somMotor ~= "" then self.motor = Audio.Loop(self.somMotor, 0.0, 0.6) end
    if self.somPneu ~= "" then self.pneu = Audio.Loop(self.somPneu, 0.0, 1.0) end
end

function ControleVeiculo:Sons(acelerar)
    local o = self.object
    if self.motor and self.motor ~= 0 then
        local giro = math.min(1.0, o.vehicleRpm / 6000)
        Audio.SetPitch(self.motor, 0.55 + giro * 1.45)
        Audio.SetVolume(self.motor, 0.18 + 0.32 * math.abs(acelerar) + 0.15 * giro)
    end
    if self.pneu and self.pneu ~= 0 then
        -- derrapagem: o quanto o carro anda de lado (m/s)
        local v = o.velocity
        local lado = math.abs(v:Dot(o.right))
        local freio = (o.vehicleHandbrake > 0 and math.abs(o.vehicleSpeed) > 15) and 0.5 or 0
        Audio.SetVolume(self.pneu, math.min(0.6, math.max(0, (lado - 2.5) / 6) + freio))
        Audio.SetPitch(self.pneu, 0.85 + math.min(0.4, lado / 30))
    end
end

function ControleVeiculo:Update(dt)
    local o = self.object
    if not o:HasVehicle() then return end

    if not self.ligado then
        o.vehicleThrottle = 0
        o.vehicleSteering = 0
        o.vehicleHandbrake = 1
        self:Sons(0)
        return
    end

    local acelerar = Input.GetAxis("Vertical")
    local virar = Input.GetAxis("Horizontal")

    -- Controle: gatilho direito acelera, esquerdo freia/da re.
    local re, frente = Input.Triggers()
    if frente > 0.05 or re > 0.05 then acelerar = frente - re end

    o.vehicleThrottle = acelerar
    o.vehicleSteering = virar
    o.vehicleHandbrake = (Input.IsKeyDown(self.teclaFreio) or Input.IsButtonDown("a")) and 1 or 0
    self:Sons(acelerar)

    if Input.WasKeyPressed(self.teclaDesvirar) or Input.WasButtonPressed("y") then
        local p = o.position
        o.position = Vec3(p.x, p.y + 1.5, p.z)
        o.rotation = Vec3(0, o.rotation.y, 0)
        o.velocity = Vec3.zero
        o.angularVelocity = Vec3.zero
        self:Emit("Desvirou")
    end

    if o.worldPosition.y < self.alturaQueda then
        self:Emit("Caiu do mapa")
        self["Voltar ao início"](self)
    end

    if self.velocimetro then
        local w, h = UI.Width(), UI.Height()
        UI.Panel(w - 230, h - 110, 210, 90)
        UI.Text(string.format("%3d km/h", math.floor(math.abs(o.vehicleSpeed) + 0.5)), w - 210, h - 96, 34, Vec3(1, 0.85, 0.3))
        UI.Text("marcha " .. o.vehicleGear .. "   " .. math.floor(o.vehicleRpm) .. " rpm", w - 210, h - 52, 18, Vec3(0.8, 0.85, 0.95))
    end
end

function ControleVeiculo:Ligar()
    self.ligado = true
end

function ControleVeiculo:Desligar()
    self.ligado = false
end

ControleVeiculo["Voltar ao início"] = function(self)
    self.object.position = self.inicio
    self.object.rotation = self.rotacaoInicio
    self.object.velocity = Vec3.zero
    self.object.angularVelocity = Vec3.zero
end

return ControleVeiculo
