#include "Scripting/VisualScript.h"
#include <json.hpp>

#include <iostream>

#include "../Core/FileVersion.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <set>
#include <sstream>

namespace Vertex
{
    namespace
    {
        using Json = nlohmann::json;

        PinDef Flow(const char* id = "in", const char* label = "") { return { id, label, PinKind::Flow, "", "" }; }
        PinDef Num(const char* id, const char* label, const char* def = "0") { return { id, label, PinKind::Number, def, "" }; }
        PinDef Bool(const char* id, const char* label, const char* def = "true") { return { id, label, PinKind::Bool, def, "" }; }
        PinDef Text(const char* id, const char* label, const char* def = "", const char* editor = "") { return { id, label, PinKind::Text, def, editor }; }
        PinDef Vec(const char* id, const char* label, const char* def = "0,0,0") { return { id, label, PinKind::Vector, def, "" }; }
        PinDef Obj(const char* id, const char* label) { return { id, label, PinKind::Object, "", "" }; }
        PinDef AnyPin(const char* id, const char* label, const char* def = "") { return { id, label, PinKind::Any, def, "" }; }

        NodeDef Make(const char* type, const char* title, const char* category, const char* help, std::vector<PinDef> inputs,
                     std::vector<PinDef> outputs, bool event = false)
        {
            NodeDef def;
            def.type = type;
            def.title = title;
            def.category = category;
            def.help = help;
            def.inputs = std::move(inputs);
            def.outputs = std::move(outputs);
            def.event = event;
            return def;
        }

