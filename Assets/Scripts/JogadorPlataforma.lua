-- JogadorPlataforma.lua: personagem de jogo de plataforma.
--
-- Ligue a um objeto com colisor e corpo Dynamic ("Travar rotacao" marcado).
-- Anda com WASD / setas / analogico esquerdo, sempre em relacao a camera,
-- e pula com Espaco / botao A. Caiu no vazio: volta ao inicio e perde uma vida.

local Jogador = {
    props = {
        velocidade = 6.0,        -- metros por segundo
        forcaPulo = 7.0,         -- velocidade para cima ao pular
        alturaQueda = -12.0,     -- abaixo disto conta como queda
        vidas = 3,
        pivo = "JogadorPivo",    -- objeto filho que vira para onde o jogador anda
    },
}

function Jogador:Start()
    self.inicio = self.object.position
    self.vidasRestantes = self.vidas
    self.pivoObj = Scene.Find(self.pivo)
    Game.data.moedas = 0

    -- "Continuar" no menu: volta de onde o save parou.
    if Game.data.continuar then
        Game.data.continuar = nil
        Game.data.moedas = Save.Get("moedas", 0)
        self.vidasRestantes = Save.Get("vidas", self.vidas)
        self.object.position = Save.Get("posicao", self.inicio)
    end

    self.moedasSalvas = Game.data.moedas
end

-- Guarda o progresso (o menu mostra "Continuar").
function Jogador:Salvar()
    Save.Set("cena", "Assets/Scenes/plataforma.vscene")
    Save.Set("moedas", Game.data.moedas)
    Save.Set("vidas", self.vidasRestantes)
    Save.Set("posicao", self.object.position)
    Save.Write("auto")
    self.moedasSalvas = Game.data.moedas
end

function Jogador:Update(dt)
    local o = self.object

    -- Direcao relativa a camera (so no plano do chao).
    local camera = Scene.camera
    local frente = camera.forward:Flat():Normalized()
    local direita = camera.right:Flat():Normalized()

    local mover = direita * Input.GetAxis("Horizontal") + frente * Input.GetAxis("Vertical")

    if mover:Length() > 1 then
        mover = mover:Normalized()
    end

    -- Mexe so na velocidade horizontal; a vertical e da gravidade.
    local v = o.velocity
    o.velocity = Vec3(mover.x * self.velocidade, v.y, mover.z * self.velocidade)

    -- O "rosto" vira para onde anda (o corpo fisico nao gira).
    if mover:Length() > 0.1 and self.pivoObj and self.pivoObj:IsValid() then
        self.pivoObj.rotation = Vec3(0, math.deg(math.atan(mover.x, mover.z)), 0)
    end

    -- Pulo: so encostado no chao.
    if o.grounded and (Input.WasKeyPressed("Space") or Input.WasButtonPressed("A")) then
        o.velocity = Vec3(o.velocity.x, self.forcaPulo, o.velocity.z)
        Audio.Play("Assets/Sounds/throw.wav", 0.35, 1.7)
    end

    if o.worldPosition.y < self.alturaQueda then
        self:Renascer()
    end

    -- Pegou moeda: salva (com o jogador apoiado no chao).
    if Game.data.moedas ~= self.moedasSalvas and o.grounded then
        self:Salvar()
    end

    -- Placar (pixels, a partir do canto de cima).
    UI.Rect(16, 14, 330, 44, Vec3(0, 0, 0), 0.45)
    UI.Text("Moedas: " .. Game.data.moedas .. "     Vidas: " .. self.vidasRestantes, 28, 22, 26, Vec3(1, 0.88, 0.3))
end

-- Chamado ao cair e pelo inimigo (outro.script:Renascer()).
function Jogador:Renascer()
    self.vidasRestantes = self.vidasRestantes - 1
    Audio.Play("Assets/Sounds/bounce.wav", 0.8, 0.6)

    if self.vidasRestantes <= 0 then
        Game.data.ultimaPontuacao = Game.data.moedas

        -- Tela de fim de jogo, se a cena tiver uma; senao volta ao menu.
        local fim = Scene.Find("GameOver")

        if fim and fim.script then
            fim.script:Mostrar(Game.data.moedas)
        else
            Scene.Load("Assets/Scenes/menu.vscene")
        end

        return
    end

    self.object.position = self.inicio
    self.object.velocity = Vec3.zero
end

return Jogador
