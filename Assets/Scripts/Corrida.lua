-- Corrida.lua: regras da corrida (cena Assets/Scenes/corrida.vscene).
--
-- Contagem 3-2-1, voltas, checkpoints na ordem, posicao contra os rivais,
-- contramao, voltar para a pista (Backspace, caiu na agua ou capotou),
-- minimapa e melhor volta guardada no save. O HUD e a tela
-- Assets/Telas/corrida_hud.vui (textos trocados com UI.SetText).

local Corrida = {
    props = {
        voltas = 3,
        raio = 18,                 -- distancia para contar o checkpoint (m)
        carro = "Carro",
        rivais = "Rival 1,Rival 2",
        agua = 0,                  -- abaixo disto (y) volta para a pista
        mapa = "Assets/Textures/corrida_mapa.png",
        mapaMundo = 640,           -- metros que o minimapa cobre
    },
}

local function tempo(s)
    if not s then return "--:--.--" end
    return string.format("%d:%05.2f", math.floor(s / 60), s % 60)
end

local function plano(v) return Vec3(v.x, 0, v.z) end

function Corrida:Start()
    self.cps = {}
    local i = 1
    while true do
        local cp = Scene.Find("Checkpoint " .. i)
        if not cp then break end
        table.insert(self.cps, cp)
        i = i + 1
    end
    self.pilotos = {}
    local function piloto(nome, jogador)
        local o = Scene.Find(nome)
        if o then table.insert(self.pilotos, { obj = o, nome = nome, jogador = jogador, cp = 2, volta = 1, ultimoCp = 1, terminou = false }) end
    end
    piloto(self.carro, true)
    for nome in string.gmatch(self.rivais, "[^,]+") do piloto(nome, false) end
    self.jogador = self.pilotos[1]
    self.estado = "contagem"
    self.t = 0
    self.tempoVolta = 0
    self.total = 0
    self.contramao = 0
    self.capotado = 0
    if Save.Exists("corrida") then Save.Read("corrida") end
    self.melhor = Save.Get("melhor_volta")
    Game.data.largada = false
    for _, p in ipairs(self.pilotos) do if p.jogador then p.obj:Send("Desligar") end end
    UI.SetText("Volta", "VOLTA 1/" .. self.voltas)
    UI.SetText("Melhor", "MELHOR  " .. tempo(self.melhor))
    UI.SetText("Ultima", "ÚLTIMA  --:--.--")
    UI.SetText("Aviso", "")
end

-- Volta o carro para o ultimo checkpoint, virado para o proximo.
function Corrida:Reposicionar(p)
    local cp = self.cps[p.ultimoCp]
    local o = p.obj
    o.position = cp.position + Vec3(0, 1.2, 0)
    o.rotation = Vec3(0, cp.rotation.y, 0)
    o.velocity = Vec3.zero
    o.angularVelocity = Vec3.zero
end

-- Quanto o piloto ja andou (para a posicao): voltas, checkpoints e distancia ao proximo.
function Corrida:Progresso(p)
    local alvo = self.cps[p.cp]
    local d = (plano(p.obj.position) - plano(alvo.position)):Length()
    return p.volta * 1000 + p.cp * 10 - math.min(d, 300) / 30
end

function Corrida:Avancar(p)
    local alvo = self.cps[p.cp]
    if (plano(p.obj.position) - plano(alvo.position)):Length() > self.raio then return end
    p.ultimoCp = p.cp
    if p.cp == 1 then
        -- cruzou a linha de chegada
        if p.jogador then
            local volta = self.tempoVolta
            UI.SetText("Ultima", "ÚLTIMA  " .. tempo(volta))
            if not self.melhor or volta < self.melhor then
                self.melhor = volta
                Save.Set("melhor_volta", volta)
                Save.Write("corrida")
                UI.SetText("Melhor", "MELHOR  " .. tempo(volta) .. "  (recorde!)")
            end
            self.tempoVolta = 0
        end
        p.volta = p.volta + 1
        if p.volta > self.voltas then p.terminou = true end
    end
    p.cp = p.cp % #self.cps + 1
