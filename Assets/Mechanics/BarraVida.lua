-- Mecanica "Barra de vida" (Vertex Gameplay Composer)
--
-- Mostra a Vida do objeto: no canto da tela (o jogador) ou flutuando em
-- cima dele (inimigos). Precisa do componente Vida no objeto.

local BarraVida = {
    mechanic = {
        name = "Barra de vida",
        category = "Combate",
        icon = "heart",
        description = "Mostra a Vida do objeto: no canto da tela (jogador) ou em cima dele (inimigos).",
        events = { "Vida baixa" },
        actions = { "Mostrar", "Esconder" },
        params = {
            { "onde", "em cima do objeto", label = "Onde", opcoes = { "em cima do objeto", "canto da tela" } },
            { "altura", 1.4, label = "Altura acima (metros)", min = -5, max = 20 },
            { "largura", 90, label = "Largura (pixels)", min = 20, max = 800 },
            { "soQuandoFerido", true, label = "Só quando ferido" },
            { "texto", "", label = "Nome na barra" },
            { "baixa", 0.25, label = "Vida baixa abaixo de", min = 0, max = 1, dica = "Fração da vida (0.25 = 25%)" },
        },
    },
}

function BarraVida:Start()
    self.visivel = true
    self.avisou = false
    self.mostrada = 1
end

function BarraVida:Update(dt)
    local o = self.object
    if not self.visivel or not o:HasHealth() then return end

    local fracao = math.max(0, math.min(1, o.health / math.max(o.maxHealth, 0.01)))
    -- A barra "escorrega" até o valor novo.
    self.mostrada = self.mostrada + (fracao - self.mostrada) * math.min(1, dt * 8)

    if fracao <= self.baixa and not self.avisou and not o.isDead then
        self.avisou = true
        self:Emit("Vida baixa")
    elseif fracao > self.baixa then
        self.avisou = false
    end

    if self.soQuandoFerido and fracao >= 0.999 and self.onde ~= "canto da tela" then return end
    if o.isDead and self.onde ~= "canto da tela" then return end

    local largura, alturaBarra = self.largura, 10
    local x, y

    if self.onde == "canto da tela" then
        largura, alturaBarra = math.max(self.largura, 200), 18
        x, y = 24, UI.Height() - 84
    else
        local sx, sy, ok = Scene.camera:WorldToScreen(o.worldPosition + Vec3(0, self.altura, 0))
        if not ok then return end
        x, y = sx - largura / 2, sy
    end

    local cor = fracao > 0.5 and Vec3(0.24, 0.84, 0.55) or (fracao > self.baixa and Vec3(1.0, 0.71, 0.28) or Vec3(1.0, 0.36, 0.42))
    UI.Rect(x - 2, y - 2, largura + 4, alturaBarra + 4, Vec3(0.04, 0.06, 0.08), 0.85)
    UI.Rect(x, y, largura * self.mostrada, alturaBarra, cor, 0.95)

    if self.texto ~= "" or self.onde == "canto da tela" then
        local rotulo = (self.texto ~= "" and (self.texto .. "  ") or "") .. math.ceil(o.health) .. " / " .. math.ceil(o.maxHealth)
        UI.Text(rotulo, x, y - 24, 18)
    end
end

function BarraVida:Mostrar()
    self.visivel = true
end

function BarraVida:Esconder()
    self.visivel = false
end

return BarraVida