        std::vector<NodeDef> BuildCatalog()
        {
            std::vector<NodeDef> c;
            const PinDef then = Flow("then", "");

            // ---- Eventos ----
            c.push_back(Make("event.start", "Ao começar", "Eventos", "Uma vez, quando o jogo começa (ou o objeto aparece).", {}, { then }, true));
            c.push_back(Make("event.update", "A cada frame", "Eventos", "Todo frame. dt = segundos desde o frame anterior.", {},
                             { then, Num("dt", "dt") }, true));
            c.push_back(Make("event.key", "Ao apertar tecla", "Eventos", "Quando a tecla é apertada (uma vez por toque).",
                             { Text("tecla", "tecla", "E", "key") }, { then }, true));
            c.push_back(Make("event.collision", "Ao tocar", "Eventos", "Quando outro objeto encosta (ou entra, se este for um gatilho).", {},
                             { then, Obj("outro", "outro") }, true));
            c.push_back(Make("event.collisionExit", "Ao deixar de tocar", "Eventos", "Quando o contato termina.", {},
                             { then, Obj("outro", "outro") }, true));
            c.push_back(Make("event.ui", "Ao clicar na UI", "Eventos", "Quando o botão da tela de UI com esse nome é clicado.",
                             { Text("nome", "botão", "Jogar") }, { then }, true));
            c.push_back(Make("event.timer", "A cada N segundos", "Eventos", "Repete sozinho, de tempos em tempos.",
                             { Num("segundos", "segundos", "1") }, { then }, true));
            c.push_back(Make("event.damage", "Ao levar dano", "Eventos", "Quando este objeto (com Vida) leva dano.", {},
                             { then, Num("quantidade", "quantidade"), Obj("quem", "quem") }, true));
            c.push_back(Make("event.death", "Ao morrer", "Eventos", "Quando a vida deste objeto chega a zero.", {}, { then, Obj("quem", "quem") }, true));
            c.push_back(Make("event.world", "Quando acontecer", "Eventos",
                             "Quando um objeto avisa um evento das mecânicas dele (Porta: Abriu, Coletável: Coletado, Inimigo: Morreu...). "
                             "Objeto vazio = este objeto.",
                             { Text("objeto", "objeto", ""), Text("evento", "evento", "Abriu", "event") },
                             { then, Obj("fonte", "quem avisou"), AnyPin("valor", "valor") }, true));
            c.push_back(Make("event.near", "Quando chegar perto", "Eventos", "Quando o objeto (o jogador, por padrão) chega a essa distância deste.",
                             { Text("quem", "quem", "Jogador"), Num("distancia", "distância", "3") }, { then, Obj("quem", "quem") }, true));

            // ---- Fluxo ----
            c.push_back(Make("flow.if", "Se", "Fluxo", "Segue por 'sim' ou por 'não'.", { Flow(), Bool("condicao", "condição") },
                             { Flow("yes", "sim"), Flow("no", "não") }));
            c.push_back(Make("flow.wait", "Esperar", "Fluxo", "Para por alguns segundos e continua (o resto do jogo segue).",
                             { Flow(), Num("segundos", "segundos", "1") }, { then }));
            c.push_back(Make("flow.once", "Só uma vez", "Fluxo", "Deixa passar só na primeira vez.", { Flow() }, { then }));
            c.push_back(Make("flow.repeat", "Repetir", "Fluxo", "Faz 'cada' N vezes e depois segue por 'depois'.",
                             { Flow(), Num("vezes", "vezes", "3") }, { Flow("each", "cada"), Num("indice", "índice"), Flow("after", "depois") }));

            // ---- Acoes ----
            c.push_back(Make("action.log", "Escrever no console", "Ações", "Mostra um texto no Console.", { Flow(), Text("texto", "texto", "Olá!") }, { then }));
            c.push_back(Make("action.move", "Mover (por segundo)", "Ações", "Anda na direção (metros por segundo). Use em 'A cada frame'.",
                             { Flow(), Obj("objeto", "objeto"), Vec("velocidade", "velocidade", "0,0,2") }, { then }));
            c.push_back(Make("action.rotate", "Girar (por segundo)", "Ações", "Gira (graus por segundo). Use em 'A cada frame'.",
                             { Flow(), Obj("objeto", "objeto"), Vec("graus", "graus", "0,90,0") }, { then }));
            c.push_back(Make("action.setPosition", "Definir posição", "Ações", "Teleporta o objeto.",
                             { Flow(), Obj("objeto", "objeto"), Vec("posicao", "posição", "0,1,0") }, { then }));
            c.push_back(Make("action.setActive", "Ligar/desligar objeto", "Ações", "Desligado some do jogo (e para de colidir).",
                             { Flow(), Obj("objeto", "objeto"), Bool("ligado", "ligado", "false") }, { then }));
            c.push_back(Make("action.destroy", "Destruir objeto", "Ações", "Apaga o objeto do jogo.", { Flow(), Obj("objeto", "objeto") }, { then }));
            c.push_back(Make("action.spawn", "Criar prefab", "Ações", "Cria uma cópia de um prefab (ou modelo).",
                             { Flow(), Text("prefab", "prefab", "", "prefab"), Vec("posicao", "posição", "0,1,0") }, { then, Obj("objeto", "criado") }));
            c.push_back(Make("action.sound", "Tocar som", "Ações", "Toca um efeito sonoro.", { Flow(), Text("som", "som", "", "sound") }, { then }));
            c.push_back(Make("action.loadScene", "Carregar cena", "Ações", "Troca de fase (no próximo frame).",
                             { Flow(), Text("cena", "cena", "", "scene") }, { then }));
            c.push_back(Make("action.uiText", "Mudar texto da UI", "Ações", "Troca o texto de um elemento das telas de UI.",
                             { Flow(), Text("nome", "elemento", "Pontos"), Text("texto", "texto", "") }, { then }));
            c.push_back(Make("action.uiShow", "Mostrar tela", "Ações", "Mostra uma tela de UI (.vui).", { Flow(), Text("tela", "tela", "", "screen") }, { then }));
            c.push_back(Make("action.uiHide", "Esconder tela", "Ações", "Esconde uma tela de UI (.vui).", { Flow(), Text("tela", "tela", "", "screen") }, { then }));
            c.push_back(Make("action.setData", "Guardar valor", "Ações", "Game.data[chave] = valor (fica entre cenas; textos da UI mostram {chave}).",
                             { Flow(), Text("chave", "chave", "pontos"), AnyPin("valor", "valor", "0") }, { then }));
            c.push_back(Make("action.addData", "Somar ao valor", "Ações", "Game.data[chave] = Game.data[chave] + quantidade.",
                             { Flow(), Text("chave", "chave", "pontos"), Num("quantidade", "quantidade", "1") }, { then }));
            c.push_back(Make("action.damage", "Causar dano", "Ações", "Tira vida de um objeto com Vida.",
                             { Flow(), Obj("objeto", "objeto"), Num("quantidade", "quantidade", "10") }, { then }));
            c.push_back(Make("action.send", "Mandar ação", "Ações", "Chama uma ação das mecânicas do objeto (Abrir, Ligar, Trancar...).",
                             { Flow(), Obj("objeto", "objeto"), Text("acao", "ação", "Abrir") }, { then }));
            c.push_back(Make("action.impulse", "Empurrar", "Ações", "Dá um empurrão num corpo com física (Dynamic).",
                             { Flow(), Obj("objeto", "objeto"), Vec("forca", "força", "0,5,0") }, { then }));
            c.push_back(Make("action.animation", "Tocar animação", "Ações", "Toca uma animação do modelo.",
                             { Flow(), Obj("objeto", "objeto"), Text("nome", "animação", "Walk") }, { then }));
            c.push_back(Make("action.tweenMove", "Mover suave", "Ações",
                             "Leva o objeto até o destino no tempo, por uma curva (posição como no Inspetor). Relativo: anda essa distância.",
                             { Flow(), Obj("objeto", "objeto"), Vec("destino", "destino", "0,2,0"), Num("segundos", "segundos", "1"),
                               Text("curva", "curva", "suave", "ease"), Bool("relativo", "relativo", "true"), Bool("esperar", "esperar terminar", "true") },
                             { then }));
            c.push_back(Make("action.tweenRotate", "Girar suave", "Ações", "Gira o objeto até o ângulo (graus) no tempo. Relativo: gira essa quantidade.",
                             { Flow(), Obj("objeto", "objeto"), Vec("graus", "graus", "0,90,0"), Num("segundos", "segundos", "1"),
                               Text("curva", "curva", "suave", "ease"), Bool("relativo", "relativo", "true"), Bool("esperar", "esperar terminar", "true") },
                             { then }));
            c.push_back(Make("action.tweenScale", "Escalar suave", "Ações", "Muda o tamanho do objeto no tempo.",
                             { Flow(), Obj("objeto", "objeto"), Vec("escala", "escala", "1.2,1.2,1.2"), Num("segundos", "segundos", "0.5"),
                               Text("curva", "curva", "voltar", "ease"), Bool("esperar", "esperar terminar", "true") },
                             { then }));
            c.push_back(Make("action.tweenStop", "Parar movimentos", "Ações", "Para os movimentos suaves do objeto onde eles estiverem.",
                             { Flow(), Obj("objeto", "objeto") }, { then }));
            c.push_back(Make("action.timeline", "Tocar linha do tempo", "Ações", "Toca uma Linha do Tempo do objeto (do começo). Nome vazio = a primeira.",
                             { Flow(), Obj("objeto", "objeto"), Text("nome", "linha do tempo", "") }, { then }));
            c.push_back(Make("action.timelineStop", "Parar linha do tempo", "Ações", "Para a Linha do Tempo onde ela estiver.",
                             { Flow(), Obj("objeto", "objeto"), Text("nome", "linha do tempo", "") }, { then }));
            c.push_back(Make("action.toggleActive", "Alternar ligado", "Ações", "Liga se estiver desligado e desliga se estiver ligado (lâmpada, porta secreta...).",
                             { Flow(), Obj("objeto", "objeto") }, { then }));
            c.push_back(Make("action.message", "Mostrar aviso", "Ações", "Mostra um aviso no meio da tela por alguns segundos.",
                             { Flow(), Text("texto", "texto", "Porta aberta!"), Num("segundos", "segundos", "2.5") }, { then }));
            c.push_back(Make("action.particles", "Soltar partículas", "Ações", "Solta partículas do objeto (ele precisa ter Partículas).",
                             { Flow(), Obj("objeto", "objeto"), Num("quantidade", "quantidade", "40") }, { then }));

            // ---- Valores ----
            c.push_back(Make("value.self", "Este objeto", "Valores", "O objeto que tem este script.", {}, { Obj("objeto", "objeto") }));
            c.push_back(Make("value.find", "Objeto pelo nome", "Valores", "Procura um objeto da cena pelo nome.",
                             { Text("nome", "nome", "Jogador") }, { Obj("objeto", "objeto") }));
            c.push_back(Make("value.number", "Número", "Valores", "Um número.", { Num("valor", "valor", "1") }, { Num("valor", "valor") }));
            c.push_back(Make("value.text", "Texto", "Valores", "Um texto.", { Text("valor", "valor", "texto") }, { Text("valor", "valor") }));
            c.push_back(Make("value.bool", "Sim/Não", "Valores", "Verdadeiro ou falso.", { Bool("valor", "valor", "true") }, { Bool("valor", "valor") }));
            c.push_back(Make("value.vector", "Vetor", "Valores", "Três números (x, y, z).", { Vec("valor", "valor", "0,1,0") }, { Vec("valor", "valor") }));
            c.push_back(Make("value.getData", "Ler valor", "Valores", "Game.data[chave] (ou o padrão, se ainda não existir).",
                             { Text("chave", "chave", "pontos"), Num("padrao", "padrão", "0") }, { AnyPin("valor", "valor") }));
            c.push_back(Make("value.position", "Posição de", "Valores", "Onde o objeto está.", { Obj("objeto", "objeto") }, { Vec("posicao", "posição") }));
            c.push_back(Make("value.name", "Nome de", "Valores", "O nome do objeto.", { Obj("objeto", "objeto") }, { Text("nome", "nome") }));
            c.push_back(Make("value.distance", "Distância", "Valores", "Metros entre dois objetos.", { Obj("a", "a"), Obj("b", "b") }, { Num("metros", "metros") }));
            c.push_back(Make("value.keyDown", "Tecla segurada", "Valores", "A tecla está apertada agora?", { Text("tecla", "tecla", "Space", "key") },
                             { Bool("apertada", "apertada") }));
            c.push_back(Make("value.random", "Aleatório", "Valores", "Um número sorteado entre mínimo e máximo.",
                             { Num("min", "mínimo", "0"), Num("max", "máximo", "1") }, { Num("valor", "valor") }));
            c.push_back(Make("value.time", "Tempo de jogo", "Valores", "Segundos desde o começo.", {}, { Num("segundos", "segundos") }));
            c.push_back(Make("value.valid", "Existe", "Valores", "O objeto existe (não foi destruído)?", { Obj("objeto", "objeto") }, { Bool("existe", "existe") }));

            // ---- Matematica e logica ----
            c.push_back(Make("math.add", "Somar", "Matemática", "a + b", { Num("a", "a", "0"), Num("b", "b", "1") }, { Num("r", "resultado") }));
            c.push_back(Make("math.sub", "Subtrair", "Matemática", "a - b", { Num("a", "a", "0"), Num("b", "b", "1") }, { Num("r", "resultado") }));
            c.push_back(Make("math.mul", "Multiplicar", "Matemática", "a × b", { Num("a", "a", "1"), Num("b", "b", "2") }, { Num("r", "resultado") }));
            c.push_back(Make("math.div", "Dividir", "Matemática", "a ÷ b", { Num("a", "a", "1"), Num("b", "b", "2") }, { Num("r", "resultado") }));
            c.push_back(Make("math.compare", "Comparar", "Lógica", "Compara dois valores (números ou textos).",
                             { AnyPin("a", "a", "0"), Text("op", "operação", ">", "compare"), AnyPin("b", "b", "0") }, { Bool("r", "resultado") }));
            c.push_back(Make("logic.and", "E", "Lógica", "Sim se os dois forem sim.", { Bool("a", "a"), Bool("b", "b") }, { Bool("r", "resultado") }));
            c.push_back(Make("logic.or", "Ou", "Lógica", "Sim se um dos dois for sim.", { Bool("a", "a"), Bool("b", "b", "false") }, { Bool("r", "resultado") }));
            c.push_back(Make("logic.not", "Não", "Lógica", "Inverte sim/não.", { Bool("a", "a") }, { Bool("r", "resultado") }));
            c.push_back(Make("text.join", "Juntar texto", "Lógica", "Junta dois textos (números viram texto).",
                             { AnyPin("a", "a", "Pontos: "), AnyPin("b", "b", "") }, { Text("r", "texto") }));
            return c;
        }

