-- Opcoes.lua: tela de opcoes (volume da musica, dos efeitos e tela cheia).
--
-- Ligue a um objeto vazio chamado "Opcoes" em cada cena que tem menu ou
-- pausa. Outro script abre com:  Scene.Find("Opcoes").script:Abrir()
-- As escolhas ficam guardadas (Save "opcoes") e valem ao abrir o jogo.

local Opcoes = {
    props = {
        titulo = "Opções",
    },
}

function Opcoes:Start()
    self.aberto = false
    self.fechouNoFrame = -1

    local salvo = Save.ReadTable("opcoes") or {}
    self.musica = salvo.musica or 0.8
    self.efeitos = salvo.efeitos or 1.0
    self.telaCheia = salvo.telaCheia or false
    self:Aplicar()
end

function Opcoes:Aplicar()
    Audio.SetMusicVolume(self.musica)
    Audio.SetEffectsVolume(self.efeitos)
end

-- aoFechar: funcao chamada quando o jogador volta (opcional).
function Opcoes:Abrir(aoFechar)
    self.aberto = true
    self.aoFechar = aoFechar
    self.telaCheia = Game.IsFullscreen()
    UI.FocusFirst()
end

function Opcoes:Fechar()
    self.aberto = false
    self.fechouNoFrame = Time.frame
    Save.WriteTable("opcoes", { musica = self.musica, efeitos = self.efeitos, telaCheia = self.telaCheia })

    if self.aoFechar then
        self.aoFechar()
    end
end

function Opcoes:Update(dt)
    if not self.aberto then
        return
    end

    local w, h = UI.Width(), UI.Height()
    local pw, ph = 560, 360
    local x, y = (w - pw) / 2, (h - ph) / 2
    local item = pw - 48

    UI.Rect(0, 0, w, h, Vec3(0, 0, 0), 0.45)
    UI.Panel(x, y, pw, ph)
    UI.Text(self.titulo, x + 24, y + 18, 34, Vec3(1, 0.85, 0.3))

    local musica = UI.Slider("Música", self.musica, 0, 1, x + 24, y + 80, item, 50)
    local efeitos = UI.Slider("Efeitos", self.efeitos, 0, 1, x + 24, y + 140, item, 50)

    if musica ~= self.musica or efeitos ~= self.efeitos then
        self.musica, self.efeitos = musica, efeitos
        self:Aplicar()
    end

    local telaCheia = UI.Toggle("Tela cheia", self.telaCheia, x + 24, y + 200, item, 50)

    if telaCheia ~= self.telaCheia then
        self.telaCheia = telaCheia
        Game.SetFullscreen(telaCheia)
    end

    if UI.Button("Voltar", x + 24, y + 280, item, 54, 26) or UI.BackPressed() then
        self:Fechar()
    end
end

return Opcoes
