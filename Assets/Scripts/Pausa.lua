-- Pausa.lua: Esc, P ou Start pausa o jogo e mostra o menu de pausa.
--
-- Ligue a um objeto vazio na cena do jogo. Pausado, a fisica, as
-- animacoes e o dt dos scripts param (Game.SetPaused); a interface segue.
-- (No editor o Esc solta o teclado: use P para testar.)

local Pausa = {
    props = {
        menu = "Assets/Scenes/menu.vscene",
        opcoes = "Opcoes",       -- objeto com o Opcoes.lua (opcional)
    },
}

function Pausa:Start()
    self.pausado = false
end

function Pausa:Opcoes()
    local objeto = Scene.Find(self.opcoes)
    return objeto and objeto.script
end

function Pausa:Alternar()
    self.pausado = not self.pausado
    Game.SetPaused(self.pausado)
    Audio.SetMusicPaused(self.pausado)
    UI.FocusFirst()
end

function Pausa:Update(dt)
    local opcoes = self:Opcoes()
    local opcoesAbertas = opcoes and opcoes.aberto
    local acabouDeFechar = opcoes and opcoes.fechouNoFrame == Time.frame

    local apertou = Input.WasKeyPressed("Escape") or Input.WasKeyPressed("P") or Input.WasButtonPressed("Start")

    if apertou and not opcoesAbertas and not acabouDeFechar then
        self:Alternar()
    elseif self.pausado and Input.WasButtonPressed("B") and not opcoesAbertas and not acabouDeFechar then
        self:Alternar()
    end

    if not self.pausado then
        return
    end

    local w, h = UI.Width(), UI.Height()
    UI.Rect(0, 0, w, h, Vec3(0, 0, 0), 0.5)

    if opcoesAbertas then
        return
    end

    local pw, ph = 380, 360
    local x, y = (w - pw) / 2, (h - ph) / 2
    UI.Panel(x, y, pw, ph)
    UI.TextCentered("Pausado", y + 22, 40, Vec3(1, 0.85, 0.3))

    local bx, bw, bh = x + 30, pw - 60, 52

    if UI.Button("Continuar", bx, y + 90, bw, bh, 26) then
        self:Alternar()
    end

    if opcoes and UI.Button("Opções", bx, y + 152, bw, bh, 26) then
        opcoes:Abrir()
    end

    if UI.Button("Menu principal", bx, y + 214, bw, bh, 26) then
        Game.SetPaused(false)
        Audio.SetMusicPaused(false)
        Scene.Load(self.menu)
    end

    if UI.Button("Sair do jogo", bx, y + 276, bw, bh, 26) then
        Game.Quit()
    end
end

return Pausa
