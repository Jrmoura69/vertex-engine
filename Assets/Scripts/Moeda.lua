-- Moeda.lua: gira e some quando o jogador pega.
--
-- Ligue a um objeto com colisor marcado como "Gatilho".

local Moeda = {
    props = {
        giro = 120.0,                         -- graus por segundo
        valor = 1,
        som = "Assets/Sounds/coin.wav",
        quemPega = "Jogador",
    },
}

function Moeda:Update(dt)
    self.object:Rotate(Vec3(0, self.giro * dt, 0))
end

function Moeda:OnCollisionEnter(outro)
    if outro.name ~= self.quemPega then
        return
    end

    Game.data.moedas = (Game.data.moedas or 0) + self.valor
    Audio.Play(self.som, 0.8)
    self.object:Destroy()
end

return Moeda
