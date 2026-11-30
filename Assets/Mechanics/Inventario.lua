-- Mecanica "Inventário" (Vertex Gameplay Composer)
--
-- Guarda itens com quantidade e categoria, e o item equipado. Coloque no
-- jogador: Coletável e Porta (com chave) usam o Inventário de quem age.
--
-- Pelo script:
--   local inv = jogador:GetMechanic("Inventário")
--   inv:Add("Moeda", 5, "Moeda")      inv:Has("Chave Vermelha")
--   inv:Count("Moeda")                inv:Remove("Poção", 1)
--   inv:Equip("Espada")               inv.equipado
--
-- Com "Guardar entre cenas" ligado, os itens ficam no save atual
-- (Save.Set): trocar de cena (Game.LoadScene) mantém tudo, e
-- Save.Write/Save.Read gravam e trazem de volta junto com o resto.

local Inventario = {
    mechanic = {
        name = "Inventário",
        category = "Itens",
        icon = "bag",
        description = "Itens com quantidade e categoria, e um item equipado. Coloque no jogador.",
        events = { "Item adicionado", "Item removido", "Equipou", "Cheio" },
        actions = { "Adicionar", "Remover", "Equipar", "Limpar", "Carregar" },
        params = {
            { "itensIniciais", "", label = "Itens iniciais", dica = "Ex.: Moeda:10, Chave Azul, Poção:2" },
            { "limite", 0, label = "Limite de itens", min = 0, max = 999, dica = "Tipos diferentes de item; 0 = sem limite" },
            { "mostrarNaTela", true, label = "Mostrar na tela" },
            { "teclaAbrir", "I", label = "Tecla da lista", tipo = "tecla" },
            { "guardar", true, label = "Guardar entre cenas e no save", dica = "Os itens vão junto ao trocar de cena e em Save.Write" },
            { "chaveSave", "inventario", label = "Nome no save", dica = "Dois inventários diferentes precisam de nomes diferentes" },
        },
    },
}

-- "Moeda:3" -> "Moeda", 3
local function LerItem(texto)
    texto = tostring(texto or "")
    local nome, quantidade = texto:match("^%s*(.-)%s*:%s*(%d+)%s*$")
    if nome then return nome, tonumber(quantidade) end
    return texto:match("^%s*(.-)%s*$"), 1
end

function Inventario:Start()
    self.itens = {}       -- nome -> { quantidade, categoria }
    self.ordem = {}       -- nomes na ordem em que chegaram
    self.equipado = nil
    self.aberto = false

    -- Veio de outra cena (ou de um Save.Read): continua com o que tinha.
    if self.guardar and self:Restaurar() then return end

    self.carregando = true
    for parte in tostring(self.itensIniciais):gmatch("[^,]+") do
        local nome, quantidade = LerItem(parte)
        if nome ~= "" then self:Add(nome, quantidade, "Item", true) end
    end
    self.carregando = false
    self:Guardar()
end

-- Copia para o save atual (Save.Set): fica entre cenas e vai no Save.Write.
function Inventario:Guardar()
    if not self.guardar or self.carregando then return end
    local itens = {}
    for _, nome in ipairs(self.ordem) do
        local item = self.itens[nome]
        table.insert(itens, { nome = nome, quantidade = item.quantidade, categoria = item.categoria })
    end
    Save.Set(self.chaveSave, { itens = itens, equipado = self.equipado or "" })
end

function Inventario:Restaurar()
    local dados = Save.Get(self.chaveSave, nil)
    if type(dados) ~= "table" or type(dados.itens) ~= "table" then return false end
    self.itens, self.ordem = {}, {}
    for _, item in ipairs(dados.itens) do
        if type(item) == "table" and item.nome then
            self.itens[item.nome] = { quantidade = math.max(1, math.floor(item.quantidade or 1)), categoria = item.categoria or "Item" }
            table.insert(self.ordem, item.nome)
        end
    end
    self.equipado = (dados.equipado ~= "" and self.itens[dados.equipado]) and dados.equipado or nil
    return true