        // ------------------------------------------------------------ Lua

        std::string Quote(const std::string& text)
        {
            std::string out = "\"";
            for (unsigned char c : text)
            {
                switch (c)
                {
                case '\\': out += "\\\\"; break;
                case '"': out += "\\\""; break;
                case '\n': out += "\\n"; break;
                case '\r': break;
                case '\t': out += "\\t"; break;
                default: out += static_cast<char>(c);
                }
            }
            return out + "\"";
        }

        std::string NumberText(const std::string& text)
        {
            char* end = nullptr;
            const double value = std::strtod(text.c_str(), &end);
            if (end == text.c_str() || !std::isfinite(value)) return "0";
            std::ostringstream out;
            out << value;
            return out.str();
        }

        bool LooksNumber(const std::string& text)
        {
            if (text.empty()) return false;
            char* end = nullptr;
            std::strtod(text.c_str(), &end);
            return end && *end == '\0';
        }

        std::string VectorText(const std::string& text)
        {
            std::string parts[3] = { "0", "0", "0" };
            std::stringstream in(text);
            std::string item;
            int i = 0;
            while (i < 3 && std::getline(in, item, ',')) parts[i++] = NumberText(item);
            return "Vec3(" + parts[0] + ", " + parts[1] + ", " + parts[2] + ")";
        }

