#pragma once

/*
    Versao dos arquivos da engine e conversao automatica.

    Todo arquivo JSON da engine leva no topo:

        "format":  "vertex-scene"     (o tipo)
        "version": 1                  (o formato daquele tipo)
        "engine":  "0.9.0"            (a engine que gravou)

    Quando um formato mudar (campo renomeado, estrutura nova...), a versao
    dele sobe na tabela de FileVersion.cpp e entra uma conversao da versao
    anterior para a nova (RegisterMigration). Ao abrir um arquivo antigo,
    Upgrade aplica as conversoes em ordem (1 -> 2 -> 3...) e o resto do
    codigo so conhece o formato atual. Ao salvar por cima de um arquivo de
    outra versao, BackupBeforeOverwrite guarda o original ao lado
    (cena.vscene.v1.bak), para nada se perder.

    Arquivo de uma engine MAIS NOVA: abre do mesmo jeito (campos que esta
    engine nao conhece sao ignorados) e avisa; o editor guarda o original
    antes de salvar por cima.
*/

#include <json.hpp>

#include <functional>
#include <string>
#include <vector>

namespace Vertex::FileVersion
{
    using Json = nlohmann::ordered_json;
    using Migration = std::function<void(Json& root)>;

    // Versao atual de cada tipo ("vertex-scene", "vertex-project"...). 0 = desconhecido.
    int CurrentVersion(const std::string& format);

    // Nome para mensagens ("cena", "projeto"...).
    std::string FormatName(const std::string& format);

    // Conversao de 'from' para 'from + 1' do tipo 'format'.
    void RegisterMigration(const std::string& format, int from, Migration migration, const std::string& description);

    struct Result
    {
        bool ok = true;              // false: falta conversao no meio do caminho (error explica)
        int fileVersion = 1;         // como estava no arquivo (sem "version": 1)
        int currentVersion = 1;
        bool upgraded = false;       // passou por conversoes
        bool newer = false;          // feito por uma engine mais nova
        std::string savedBy;         // "engine" do arquivo (vazio em arquivos antigos)
        std::vector<std::string> steps;   // descricao de cada conversao aplicada
        std::string error;
    };

    // Leva o JSON (ja aberto) para o formato atual. currentVersion = 0 usa a tabela.
    Result Upgrade(const std::string& format, Json& root, int currentVersion = 0);
    Result Upgrade(const std::string& format, nlohmann::json& root, int currentVersion = 0);

    // Mensagem curta para o console ("cena convertida do formato 1 para 2: ...").
    // Vazia quando nao houve nada a dizer.
    std::string Describe(const std::string& format, const Result& result, const std::string& file);

    // Escreve format, version e engine no topo do JSON.
    void Stamp(Json& root, const std::string& format, int currentVersion = 0);
    void Stamp(nlohmann::json& root, const std::string& format, int currentVersion = 0);

    // Le so a versao gravada num arquivo (0 se nao der para ler).
    int ReadFileVersion(const std::string& path);

    // Antes de salvar por cima de um arquivo de outra versao: copia para
    // "<arquivo>.v<versao>.bak" (uma vez; nao apaga uma copia que ja existe).
    // Devolve o caminho da copia (vazio se nao precisou).
    std::string BackupBeforeOverwrite(const std::string& path, int currentVersion);
}
