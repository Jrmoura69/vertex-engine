-- GameOver.lua: tela de fim de jogo, com recorde guardado.
--
-- Ligue a um objeto vazio chamado "GameOver" na cena do jogo. Quem perde
-- chama:  Scene.Find("GameOver").script:Mostrar(pontos)

local GameOver = {
    props = {
        cenaDoJogo = "Assets/Scenes/plataforma.vscene",
        menu = "Assets/Scenes/menu.vscene",
        titulo = "Fim de jogo",
    },
}

function GameOver:Start()
    self.visivel = false
end

function GameOver:Mostrar(pontos)
    self.visivel = true
    self.pontos = pontos or 0

    local recorde = Save.ReadTable("recorde") or { pontos = 0 }
    self.recorde = recorde.pontos or 0
    self.novoRecorde = self.pontos > self.recorde

    if self.novoRecorde then
        self.recorde = self.pontos
        Save.WriteTable("recorde", { pontos = self.pontos })
    end

    -- O save de "continuar" nao vale mais.
    Save.Delete("auto")

    Game.SetPaused(true)
    UI.FocusFirst()
end

function GameOver:Ir(cena)
    Game.SetPaused(false)
    Scene.Load(cena)
end

function GameOver:Update(dt)
    if not self.visivel then
        return
    end

    local w, h = UI.Width(), UI.Height()
    UI.Rect(0, 0, w, h, Vec3(0.15, 0, 0), 0.6)

    local pw, ph = 460, 340
    local x, y = (w - pw) / 2, (h - ph) / 2
    UI.Panel(x, y, pw, ph)
    UI.TextCentered(self.titulo, y + 22, 44, Vec3(1, 0.4, 0.3))
    UI.TextCentered("Moedas: " .. self.pontos, y + 88, 28)
    UI.TextCentered((self.novoRecorde and "Novo recorde: " or "Recorde: ") .. self.recorde, y + 126, 24,
                    self.novoRecorde and Vec3(1, 0.85, 0.3) or Vec3(0.8, 0.85, 0.95))

    local bx, bw, bh = x + 40, pw - 80, 54

    if UI.Button("Tentar de novo", bx, y + 184, bw, bh, 26) then
        self:Ir(self.cenaDoJogo)
    end

    if UI.Button("Menu principal", bx, y + 250, bw, bh, 26) or UI.BackPressed() then
        self:Ir(self.menu)
    end
end

return GameOver