        std::string Literal(PinKind kind, const std::string& value)
        {
            switch (kind)
            {
            case PinKind::Number: return NumberText(value);
            case PinKind::Bool: return value == "false" || value == "0" || value == "não" ? "false" : "true";
            case PinKind::Text: return Quote(value);
            case PinKind::Vector: return VectorText(value);
            case PinKind::Object: return value.empty() ? "self.object" : "Scene.Find(" + Quote(value) + ")";
            case PinKind::Any:
                if (value == "true" || value == "false") return value;
                return LooksNumber(value) ? NumberText(value) : Quote(value);
            case PinKind::Flow: break;
            }
            return "nil";
        }

        std::string Convert(const std::string& expr, PinKind from, PinKind to)
        {
            if (from == to || to == PinKind::Any) return expr;
            if (to == PinKind::Text)
            {
                if (from == PinKind::Object) return "((" + expr + ") and (" + expr + ").name or \"\")";
                return "_s(" + expr + ")";
            }
            if (to == PinKind::Number && from == PinKind::Any) return "(tonumber(" + expr + ") or 0)";
            return expr;
        }

        struct Compiler
        {
            const VisualGraph& graph;
            CompileResult& result;
            std::set<int> reached;          // blocos usados
            std::set<int> variables;        // blocos com saida guardada em v_<id>
            std::set<int> exprStack;        // contra ciclos de valores
            bool yielded = false;

            std::string NodeLabel(const GraphNode& node) const
            {
                const NodeDef* def = FindNodeDef(node.type);
                return "Bloco '" + (def ? def->title : node.type) + "' (" + std::to_string(node.id) + ")";
            }

            void Error(const GraphNode& node, const std::string& text) { result.errors.push_back(NodeLabel(node) + ": " + text); }

            // Expressao da saida 'pin' do bloco.
            std::string Output(const GraphNode& node, const std::string& pin)
            {
                const NodeDef* def = FindNodeDef(node.type);
                reached.insert(node.id);
                const std::string& t = node.type;

                if (def && def->event)
                {
                    if (pin == "dt") return "dt";
                    if (pin == "outro") return "outro";
                    if (pin == "quantidade") return "amount";
                    if (pin == "quem") return "source";
                    if (pin == "fonte") return "fonte";
                    if (pin == "valor") return "valor";
                    return "nil";
                }

                if (t == "flow.repeat") return "i_" + std::to_string(node.id);
                if (t == "action.spawn") { variables.insert(node.id); return "v_" + std::to_string(node.id); }

                if (exprStack.count(node.id))
                {
                    Error(node, "os fios dos valores formam um círculo");
                    return "nil";
                }

                exprStack.insert(node.id);
                std::string e = "nil";
                auto in = [&](const char* p) { return Input(node, p); };

                if (t == "value.self") e = "self.object";
                else if (t == "value.find") e = "Scene.Find(" + in("nome") + ")";
                else if (t == "value.number" || t == "value.text" || t == "value.bool" || t == "value.vector") e = in("valor");
                else if (t == "value.getData") e = "(Game.data[" + in("chave") + "] or " + in("padrao") + ")";
                else if (t == "value.position") e = "_pos(" + in("objeto") + ")";
                else if (t == "value.name") e = "_name(" + in("objeto") + ")";
                else if (t == "value.distance") e = "(_pos(" + in("a") + ") - _pos(" + in("b") + ")):Length()";
                else if (t == "value.keyDown") e = "Input.IsKeyDown(" + in("tecla") + ")";
                else if (t == "value.random") e = "(" + in("min") + " + math.random() * (" + in("max") + " - " + in("min") + "))";
                else if (t == "value.time") e = "Time.time";
                else if (t == "value.valid") e = "_valid(" + in("objeto") + ")";
                else if (t == "math.add") e = "(" + in("a") + " + " + in("b") + ")";
                else if (t == "math.sub") e = "(" + in("a") + " - " + in("b") + ")";
                else if (t == "math.mul") e = "(" + in("a") + " * " + in("b") + ")";
                else if (t == "math.div") e = "_div(" + in("a") + ", " + in("b") + ")";
                else if (t == "math.compare")
                {
                    std::string op = graph.Value(node, "op");
                    if (op == "!=" || op == "≠") op = "~=";
                    if (op == "=") op = "==";
                    if (op != ">" && op != "<" && op != ">=" && op != "<=" && op != "==" && op != "~=")
                    {
                        Error(node, "operação desconhecida \"" + op + "\" (use > < >= <= == ~=)");
                        op = "==";
                    }
                    e = (op == "==" || op == "~=") ? "(" + in("a") + " " + op + " " + in("b") + ")"
                                                    : "(_n(" + in("a") + ") " + op + " _n(" + in("b") + "))";
                }
                else if (t == "logic.and") e = "(" + in("a") + " and " + in("b") + ")";
                else if (t == "logic.or") e = "(" + in("a") + " or " + in("b") + ")";
                else if (t == "logic.not") e = "(not " + in("a") + ")";
                else if (t == "text.join") e = "(_s(" + in("a") + ") .. _s(" + in("b") + "))";
                else Error(node, "este bloco não tem a saída \"" + pin + "\"");

                exprStack.erase(node.id);
                return e;
            }

            // Expressao de uma entrada: o fio ou o valor escrito.
            std::string Input(const GraphNode& node, const std::string& pin)
            {
                const NodeDef* def = FindNodeDef(node.type);
                const PinDef* target = def ? def->Input(pin) : nullptr;
                const PinKind kind = target ? target->kind : PinKind::Any;

                if (const GraphLink* link = graph.LinkInto(node.id, pin))
                {
                    const GraphNode* from = graph.Find(link->fromNode);
                    const NodeDef* fromDef = from ? FindNodeDef(from->type) : nullptr;
                    const PinDef* source = fromDef ? fromDef->Output(link->fromPin) : nullptr;

                    if (from && source)
                    {
                        return Convert(Output(*from, link->fromPin), source->kind, kind);
                    }
                }

                return Literal(kind, graph.Value(node, pin));
            }

