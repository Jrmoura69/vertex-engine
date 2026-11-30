-- Chegada.lua: fim da fase. Mostra a vitoria e volta para o menu.
--
-- Ligue a um objeto com colisor marcado como "Gatilho".

local Chegada = {
    props = {
        quemChega = "Jogador",
        proximaCena = "Assets/Scenes/menu.vscene",
        espera = 3.0,           -- segundos mostrando a mensagem
    },
}

function Chegada:Start()
    self.tempo = -1
end

function Chegada:Update(dt)
    self.object:Rotate(Vec3(0, 60 * dt, 0))

    if self.tempo < 0 then
        return
    end

    self.tempo = self.tempo + dt
    UI.Rect(0, UI.Height() * 0.35, UI.Width(), 110, Vec3(0, 0, 0), 0.55)
    UI.TextCentered("Voce venceu!", UI.Height() * 0.35 + 16, 48, Vec3(1, 0.9, 0.3))
    UI.TextCentered("Moedas: " .. (Game.data.moedas or 0), UI.Height() * 0.35 + 70, 26)

    if self.tempo > self.espera then
        Game.data.ultimaPontuacao = Game.data.moedas
        Save.Delete("auto")   -- terminou a fase: nada para "continuar"

        local recorde = Save.ReadTable("recorde") or { pontos = 0 }
        if (Game.data.moedas or 0) > (recorde.pontos or 0) then
            Save.WriteTable("recorde", { pontos = Game.data.moedas })
        end

        Scene.Load(self.proximaCena)
    end
end

function Chegada:OnCollisionEnter(outro)
    if outro.name == self.quemChega and self.tempo < 0 then
        self.tempo = 0
        Audio.Play("Assets/Sounds/coin.wav", 1.0, 0.8)
    end
end

return Chegada