end

function Corrida:Update(dt)
    local j = self.jogador
    if not j or #self.cps == 0 then return end
    self.t = self.t + dt

    if self.estado == "contagem" then
        local falta = 3.5 - self.t
        if falta > 0.5 then
            UI.SetText("Contagem", tostring(math.ceil(falta - 0.5)))
        else
            UI.SetText("Contagem", "VAI!")
            self.estado = "corrida"
            Game.data.largada = true
            j.obj:Send("Ligar")
        end
    elseif self.estado == "corrida" then
        if self.t > 4.5 then UI.SetText("Contagem", "") end
        self.tempoVolta = self.tempoVolta + dt
        self.total = self.total + dt
        for _, p in ipairs(self.pilotos) do
            if not p.terminou then self:Avancar(p) end
        end
        if j.terminou then
            self.estado = "fim"
            j.obj:Send("Desligar")
            local pos = self:Posicao()
            UI.SetText("Contagem", (pos == 1 and "VITÓRIA!" or (pos .. "º LUGAR")))
            UI.SetText("Aviso", "TEMPO TOTAL " .. tempo(self.total) .. "   ·   ENTER: CORRER DE NOVO")
        end
    elseif self.estado == "fim" then
        if Input.WasKeyPressed("Return") or Input.WasButtonPressed("start") then
            Game.LoadScene("Assets/Scenes/corrida.vscene")
        end
    end

    -- HUD
    local volta = math.min(j.volta, self.voltas)
    UI.SetText("Volta", "VOLTA " .. volta .. "/" .. self.voltas)
    UI.SetText("Tempo", tempo(self.tempoVolta))
    UI.SetText("Posicao", self:Posicao() .. "º / " .. #self.pilotos)

    if self.estado == "corrida" then
        -- contramao: andando para longe do proximo checkpoint
        local alvo = plano(self.cps[j.cp].position) - plano(j.obj.position)
        local v = plano(j.obj.velocity)
        if alvo:Length() > 1 and v:Length() > 4 and v:Dot(alvo:Normalized()) < -3 then
            self.contramao = self.contramao + dt
        else
            self.contramao = 0
        end
        -- capotado ha mais de 2 s
        if j.obj.up.y < 0.3 then self.capotado = self.capotado + dt else self.capotado = 0 end
        if self.contramao > 1.2 then UI.SetText("Aviso", "CONTRAMÃO!") else UI.SetText("Aviso", "") end
        if Input.WasKeyPressed("Backspace") or Input.WasButtonPressed("back") or j.obj.position.y < self.agua - 0.8 or self.capotado > 2.0 then
            self:Reposicionar(j)
            self.capotado = 0
        end
    end

    self:Minimapa()
end

function Corrida:Posicao()
    local meu = self:Progresso(self.jogador)
    local pos = 1
    for _, p in ipairs(self.pilotos) do
        if p ~= self.jogador and self:Progresso(p) > meu then pos = pos + 1 end
    end
    return pos
end

-- Minimapa no canto de cima a direita (o mesmo lugar do elemento "Mapa" da tela).
function Corrida:Minimapa()
    local w, h = UI.Width(), UI.Height()
    local s = math.min(w / 1280, h / 720)
    local tam = 200 * s
    local x0, y0 = w - 20 * s - tam, 74 * s
    local meio = self.mapaMundo / 2
    for _, p in ipairs(self.pilotos) do
        local pos = p.obj.position
        local px = x0 + (meio - pos.x) / self.mapaMundo * tam
        local py = y0 + (meio - pos.z) / self.mapaMundo * tam
        local r = (p.jogador and 5 or 4) * s
        local cor = p.jogador and Vec3(1, 0.85, 0.2) or Vec3(0.3, 0.7, 1)
        UI.Rect(px - r - 1, py - r - 1, r * 2 + 2, r * 2 + 2, Vec3(0, 0, 0), 0.8)
        UI.Rect(px - r, py - r, r * 2, r * 2, cor)
    end
end

return Corrida