            // Codigo de quem esta ligado na saida de fluxo 'pin'.
            std::string Next(const GraphNode& node, const std::string& pin, const std::string& indent, std::vector<int>& path)
            {
                for (const GraphLink& link : graph.links)
                {
                    if (link.fromNode == node.id && link.fromPin == pin)
                    {
                        if (const GraphNode* to = graph.Find(link.toNode)) return Statement(*to, indent, path);
                    }
                }
                return std::string();
            }

            std::string WithObject(const GraphNode& node, const std::string& indent, const std::string& body)
            {
                return indent + "do local o = " + Input(node, "objeto") + "; if _valid(o) then " + body + " end end\n";
            }

            std::string Statement(const GraphNode& node, const std::string& indent, std::vector<int>& path)
            {
                if (std::find(path.begin(), path.end(), node.id) != path.end())
                {
                    Error(node, "o fluxo volta para um bloco anterior (laço sem fim); use 'Repetir' ou 'A cada N segundos'");
                    return std::string();
                }

                const NodeDef* def = FindNodeDef(node.type);

                if (!def)
                {
                    Error(node, "tipo de bloco desconhecido");
                    return std::string();
                }

                if (def->event)
                {
                    Error(node, "um evento não pode receber fluxo (ele começa o caminho)");
                    return std::string();
                }

                reached.insert(node.id);
                path.push_back(node.id);
                const std::string& t = node.type;
                auto in = [&](const char* p) { return Input(node, p); };
                std::string code;
                const std::string id = std::to_string(node.id);

                if (t == "flow.if")
                {
                    code += indent + "if " + in("condicao") + " then\n";
                    code += Next(node, "yes", indent + "    ", path);
                    const std::string otherwise = Next(node, "no", indent + "    ", path);
                    if (!otherwise.empty()) code += indent + "else\n" + otherwise;
                    code += indent + "end\n";
                    path.pop_back();
                    return code;
                }

                if (t == "flow.repeat")
                {
                    code += indent + "for i_" + id + " = 1, math.floor(" + in("vezes") + ") do\n";
                    code += Next(node, "each", indent + "    ", path);
                    code += indent + "end\n";
                    code += Next(node, "after", indent, path);
                    path.pop_back();
                    return code;
                }

                if (t == "flow.once")
                {
                    code += indent + "if not self._once[" + id + "] then\n";
                    code += indent + "    self._once[" + id + "] = true\n";
                    code += Next(node, "then", indent + "    ", path);
                    code += indent + "end\n";
                    path.pop_back();
                    return code;
                }

                if (t == "flow.wait") { code += indent + "coroutine.yield(" + in("segundos") + ")\n"; yielded = true; }
                else if (t == "action.log") code += indent + "Log(_s(" + in("texto") + "))\n";
                else if (t == "action.move") code += WithObject(node, indent, "o:Translate(" + in("velocidade") + " * Time.dt)");
                else if (t == "action.rotate") code += WithObject(node, indent, "o:Rotate(" + in("graus") + " * Time.dt)");
                else if (t == "action.setPosition") code += WithObject(node, indent, "o.position = " + in("posicao"));
                else if (t == "action.setActive") code += WithObject(node, indent, "o.active = " + in("ligado"));
                else if (t == "action.destroy") code += WithObject(node, indent, "o:Destroy()");
                else if (t == "action.spawn") { variables.insert(node.id); code += indent + "v_" + id + " = Scene.Spawn(" + in("prefab") + ", " + in("posicao") + ")\n"; }
                else if (t == "action.sound") code += indent + "Audio.Play(" + in("som") + ")\n";
                else if (t == "action.loadScene") code += indent + "Game.LoadScene(" + in("cena") + ")\n";
                else if (t == "action.uiText") code += indent + "UI.SetText(" + in("nome") + ", _s(" + in("texto") + "))\n";
                else if (t == "action.uiShow") code += indent + "UI.Show(" + in("tela") + ")\n";
                else if (t == "action.uiHide") code += indent + "UI.Hide(" + in("tela") + ")\n";
                else if (t == "action.setData") code += indent + "Game.data[" + in("chave") + "] = " + in("valor") + "\n";
                else if (t == "action.addData")
                {
                    const std::string key = in("chave");
                    code += indent + "Game.data[" + key + "] = (tonumber(Game.data[" + key + "]) or 0) + " + in("quantidade") + "\n";
                }
                else if (t == "action.damage") code += WithObject(node, indent, "o:Damage(" + in("quantidade") + ", self.object)");
                else if (t == "action.send") code += WithObject(node, indent, "o:Send(" + in("acao") + ")");
                else if (t == "action.impulse") code += WithObject(node, indent, "o:AddImpulse(" + in("forca") + ")");
                else if (t == "action.animation") code += WithObject(node, indent, "o:PlayAnimation(" + in("nome") + ")");
                else if (t == "action.toggleActive") code += WithObject(node, indent, "o.active = not o.active");
                else if (t == "action.timeline") code += WithObject(node, indent, "o:PlayTimeline(" + in("nome") + ")");
                else if (t == "action.tweenMove" || t == "action.tweenRotate")
                {
                    const bool rotate = t == "action.tweenRotate";
                    const std::string value = in(rotate ? "graus" : "destino");
                    code += WithObject(node, indent, "if " + in("relativo") + " then Suave(o):" + (rotate ? "GirarPor(" : "MoverPor(") + value + ", " +
                                                         in("segundos") + "):Curva(" + in("curva") + ") else Suave(o):" + (rotate ? "Girar(" : "Mover(") +
                                                         value + ", " + in("segundos") + "):Curva(" + in("curva") + ") end");
                    code += indent + "if " + in("esperar") + " then coroutine.yield(" + in("segundos") + ") end\n";
                    yielded = true;
                }
                else if (t == "action.tweenScale")
                {
                    code += WithObject(node, indent, "Suave(o):Escalar(" + in("escala") + ", " + in("segundos") + "):Curva(" + in("curva") + ")");
                    code += indent + "if " + in("esperar") + " then coroutine.yield(" + in("segundos") + ") end\n";
                    yielded = true;
                }
                else if (t == "action.tweenStop") code += WithObject(node, indent, "Suave.Parar(o)");
                else if (t == "action.timelineStop") code += WithObject(node, indent, "o:StopTimeline(" + in("nome") + ")");
                else if (t == "action.message") code += indent + "Game.Message(_s(" + in("texto") + "), " + in("segundos") + ")\n";
                else if (t == "action.particles") code += WithObject(node, indent, "o:EmitParticles(math.floor(" + in("quantidade") + "))");
                else
                {
                    Error(node, "este bloco é um valor: ligue a saída dele numa entrada colorida, não no fluxo");
                    path.pop_back();
                    return std::string();
                }

                code += Next(node, "then", indent, path);
                path.pop_back();
                return code;
            }

