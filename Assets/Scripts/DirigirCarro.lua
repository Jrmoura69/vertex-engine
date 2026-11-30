-- DirigirCarro.lua: dirige um veiculo (secao "Veiculo" do inspetor).
--
-- W/S (ou gatilhos do controle) aceleram e dao re, A/D (ou analogico)
-- viram, Espaco = freio de mao. R desvira o carro.

local Carro = {
    props = {
        mostrarVelocimetro = true,
    },
}

function Carro:Start()
    -- musica em OGG (precisa do stb_vorbis.c; sem ele, segue sem musica)
    if Audio.supportsOgg then Audio.PlayMusic("Assets/Sounds/music.ogg", 0.25) end
    self.inicio = self.object.position
end

function Carro:Update(dt)
    local o = self.object

    local acelerar = Input.GetAxis("Vertical")
    local virar = Input.GetAxis("Horizontal")

    -- Controle: gatilho direito acelera, esquerdo freia/re.
    local re, frente = Input.Triggers()
    if frente > 0.05 or re > 0.05 then
        acelerar = frente - re
    end

    o.vehicleThrottle = acelerar
    o.vehicleSteering = virar
    o.vehicleHandbrake = (Input.IsKeyDown("Space") or Input.IsButtonDown("A")) and 1 or 0

    -- Capotou: R (ou Y) coloca de pe de novo, um pouco acima.
    if Input.WasKeyPressed("R") or Input.WasButtonPressed("Y") then
        local p = o.position
        o.position = Vec3(p.x, p.y + 1.5, p.z)
        o.rotation = Vec3(0, o.rotation.y, 0)
        o.velocity = Vec3.zero
        o.angularVelocity = Vec3.zero
    end

    if o.worldPosition.y < -20 then
        o.position = self.inicio
        o.velocity = Vec3.zero
    end

    if self.mostrarVelocimetro then
        local w, h = UI.Width(), UI.Height()
        UI.Panel(w - 230, h - 110, 210, 90)
        UI.Text(string.format("%3d km/h", math.floor(math.abs(o.vehicleSpeed) + 0.5)), w - 210, h - 96, 34, Vec3(1, 0.85, 0.3))
        UI.Text("marcha " .. o.vehicleGear .. "   " .. math.floor(o.vehicleRpm) .. " rpm", w - 210, h - 52, 18, Vec3(0.8, 0.85, 0.95))
    end
end

return Carro