end

-- Acao: recarrega do save atual (depois de um Save.Read, por exemplo).
function Inventario:Carregar()
    self:Restaurar()
end

function Inventario:Add(nome, quantidade, categoria, silencioso)
    quantidade = math.max(1, math.floor(quantidade or 1))
    local item = self.itens[nome]

    if not item then
        if self.limite > 0 and #self.ordem >= self.limite then
            self:Emit("Cheio", nome)
            return false
        end
        item = { quantidade = 0, categoria = categoria or "Item" }
        self.itens[nome] = item
        table.insert(self.ordem, nome)
    end

    item.quantidade = item.quantidade + quantidade
    self:Guardar()
    if not silencioso then self:Emit("Item adicionado", nome) end
    return true
end

function Inventario:Remove(nome, quantidade)
    quantidade = math.max(1, math.floor(quantidade or 1))
    local item = self.itens[nome]
    if not item or item.quantidade < quantidade then return false end

    item.quantidade = item.quantidade - quantidade
    if item.quantidade <= 0 then
        self.itens[nome] = nil
        for i, n in ipairs(self.ordem) do if n == nome then table.remove(self.ordem, i) break end end
        if self.equipado == nome then self.equipado = nil end
    end

    self:Guardar()
    self:Emit("Item removido", nome)
    return true
end

function Inventario:Has(nome, quantidade)
    local item = self.itens[nome]
    return item ~= nil and item.quantidade >= (quantidade or 1)
end

function Inventario:Count(nome)
    local item = self.itens[nome]
    return item and item.quantidade or 0
end

function Inventario:Equip(nome)
    if not self.itens[nome] then return false end
    self.equipado = nome
    self:Guardar()
    self:Emit("Equipou", nome)
    return true
end

-- Acoes (para as conexoes do inspetor): o texto vem como argumento.
function Inventario:Adicionar(texto)
    local nome, quantidade = LerItem(texto)
    if nome ~= "" then self:Add(nome, quantidade) end
end

function Inventario:Remover(texto)
    local nome, quantidade = LerItem(texto)
    if nome ~= "" then self:Remove(nome, quantidade) end
end

function Inventario:Equipar(texto)
    self:Equip(LerItem(texto))
end

function Inventario:Limpar()
    self.itens, self.ordem, self.equipado = {}, {}, nil
    self:Guardar()
end

function Inventario:Update(dt)
    if Input.WasKeyPressed(self.teclaAbrir) then self.aberto = not self.aberto end
    if not self.mostrarNaTela then return end

    if self.aberto then
        -- Lista completa, agrupada por categoria.
        local largura, altura = 360, 60 + 26 * #self.ordem
        local x, y = UI.Width() - largura - 24, 24
        UI.Rect(x, y, largura, altura, Vec3(0.04, 0.06, 0.08), 0.85)
        UI.Text("Inventário  [" .. self.teclaAbrir .. "]", x + 14, y + 10, 24, Vec3(0, 0.72, 1))
        local linha = y + 46
        for _, nome in ipairs(self.ordem) do
            local item = self.itens[nome]
            local marca = (self.equipado == nome) and "  (equipado)" or ""
            UI.Text(nome .. "  x" .. item.quantidade .. "   · " .. item.categoria .. marca, x + 14, linha, 20)
            linha = linha + 26
        end
    elseif #self.ordem > 0 then
        -- Resumo no canto de cima, à direita (o canto esquerdo costuma ter as instruções do jogo).
        local y = 20
        for _, nome in ipairs(self.ordem) do
            local texto = nome .. "  x" .. self.itens[nome].quantidade
            if self.equipado == nome then texto = texto .. "  (equipado)" end
            UI.Text(texto, UI.Width() - 24 - UI.Measure(texto, 22), y, 22)
            y = y + 26
        end
    end
end

return Inventario