            // Corpo de um evento: inline, ou numa corrotina se tiver "Esperar".
            std::string EventBody(const GraphNode& event, const std::string& indent)
            {
                variables.clear();
                yielded = false;
                std::vector<int> path;
                reached.insert(event.id);
                const std::string body = Next(event, "then", indent + "        ", path);

                if (body.empty())
                {
                    result.warnings.push_back(NodeLabel(event) + ": nada ligado na saída");
                    return std::string();
                }

                std::string locals;
                if (!variables.empty())
                {
                    locals = indent + "        local ";
                    bool first = true;
                    for (int v : variables) { locals += (first ? "v_" : ", v_") + std::to_string(v); first = false; }
                    locals += "\n";
                }

                if (yielded)
                {
                    return indent + "_run(self, function(self)\n" + locals + body + indent + "end)\n";
                }

                return indent + "do\n" + locals + body + indent + "end\n";
            }
        };

        std::string ClassName(const std::string& name)
        {
            std::string out;
            for (unsigned char c : name) out += (std::isalnum(c) || c == '_') ? static_cast<char>(c) : '_';
            if (out.empty() || std::isdigit(static_cast<unsigned char>(out[0]))) out = "G_" + out;
            return out;
        }
    }

    // ------------------------------------------------------------------ dados

    const PinDef* NodeDef::Input(const std::string& id) const
    {
        for (const PinDef& pin : inputs) if (pin.id == id) return &pin;
        return nullptr;
    }

    const PinDef* NodeDef::Output(const std::string& id) const
    {
        for (const PinDef& pin : outputs) if (pin.id == id) return &pin;
        return nullptr;
    }

    const std::vector<NodeDef>& VisualNodeCatalog()
    {
        static const std::vector<NodeDef> catalog = BuildCatalog();
        return catalog;
    }

    const NodeDef* FindNodeDef(const std::string& type)
    {
        for (const NodeDef& def : VisualNodeCatalog()) if (def.type == type) return &def;
        return nullptr;
    }

    const char* PinKindName(PinKind kind)
    {
        switch (kind)
        {
        case PinKind::Flow: return "fluxo";
        case PinKind::Number: return "número";
        case PinKind::Bool: return "sim/não";
        case PinKind::Text: return "texto";
        case PinKind::Vector: return "vetor";
        case PinKind::Object: return "objeto";
        case PinKind::Any: return "qualquer";
        }
        return "?";
    }

    GraphNode* VisualGraph::Find(int id)
    {
        for (GraphNode& node : nodes) if (node.id == id) return &node;
        return nullptr;
    }

    const GraphNode* VisualGraph::Find(int id) const
    {
        for (const GraphNode& node : nodes) if (node.id == id) return &node;
        return nullptr;
    }

    int VisualGraph::NextId() const
    {
        int best = 0;
        for (const GraphNode& node : nodes) best = std::max(best, node.id);
        return best + 1;
    }

    std::string VisualGraph::Value(const GraphNode& node, const std::string& pin) const
    {
        const auto it = node.values.find(pin);
        if (it != node.values.end()) return it->second;
        const NodeDef* def = FindNodeDef(node.type);
        const PinDef* input = def ? def->Input(pin) : nullptr;
        return input ? input->defaultValue : std::string();
    }

    const GraphLink* VisualGraph::LinkInto(int node, const std::string& pin) const
    {
        for (const GraphLink& link : links) if (link.toNode == node && link.toPin == pin) return &link;
        return nullptr;
    }

    bool VisualGraph::CanLink(int fromNode, const std::string& fromPin, int toNode, const std::string& toPin, std::string* why) const
    {
        auto fail = [why](const std::string& text) { if (why) *why = text; return false; };
        const GraphNode* from = Find(fromNode);
        const GraphNode* to = Find(toNode);
        if (!from || !to) return fail("bloco não existe");
        if (fromNode == toNode) return fail("não dá para ligar um bloco nele mesmo");
        const NodeDef* fromDef = FindNodeDef(from->type);
        const NodeDef* toDef = FindNodeDef(to->type);
        const PinDef* out = fromDef ? fromDef->Output(fromPin) : nullptr;
        const PinDef* in = toDef ? toDef->Input(toPin) : nullptr;
        if (!out || !in) return fail("pino não existe");

        const bool outFlow = out->kind == PinKind::Flow;
        const bool inFlow = in->kind == PinKind::Flow;
        if (outFlow != inFlow) return fail("fio de fluxo (branco) só liga em fluxo");
        if (outFlow) return true;

        if (out->kind == in->kind || in->kind == PinKind::Any || out->kind == PinKind::Any) return true;
        if (in->kind == PinKind::Text) return true;   // vira texto
        return fail(std::string("tipos diferentes: ") + PinKindName(out->kind) + " → " + PinKindName(in->kind));
    }

