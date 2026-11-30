-- Mecanica "Movimento contínuo" (Vertex Gameplay Composer)
--
-- Deixa o objeto se mexendo sozinho, com curvas suaves: plataforma que vai e
-- volta, moeda girando, item flutuando, botão pulsando, placa balançando.
-- Usa o Movimento suave (Suave) por baixo.
--
-- Pelo script: obj:Send("Desligar")   ou   obj:GetMechanic("Movimento contínuo"):Ligar()

local MovimentoContinuo = {
    mechanic = {
        name = "Movimento contínuo",
        category = "Movimento",
        icon = "move",
        description = "Mexe o objeto sozinho e sem parar: ir e voltar, girar, flutuar, pulsar ou balançar.",
        events = { "Chegou ao fim", "Voltou ao começo" },
        actions = { "Ligar", "Desligar", "Alternar" },
        params = {
            { "tipo", "ir e voltar", label = "Movimento", opcoes = { "ir e voltar", "girar sempre", "flutuar", "pulsar", "balançar" } },
            { "deslocamento", Vec3(0, 3, 0), label = "Ir até (metros)", dica = "Ir e voltar: quanto anda a partir de onde está" },
            { "giro", Vec3(0, 360, 0), label = "Giro (graus)", dica = "Girar sempre: quanto gira a cada volta. Balançar: abertura" },
            { "altura", 0.25, label = "Altura (flutuar)", min = 0, max = 10 },
            { "tamanho", 1.15, label = "Tamanho (pulsar)", min = 0.1, max = 5 },
            { "tempo", 2, label = "Tempo de uma ida (s)", min = 0.05, max = 120 },
            { "pausa", 0.5, label = "Pausa nas pontas (s)", min = 0, max = 60 },
            { "curva", "suave", label = "Curva", opcoes = { "suave", "linear", "entrada", "saida", "voltar", "mola", "quicar" } },
            { "comecaLigado", true, label = "Começa ligado" },
        },
    },
}

function MovimentoContinuo:Start()
    self.base = self.object.scale
    self.rodando = false
    if self.comecaLigado then self:Ligar() end
end

function MovimentoContinuo:Ligar()
    if self.rodando then return end
    self.rodando = true
    local o = self.object
    local t = math.max(self.tempo, 0.05)
    local tipo = self.tipo
    local m

    if tipo == "girar sempre" then
        m = Suave(o):GirarPor(self.giro, t):Curva("linear"):Repetir()
    elseif tipo == "flutuar" then
        local h = Vec3(0, self.altura, 0)
        m = Suave(o):MoverPor(h, t * 0.5):Curva("suave"):MoverPor(h * -1, t * 0.5):Curva("suave"):Repetir()
    elseif tipo == "pulsar" then
        local b = self.base
        m = Suave(o):Escalar(b * self.tamanho, t * 0.5):Curva(self.curva):Escalar(b, t * 0.5):Curva("suave"):Repetir()
    elseif tipo == "balançar" then
        local g = self.giro * 0.5
        m = Suave(o):GirarPor(g, t * 0.25):Curva("saida"):GirarPor(g * -2, t * 0.5):Curva("suave"):GirarPor(g, t * 0.25):Curva("entrada"):Repetir()
    else
        local d = self.deslocamento
        m = Suave(o)
            :MoverPor(d, t):Curva(self.curva)
            :Depois(function() self:Emit("Chegou ao fim") end)
            :Esperar(self.pausa)
            :MoverPor(d * -1, t):Curva(self.curva)
            :Depois(function() self:Emit("Voltou ao começo") end)
            :Esperar(self.pausa)
            :Repetir()
    end

    self.movimento = m
end

function MovimentoContinuo:Desligar()
    if not self.rodando then return end
    self.rodando = false
    if self.movimento then self.movimento:Parar() end
    self.movimento = nil
end

function MovimentoContinuo:Alternar()
    if self.rodando then self:Desligar() else self:Ligar() end
end

return MovimentoContinuo
