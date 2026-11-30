-- Mecanica "Ligar/Desligar" (Vertex Gameplay Composer)
--
-- Liga e desliga um objeto inteiro ou só a luz dele. Normalmente é o
-- alvo de uma conexão: "Porta -> Abriu -> Lâmpada: Ligar".

local LigarDesligar = {
    mechanic = {
        name = "Ligar/Desligar",
        category = "Lógica",
        icon = "power",
        description = "Liga e desliga o objeto (ou só a luz dele). Alvo comum das conexões.",
        events = { "Ligou", "Desligou" },
        actions = { "Ligar", "Desligar", "Alternar" },
        params = {
            { "modo", "luz", label = "O que muda", opcoes = { "luz", "objeto inteiro", "partículas" } },
            { "comecaLigado", true, label = "Começa ligado" },
        },
    },
}

function LigarDesligar:Start()
    self.ligado = nil
    self:Definir(self.comecaLigado, true)
end

function LigarDesligar:Definir(ligado, silencioso)
    if self.ligado == ligado then return end
    self.ligado = ligado

    if self.modo == "luz" and self.object:HasLight() then
        self.object.lightEnabled = ligado
    elseif self.modo == "partículas" and self.object:HasParticles() then
        if ligado then self.object:PlayParticles() else self.object:StopParticles() end
    else
        self.object.active = ligado
    end

    if not silencioso then self:Emit(ligado and "Ligou" or "Desligou") end
end

function LigarDesligar:Ligar()
    self:Definir(true)
end

function LigarDesligar:Desligar()
    self:Definir(false)
end

function LigarDesligar:Alternar()
    self:Definir(not self.ligado)
end

return LigarDesligar