    bool VisualGraph::Link(int fromNode, const std::string& fromPin, int toNode, const std::string& toPin, std::string* why)
    {
        if (!CanLink(fromNode, fromPin, toNode, toPin, why)) return false;

        const NodeDef* fromDef = FindNodeDef(Find(fromNode)->type);
        const bool flow = fromDef->Output(fromPin)->kind == PinKind::Flow;

        // Fluxo: uma saida segue para um lugar so. Dado: uma entrada recebe um fio so.
        links.erase(std::remove_if(links.begin(), links.end(), [&](const GraphLink& l)
        {
            return flow ? (l.fromNode == fromNode && l.fromPin == fromPin) : (l.toNode == toNode && l.toPin == toPin);
        }), links.end());

        links.push_back({ fromNode, fromPin, toNode, toPin });
        return true;
    }

    void VisualGraph::Unlink(int node, const std::string& pin, bool input)
    {
        links.erase(std::remove_if(links.begin(), links.end(), [&](const GraphLink& l)
        {
            return input ? (l.toNode == node && l.toPin == pin) : (l.fromNode == node && l.fromPin == pin);
        }), links.end());
    }

    void VisualGraph::Remove(int node)
    {
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [node](const GraphNode& n) { return n.id == node; }), nodes.end());
        links.erase(std::remove_if(links.begin(), links.end(), [node](const GraphLink& l) { return l.fromNode == node || l.toNode == node; }),
                    links.end());
    }

    std::string VisualGraph::SaveToString() const
    {
        Json root;
        FileVersion::Stamp(root, "vertex-graph");
        Json list = Json::array();

        for (const GraphNode& node : nodes)
        {
            Json j;
            j["id"] = node.id;
            j["type"] = node.type;
            j["position"] = Json::array({ std::round(node.x), std::round(node.y) });
            j["values"] = Json::object();
            for (const auto& value : node.values) j["values"][value.first] = value.second;
            if (!node.comment.empty()) j["comment"] = node.comment;
            list.push_back(std::move(j));
        }

        root["nodes"] = std::move(list);
        Json links_ = Json::array();
        for (const GraphLink& link : links)
            links_.push_back({ { "from", Json::array({ link.fromNode, link.fromPin }) }, { "to", Json::array({ link.toNode, link.toPin }) } });
        root["links"] = std::move(links_);
        return root.dump(2) + "\n";
    }

    bool VisualGraph::LoadFromString(const std::string& text, std::string& error)
    {
        Json root = Json::parse(text, nullptr, false);

        if (root.is_discarded() || !root.is_object() || root.value("format", std::string()) != "vertex-graph")
        {
            error = "não é um script visual (format != vertex-graph) ou o arquivo está quebrado";
            return false;
        }

        const FileVersion::Result version = FileVersion::Upgrade("vertex-graph", root);
        if (!version.ok)
        {
            error = version.error;
            return false;
        }
        if (const std::string note = FileVersion::Describe("vertex-graph", version, "(script visual)"); !note.empty()) std::cout << note << "\n";

        VisualGraph loaded;

        try
        {
            if (root.contains("nodes") && root["nodes"].is_array())
            {
                for (const Json& j : root["nodes"])
                {
                    GraphNode node;
                    node.id = j.value("id", 0);
                    node.type = j.value("type", std::string());
                    if (j.contains("position") && j["position"].is_array() && j["position"].size() >= 2)
                    {
                        node.x = j["position"][0].get<float>();
                        node.y = j["position"][1].get<float>();
                    }
                    if (j.contains("values") && j["values"].is_object())
                    {
                        for (auto it = j["values"].begin(); it != j["values"].end(); ++it)
                            node.values[it.key()] = it.value().is_string() ? it.value().get<std::string>() : it.value().dump();
                    }
                    node.comment = j.value("comment", std::string());
                    if (node.id > 0 && !loaded.Find(node.id)) loaded.nodes.push_back(std::move(node));
                }
            }

            if (root.contains("links") && root["links"].is_array())
            {
                for (const Json& j : root["links"])
                {
                    if (!j.contains("from") || !j.contains("to")) continue;
                    GraphLink link{ j["from"][0].get<int>(), j["from"][1].get<std::string>(), j["to"][0].get<int>(), j["to"][1].get<std::string>() };
                    if (loaded.Find(link.fromNode) && loaded.Find(link.toNode)) loaded.links.push_back(link);
                }
            }
        }
        catch (const std::exception& exception)
        {
            error = std::string("campo com tipo errado: ") + exception.what();
            return false;
        }

        *this = std::move(loaded);
        return true;
    }

    // ------------------------------------------------------------- traducao

    CompileResult CompileToLua(const VisualGraph& graph, const std::string& className)
    {
        CompileResult result;
        Compiler compiler{ graph, result, {}, {}, {}, false };
        const std::string name = ClassName(className);

        std::string start, update, collision, collisionExit, damage, death, world;
        bool usesTimers = false;

        for (const GraphNode& node : graph.nodes)
        {
            const NodeDef* def = FindNodeDef(node.type);

            if (!def)
            {
                compiler.Error(node, "tipo de bloco desconhecido (\"" + node.type + "\")");
                continue;
            }

            if (!def->event) continue;
            const std::string& t = node.type;
            const std::string id = std::to_string(node.id);

            if (t == "event.start") start += compiler.EventBody(node, "    ");
            else if (t == "event.update") update += compiler.EventBody(node, "    ");
            else if (t == "event.collision") collision += compiler.EventBody(node, "    ");
            else if (t == "event.collisionExit") collisionExit += compiler.EventBody(node, "    ");
            else if (t == "event.damage") damage += compiler.EventBody(node, "    ");
            else if (t == "event.death") death += compiler.EventBody(node, "    ");
            else if (t == "event.key" || t == "event.ui")
            {
                const std::string test = t == "event.key" ? "Input.WasKeyPressed(" + compiler.Input(node, "tecla") + ")"
                                                         : "UI.Clicked(" + compiler.Input(node, "nome") + ")";
                const std::string body = compiler.EventBody(node, "        ");
                if (!body.empty()) update += "    if " + test + " then\n" + body + "    end\n";
            }
            else if (t == "event.world")
            {
                const std::string body = compiler.EventBody(node, "        ");
                if (body.empty()) continue;
                const std::string objectName = compiler.Input(node, "objeto");
                world += "    if evento == " + compiler.Input(node, "evento") + " and (" + objectName + " == \"\" and fonte == self.object or " +
                         objectName + " ~= \"\" and _name(fonte) == " + objectName + ") then\n" + body + "    end\n";
            }
            else if (t == "event.near")
            {
                const std::string body = compiler.EventBody(node, "        ");
                if (body.empty()) continue;
                update += "    do\n";
                update += "        local source = Scene.Find(" + compiler.Input(node, "quem") + ")\n";
                update += "        local perto = _valid(source) and (source.position - self.object.position):Length() <= " +
                          compiler.Input(node, "distancia") + "\n";
                update += "        if perto and not self._near[" + id + "] then\n";
                update += "            self._near[" + id + "] = true\n" + body;
                update += "        elseif not perto then\n";
                update += "            self._near[" + id + "] = false\n";
                update += "        end\n";
                update += "    end\n";
            }
            else if (t == "event.timer")
            {
                const std::string body = compiler.EventBody(node, "        ");
                if (body.empty()) continue;
                usesTimers = true;
                const std::string seconds = "math.max(" + compiler.Input(node, "segundos") + ", 0.01)";
                update += "    self._timers[" + id + "] = (self._timers[" + id + "] or 0) + dt\n";
                update += "    if self._timers[" + id + "] >= " + seconds + " then\n";
                update += "        self._timers[" + id + "] = self._timers[" + id + "] - " + seconds + "\n";
                update += body;
                update += "    end\n";
            }
        }

        // Blocos que nao chegam a nenhum evento.
        for (const GraphNode& node : graph.nodes)
        {
            if (!compiler.reached.count(node.id) && FindNodeDef(node.type))
            {
                result.warnings.push_back(compiler.NodeLabel(node) + ": não está ligado a nenhum evento (não faz nada)");
            }
        }

        std::ostringstream lua;
        lua << "-- Gerado pela Vertex a partir de um script visual (.vgraph). Não edite: abra o .vgraph.\n"
            << "local " << name << " = { props = {} }\n\n"
            << "local function _valid(o) return o ~= nil and o:IsValid() end\n"
            << "local function _pos(o) if _valid(o) then return o.position end return Vec3(0, 0, 0) end\n"
            << "local function _name(o) if _valid(o) then return o.name end return \"\" end\n"
            << "local function _n(v) return tonumber(v) or 0 end\n"
            << "local function _s(v)\n"
            << "    if math.type(v) == \"float\" and v == math.floor(v) and math.abs(v) < 1e15 then return string.format(\"%d\", v) end\n"
            << "    return tostring(v)\n"
            << "end\n"
            << "local function _div(a, b) if b == 0 then return 0 end return a / b end\n"
            << "local function _keep(self, co, wait)\n"
            << "    if coroutine.status(co) ~= \"dead\" then table.insert(self._waits, { co = co, t = tonumber(wait) or 0 }) end\n"
            << "end\n"
            << "local function _run(self, fn)\n"
            << "    local co = coroutine.create(fn)\n"
            << "    local ok, wait = coroutine.resume(co, self)\n"
            << "    if not ok then error(wait, 0) end\n"
            << "    _keep(self, co, wait)\n"
            << "end\n\n";

        lua << "function " << name << ":Start()\n"
            << "    self._waits = {}\n"
            << "    self._timers = {}\n"
            << "    self._once = self._once or {}\n"
            << "    self._near = {}\n"
            << start
            << "end\n\n";

        lua << "function " << name << ":Update(dt)\n"
            << "    self._waits = self._waits or {}\n"
            << "    self._timers = self._timers or {}\n"
            << "    self._once = self._once or {}\n"
            << "    self._near = self._near or {}\n"
            << "    -- \"Esperar\": acorda o que ja esperou o bastante\n"
            << "    if #self._waits > 0 then\n"
            << "        local waiting = self._waits\n"
            << "        self._waits = {}\n"
            << "        for _, w in ipairs(waiting) do\n"
            << "            w.t = w.t - dt\n"
            << "            if w.t <= 0 then\n"
            << "                local ok, wait = coroutine.resume(w.co, self)\n"
            << "                if not ok then error(wait, 0) end\n"
            << "                _keep(self, w.co, wait)\n"
            << "            else\n"
            << "                table.insert(self._waits, w)\n"
            << "            end\n"
            << "        end\n"
            << "    end\n"
            << update
            << "end\n\n";
        (void)usesTimers;

        if (!collision.empty()) lua << "function " << name << ":OnCollisionEnter(outro)\n" << collision << "end\n\n";
        if (!collisionExit.empty()) lua << "function " << name << ":OnCollisionExit(outro)\n" << collisionExit << "end\n\n";
        if (!damage.empty()) lua << "function " << name << ":OnDamage(amount, source)\n" << damage << "end\n\n";
        if (!death.empty()) lua << "function " << name << ":OnDeath(source)\n" << death << "end\n\n";
        if (!world.empty())
            lua << "function " << name << ":OnWorldEvent(fonte, tipo, evento, valor)\n    self._once = self._once or {}\n    self._waits = self._waits or {}\n" << world
                << "end\n\n";
        lua << "return " << name << "\n";

        result.lua = lua.str();
        result.ok = result.errors.empty();
        return result;
    }

    bool CompileGraphText(const std::string& text, const std::string& className, std::string& lua, std::string& error)
    {
        VisualGraph graph;

        if (!graph.LoadFromString(text, error))
        {
            return false;
        }

        const CompileResult result = CompileToLua(graph, className);

        if (!result.ok)
        {
            error = result.errors.front();
            for (size_t i = 1; i < result.errors.size(); ++i) error += "; " + result.errors[i];
            return false;
        }

        lua = result.lua;
        return true;
    }
}
