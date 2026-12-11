#include "wamp/work_key.h"
#include "wamp/share.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace wamp {
namespace {

std::string stripTabs(std::string value) {
  for (char& c : value) {
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  }
  return value;
}

std::string trim(std::string_view text) {
  std::size_t first = 0;
  std::size_t last = text.size();
  while (first < last && (text[first] == ' ' || text[first] == '\t')) ++first;
  while (last > first && (text[last - 1] == ' ' || text[last - 1] == '\t')) --last;
  return std::string(text.substr(first, last - first));
}

std::string lower(std::string value) {
  for (char& c : value) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return value;
}

/// Número decimal curto e estável: `0.31`, nunca `0.31000000001`. O arquivo é lido por gente
/// e comparado por máquina; o formato tem de ser o mesmo dos dois lados.
std::string formatDecimal(double value) {
  // `snprintf("%.3f")` respeita LC_NUMERIC e o processo roda em pt_BR: o arquivo saía com
  // vírgula ("115,"), o que quebra o formato e o próprio leitor. `to_chars` é independente
  // de locale e escreve sempre com ponto.
  char buffer[32];
  const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value,
                                     std::chars_format::fixed, 3);
  if (result.ec != std::errc()) return std::string("0");
  std::string text(buffer, result.ptr);
  while (!text.empty() && text.back() == '0') text.pop_back();
  if (!text.empty() && text.back() == '.') text.pop_back();
  return text.empty() ? std::string("0") : text;
}

bool parseInt(std::string_view text, int* value) {
  const std::string clean = trim(text);
  if (clean.empty()) return false;
  auto [end, error] = std::from_chars(clean.data(), clean.data() + clean.size(), *value);
  return error == std::errc() && end == clean.data() + clean.size();
}

bool parseDouble(std::string_view text, double* value) {
  const std::string clean = trim(text);
  if (clean.empty()) return false;
  // `from_chars` é independente de locale, e o locale do processo pode ser pt_BR (vírgula
  // decimal): `strtod`/`stod` leriam "0.5" como 0 e o arquivo inteiro viraria "ilegível".
  double parsed = 0.0;
  auto [end, error] = std::from_chars(clean.data(), clean.data() + clean.size(), parsed);
  if (error != std::errc() || end != clean.data() + clean.size()) return false;
  *value = parsed;
  return true;
}

std::vector<std::string_view> splitTabs(const std::string& line) {
  std::vector<std::string_view> fields;
  std::size_t start = 0;
  while (true) {
    const std::size_t tab = line.find('\t', start);
    if (tab == std::string::npos) {
      fields.emplace_back(line.data() + start, line.size() - start);
      return fields;
    }
    fields.emplace_back(line.data() + start, tab - start);
    start = tab + 1;
  }
}

}  // namespace

std::string shareLine(const ShareRow& row) {
  std::string line;
  line.reserve(160);
  line += row.key;
  line += '\t';
  line += stripTabs(row.artist);
  line += '\t';
  line += stripTabs(row.album);
  line += '\t';
  line += stripTabs(row.title);
  line += '\t';
  line += std::to_string(row.durationS);
  line += '\t';
  line += formatDecimal(row.bpm);
  line += '\t';
  line += std::to_string(row.keyPc);
  line += '\t';
  line += std::to_string(row.keyMajor);
  line += '\t';
  line += formatDecimal(row.confidence);
  line += '\t';
  line += std::to_string(row.measurements);
  return line;
}

bool parseShareLine(const std::string& line, ShareRow* row, std::string* error) {
  const auto fail = [error](const char* reason) {
    if (error != nullptr) *error = reason;
    return false;
  };
  if (row == nullptr) return fail("linha nula");
  const auto fields = splitTabs(line);
  if (fields.size() != 10) return fail("a linha não tem dez colunas");
  row->key = lower(trim(fields[0]));
  row->artist = trim(fields[1]);
  row->album = trim(fields[2]);
  row->title = trim(fields[3]);
  if (!parseInt(fields[4], &row->durationS)) return fail("duração inválida");
  if (!parseDouble(fields[5], &row->bpm)) return fail("bpm inválido");
  if (!parseInt(fields[6], &row->keyPc)) return fail("tom inválido");
  if (!parseInt(fields[7], &row->keyMajor)) return fail("modo inválido");
  if (!parseDouble(fields[8], &row->confidence)) return fail("confiança inválida");
  if (!parseInt(fields[9], &row->measurements)) return fail("contagem inválida");
  return true;
}

bool isShareHeader(const std::string& line) {
  return trim(line) == kShareTitle;
}

bool shareRowValid(const ShareRow& row) {
  if (row.key.empty()) return false;
  if (row.durationS < 1 || row.durationS > 3600) return false;
  if (!(row.bpm >= 20.0 && row.bpm <= 400.0)) return false;
  if (row.keyPc < 0 || row.keyPc > 11) return false;
  if (row.keyMajor != 0 && row.keyMajor != 1) return false;
  if (!(row.confidence >= 0.0 && row.confidence <= 1.0)) return false;
  if (row.measurements < 1) return false;
  // A chave é reconstruída a partir do texto: se não casa, a linha fala de outra obra (ou de
  // outra versão das regras) e não pode gravar nada.
  return workKey(row.artist, row.album, row.title) == row.key;
}

std::size_t pickShareConsensus(const std::vector<ShareRow>& rows) {
  std::size_t best = rows.size();
  long bestWeight = -1;
  double bestConfidence = -1.0;
  double bestBpm = 0.0;
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const ShareRow& row = rows[i];
    if (!shareRowValid(row)) continue;
    if (row.measurements > bestWeight ||
        (row.measurements == bestWeight &&
         (row.confidence > bestConfidence ||
          (row.confidence == bestConfidence && row.bpm < bestBpm)))) {
      best = i;
      bestWeight = row.measurements;
      bestConfidence = row.confidence;
      bestBpm = row.bpm;
    }
  }
  return best;
}

std::string shareFileName(const std::string& dateYYYYMMDD, const std::string& scope) {
  std::string name = "amplia-analises-";
  name += dateYYYYMMDD;
  name += '-';
  for (char c : scope) {
    const bool ok = std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_';
    name += ok ? c : '_';
  }
  name += ".tsv";
  return name;
}

}  // namespace wamp
