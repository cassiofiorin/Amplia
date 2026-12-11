// Dataset compartilhado de análises — o formato do arquivo, sem banco e sem Qt.
//
// O desenho está em docs/COMPARTILHAMENTO.md §3: TSV com cabeçalho obrigatório, uma linha por
// valor agregado, chave `norm/v1` e nada que descreva hábito. Este arquivo implementa só a
// parte pura — escrever a linha, ler a linha, conferir se ela é válida e escolher o consenso
// entre as linhas de uma mesma obra. Banco e interface ficam de fora, para o formato poder
// ser testado (e conferido pelo CI do repo de dados) sem abrir biblioteca.
#pragma once

#include <string>
#include <vector>

namespace wamp {

/// Primeira linha do arquivo. `norm/v1` é a versão das regras de identidade: o importador
/// recusa o arquivo inteiro quando a versão do cabeçalho não é a que ele conhece.
inline constexpr const char* kShareTitle = "# amplia analises norm/v1";
/// Segunda linha, só documentação (o leitor de fato é o parser; esta linha é ignorada).
inline constexpr const char* kShareColumns =
    "# key\tartist\talbum\ttitle\tdur_s\tbpm\tkey_pc\tkey_major\tconfidence\tmeasurements";

/// Uma medição pronta para ir ao arquivo.
struct ShareRow {
  std::string key;        ///< chave `norm/v1` (hexadecimal)
  std::string artist;     ///< como o contribuidor tem, para leitura humana
  std::string album;
  std::string title;
  int durationS = 0;      ///< segundos cheios
  double bpm = 0.0;
  int keyPc = 0;          ///< 0–11
  int keyMajor = 0;       ///< 0 menor, 1 maior
  double confidence = 0.0;///< 0–1
  int measurements = 1;   ///< quantas vezes esse mesmo valor foi medido
};

/// Linha TSV pronta (sem `\n`). Tabs e quebras dentro dos textos viram espaço: um nome com tab
/// quebraria a coluna, e o formato não tem escape.
std::string shareLine(const ShareRow& row);

/// Lê uma linha de dados. Devolve `false` e explica em `error` quando a linha não tem dez
/// colunas ou traz número inválido. Não confere a chave: isso é papel de `shareRowValid`.
bool parseShareLine(const std::string& line, ShareRow* row, std::string* error);

/// Cabeçalho aceito? Só a versão exata `norm/v1` entra — outro arquivo é recusado inteiro,
/// nunca misturado (as regras mudam de significado entre versões).
bool isShareHeader(const std::string& line);

/// Sanidade da linha: bpm 20–400, key_pc 0–11, key_major 0/1, confidence 0–1, dur_s 1–3600,
/// measurements ≥ 1 e a chave tem de casar com o que a própria linha diz ser. A última checagem
/// é o que impede um arquivo adulterado de gravar medição em outra obra.
bool shareRowValid(const ShareRow& row);

/// Dentre as linhas da mesma obra, escolhe a que vence o consenso: maior soma de
/// `measurements`; empate vai para a maior confiança média; novo empate, o menor bpm.
/// Devolve o índice em `rows` ou `rows.size()` quando nada é válido.
std::size_t pickShareConsensus(const std::vector<ShareRow>& rows);

/// Nome sugerido do arquivo: `amplia-analises-<AAAAMMDD>-<escopo>.tsv`. A data fica no nome,
/// nunca na linha (D-...: o arquivo é dado, não diário).
std::string shareFileName(const std::string& dateYYYYMMDD, const std::string& scope);

}  // namespace wamp
