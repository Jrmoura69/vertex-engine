-- Menu.lua: tela de titulo. Mouse, teclado (setas + Enter) ou controle
-- (direcional + A). "Continuar" aparece quando ha um save; "Opcoes" usa
-- o objeto "Opcoes" (Opcoes.lua) da mesma cena.
--
-- Ligue a um objeto vazio numa cena so para o menu.

local Menu = {
    props = {
        titulo = "Vertex: Plataforma",
        cenaDoJogo = "Assets/Scenes/plataforma.vscene",
    },
}

function Menu:Start()
    self.tempo = 0
    UI.FocusFirst()
end

function Menu:Update(dt)
    self.tempo = self.tempo + dt

    -- A camera da uma volta lenta pela cena de fundo.
    local camera = Scene.camera
    local a = self.tempo * 0.15
    camera.position = Vec3(math.sin(a) * 9, 4, math.cos(a) * 9)
    camera:LookAt(Vec3(0, 1, 0))

    local w, h = UI.Width(), UI.Height()

    UI.Rect(0, 0, w, h, Vec3(0.02, 0.03, 0.06), 0.35)
    UI.TextCentered(self.titulo, h * 0.2, 56, Vec3(1, 0.88, 0.3))

    if Game.data.ultimaPontuacao then
        UI.TextCentered("Ultima partida: " .. Game.data.ultimaPontuacao .. " moedas", h * 0.2 + 74, 24, Vec3(0.85, 0.9, 1))
    end

    local opcoesObjeto = Scene.Find("Opcoes")
    local opcoes = opcoesObjeto and opcoesObjeto.script

    -- Com as opcoes abertas, so elas recebem o teclado/controle.
    if opcoes and opcoes.aberto then
        return
    end

    -- Botoes menores em janelas baixas (cabem todos acima da dica).
    local largura, altura, espaco = 260, math.min(56, h * 0.075), math.min(14, h * 0.018)
    local x = (w - largura) / 2
    local y = h * 0.45

    if UI.Button("Jogar", x, y, largura, altura, 28) then
        Save.Delete("auto")
        Scene.Load(self.cenaDoJogo)
    end

    if Save.Exists("auto") then
        y = y + altura + espaco

        if UI.Button("Continuar", x, y, largura, altura, 28) and Save.Read("auto") then
            Game.data.continuar = true
            Scene.Load(Save.Get("cena", self.cenaDoJogo))
        end
    end

    if opcoes then
        y = y + altura + espaco

        if UI.Button("Opções", x, y, largura, altura, 28) then
            opcoes:Abrir()
        end
    end

    y = y + altura + espaco

    if UI.Button("Sair", x, y, largura, altura, 28) then
        Game.Quit()
    end

    UI.TextCentered("WASD anda, Espaco pula, botao direito gira a camera", h - 34, 18, Vec3(0.8, 0.8, 0.8))
end

return Menu
