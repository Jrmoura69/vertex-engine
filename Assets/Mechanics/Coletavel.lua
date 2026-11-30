-- Mecanica "Coletável" (Vertex Gameplay Composer)
--
-- Moedas, chaves, poções: o jogador encosta e o item vai para o
-- Inventário dele. Gira e flutua para chamar atenção.

local Coletavel = {
    mechanic = {
        name = "Coletável",
        category = "Itens",
        icon = "coin",
        description = "O jogador encosta e o item vai para o Inventário dele (moeda, chave, poção...).",
        events = { "Coletado" },
        actions = { "Mostrar", "Esconder" },
        params = {
            { "item", "Moeda", label = "Item", tipo = "item" },
            { "quantidade", 1, label = "Quantidade", min = 1, max = 9999 },
            { "categoria", "Item", label = "Categoria", opcoes = { "Item", "Moeda", "Chave", "Equipamento", "Consumível" } },
            { "raio", 1.2, label = "Raio para pegar", min = 0.1, max = 20 },
            { "girar", 90, label = "Girar (graus/s)", min = -720, max = 720 },
            { "flutuar", 0.15, label = "Flutuar (metros)", min = 0, max = 5 },
            { "quem", "", label = "Quem pega", tipo = "objeto", dica = "Vazio = o jogador (objeto com Inventário ou chamado Jogador)" },
            { "som", "", label = "Som ao pegar", tipo = "som" },
            { "sumir", true, label = "Some ao pegar" },
        },
    },
}

function Coletavel:Start()
    self.base = self.object.position
    self.tempo = math.random() * 6.28
    self.pego = false
end

function Coletavel:Update(dt)
    if self.pego then return end

    self.tempo = self.tempo + dt
    if self.girar ~= 0 then self.object:Rotate(Vec3(0, self.girar * dt, 0)) end
    if self.flutuar > 0 then
        self.object.position = self.base + Vec3(0, math.sin(self.tempo * 2.2) * self.flutuar, 0)
    end

    local ator = self:FindActor(self.quem, self.raio)
    if ator then self:Pegar(ator) end
end

function Coletavel:Pegar(ator)
    if self.pego then return end
    self.pego = true

    local inventario = ator and ator:GetMechanic("Inventário")
    if inventario then
        inventario:Add(self.item, math.floor(self.quantidade), self.categoria)
    end

    if self.som ~= "" then Audio.PlayAt(self.som, self.object.worldPosition) end
    self:Emit("Coletado", ator)

    if self.sumir then
        self.object.position = self.base
        self.object.active = false
    end
end

function Coletavel:Mostrar()
    self.pego = false
    self.object.active = true
end

function Coletavel:Esconder()
    self.object.active = false
end

return Coletavel
