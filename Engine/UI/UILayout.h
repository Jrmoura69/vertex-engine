#pragma once

/*
    ================================================================
    Telas de UI (.vui) - menus e HUD feitos no Editor de UI, sem Lua
    ================================================================

    Uma tela e uma lista de elementos (painel, texto, imagem, botao, barra).
    Cada elemento fica preso a um ponto da tela (ancora): canto de cima a
    esquerda, meio, canto de baixo a direita... e x/y dizem quanto ele sai
    desse ponto. Assim o HUD fica no canto certo em qualquer resolucao.

    Medidas em "pixels de referencia" (1280x720 por padrao); a tela inteira
    e escalada pelo menor lado (min(largura/1280, altura/720)).

    Textos podem mostrar valores do jogo entre chaves:
        "Pontos: {pontos}"       -> Game.data.pontos
        "Vida: {Jogador.vida}"   -> vida (componente Vida) do objeto "Jogador"
        "{Jogador.velocidade}"   -> propriedade do objeto (ou variavel do script)
    A barra usa a mesma regra no campo "valor" (ex.: "Jogador.vida").

    Botoes fazem algo sem programar (acao): carregar cena, abrir outra tela,
    fechar esta tela, sair do jogo, ou so avisar o Lua (UI.Clicked("nome")).

    Arquivo:
        {
          "format": "vertex-ui", "version": 1,
          "reference": [1280, 720],
          "elements": [
            { "name": "Pontos", "type": "text", "anchor": "top-left",
              "position": [24, 20], "size": [300, 40], "text": "Pontos: {pontos}",
              "textSize": 32, "color": [1, 1, 1, 1] },
            { "name": "Jogar", "type": "button", "anchor": "center",
              "position": [0, 40], "size": [260, 56], "text": "Jogar",
              "action": "load-scene", "target": "Scenes/fase1.vscene" }
          ]
        }
*/

#include "UI/UIRenderer.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

class Texture;

namespace Vertex
{
    class UIWidgets;
    class Font;

    enum class UIElementType { Panel, Text, Image, Button, Bar };

    // Ordem: linha de cima, do meio, de baixo (esquerda, meio, direita).
    enum class UIAnchor { TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };

    enum class UITextAlign { Left, Center, Right };

    enum class UIAction { None, LoadScene, OpenScreen, CloseScreen, Quit, Event };

    struct UIRect
    {
        float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
        bool Contains(float px, float py) const { return px >= x && py >= y && px <= x + width && py <= y + height; }
    };

    struct UIElement
    {
        std::string name = "Elemento";
        UIElementType type = UIElementType::Text;
        UIAnchor anchor = UIAnchor::TopLeft;
        float x = 0.0f, y = 0.0f;                 // saida da ancora (pixels de referencia)
        float width = 200.0f, height = 48.0f;
        bool visible = true;

        std::string text;                          // texto, botao, (barra: rotulo)
        float textSize = 28.0f;
        UITextAlign align = UITextAlign::Left;
        Color color = Color(1.0f, 1.0f, 1.0f, 1.0f);           // texto / imagem / barra cheia
        Color background = Color(0.08f, 0.09f, 0.13f, 0.85f);  // painel, botao, barra vazia

        std::string image;                         // imagem do projeto (PNG/JPG)

        UIAction action = UIAction::None;          // botao
        std::string target;                        // cena, tela ou nome do evento

        std::string value;                         // barra: "vida", "Jogador.vida"...
        float maxValue = 100.0f;                   // barra: valor cheio (Jogador.vida usa a vida maxima)
    };

    struct UILayout
    {
        float referenceWidth = 1280.0f;
        float referenceHeight = 720.0f;
        std::vector<UIElement> elements;

        // Tamanho real -> fator de escala (menor lado).
        float Scale(float screenWidth, float screenHeight) const;

        // Retangulo do elemento na tela (pixels de verdade).
        UIRect Rect(const UIElement& element, float screenWidth, float screenHeight) const;

        // Elemento mais de cima no ponto (o ultimo da lista ganha). -1 = nenhum.
        int HitTest(float px, float py, float screenWidth, float screenHeight, bool onlyVisible = true) const;

        // Muda x/y para o elemento ficar no retangulo dado (arrastar no editor).
        void PlaceAt(UIElement& element, float rectX, float rectY, float screenWidth, float screenHeight) const;

        int Find(const std::string& name) const;
        std::string UniqueName(const std::string& base) const;

        std::string SaveToString() const;
        bool LoadFromString(const std::string& text, std::string& error);
    };

    // Valores do jogo para os textos com {chave} e para as barras.
    struct UIBindings
    {
        std::function<bool(const std::string& key, std::string& out)> text;
        std::function<bool(const std::string& key, float& value, float& maximum)> number;
    };

    // Troca "{chave}" pelos valores (chave desconhecida fica "?").
    std::string UIFormat(const std::string& text, const UIBindings& bindings);

    // Movimento de um elemento no jogo (Suave.UI): sai do lugar, some e cresce.
    struct UIElementMotion
    {
        float dx = 0.0f, dy = 0.0f;   // pixels de referencia
        float alpha = 1.0f;
        float scale = 1.0f;
    };

    struct UIDrawContext
    {
        UIRenderer* renderer = nullptr;
        UIWidgets* widgets = nullptr;      // botoes (mouse, teclado, controle); nullptr = so desenha
        const Font* font = nullptr;
        std::function<::Texture*(const std::string& path)> loadTexture;
        UIBindings bindings;
        const std::vector<std::pair<std::string, std::string>>* textOverrides = nullptr;   // UI.SetText
        const std::map<std::string, UIElementMotion>* motion = nullptr;                    // Suave.UI
        bool editorPreview = false;        // mostra imagem faltando e elementos escondidos apagados
    };

    // Desenha a tela. Devolve o indice do botao clicado neste frame (-1 = nenhum).
    int DrawUILayout(const UILayout& layout, float screenWidth, float screenHeight, UIDrawContext& context);

    const char* UIElementTypeName(UIElementType type);       // "Texto", "Botão"...
    const char* UIAnchorName(UIAnchor anchor);               // "Canto de cima à esquerda"...
    const char* UIActionName(UIAction action);               // "Carregar cena"...
}
