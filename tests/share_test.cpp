// Formato do arquivo compartilhado de análises (docs/COMPARTILHAMENTO.md §3).
#include <clocale>
#include <cstdio>
#include <string>
#include <vector>

#include "wamp/share.h"
#include "wamp/work_key.h"

namespace {

int failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    std::printf("FALHOU: %s\n", what);
    ++failures;
  }
}

wamp::ShareRow row(const std::string& artist, const std::string& title, int durS, double bpm,
                   int keyPc, int keyMajor, double confidence, int measurements) {
  wamp::ShareRow r;
  r.artist = artist;
  r.album = "album";
  r.title = title;
  r.durationS = durS;
  r.bpm = bpm;
  r.keyPc = keyPc;
  r.keyMajor = keyMajor;
  r.confidence = confidence;
  r.measurements = measurements;
  r.key = wamp::workKey(r.artist, r.album, r.title);
  return r;
}

}  // namespace

int main() {
  // Ida e volta: o que sai do arquivo é o que entra.
  const wamp::ShareRow original = row("a-ha", "Celice", 221, 115.0, 9, 0, 0.31, 3);
  const std::string line = wamp::shareLine(original);
  wamp::ShareRow read;
  std::string error;
  check(wamp::parseShareLine(line, &read, &error), "linha válida é lida");
  check(read.key == original.key, "chave sobrevive");
  check(read.durationS == 221 && read.measurements == 3, "inteiros sobrevivem");
  check(read.bpm > 114.9 && read.bpm < 115.1, "bpm sobrevive");
  check(read.keyPc == 9 && read.keyMajor == 0, "tom e modo sobrevivem");
  check(wamp::shareRowValid(read), "linha lida é válida");

  // Tab no texto não pode quebrar a coluna.
  wamp::ShareRow tabby = row("a-ha", "Celice", 221, 115.0, 9, 0, 0.31, 3);
  tabby.artist = "a\t-ha";
  tabby.key = wamp::workKey(tabby.artist, tabby.album, tabby.title);
  const std::string tabLine = wamp::shareLine(tabby);
  check(tabLine.find('\t') != std::string::npos, "a linha tem separadores");
  wamp::ShareRow tabRead;
  check(wamp::parseShareLine(tabLine, &tabRead, &error), "tab trocado por espaço ainda lê");
  check(tabRead.artist.find('\t') == std::string::npos, "sem tab dentro do campo");

  // Cabeçalho: só norm/v1 entra.
  check(wamp::isShareHeader(wamp::kShareTitle), "cabeçalho v1 aceito");
  check(!wamp::isShareHeader("# amplia analises norm/v2"), "cabeçalho v2 recusado");
  check(!wamp::isShareHeader("# qualquer outra coisa"), "cabeçalho estranho recusado");

  // Sanidade.
  wamp::ShareRow bad = row("a-ha", "Celice", 221, 500.0, 9, 0, 0.31, 1);
  check(!wamp::shareRowValid(bad), "bpm fora da faixa é inválido");
  bad = row("a-ha", "Celice", 221, 115.0, 12, 0, 0.31, 1);
  check(!wamp::shareRowValid(bad), "key_pc fora da faixa é inválido");
  bad = row("a-ha", "Celice", 221, 115.0, 9, 0, 0.31, 1);
  bad.title = "outra musica";  // chave deixa de casar
  check(!wamp::shareRowValid(bad), "chave que não casa é inválida");

  // Consenso: soma de medições, depois confiança, depois bpm menor.
  std::vector<wamp::ShareRow> crowd;
  crowd.push_back(row("a-ha", "Celice", 221, 115.0, 9, 0, 0.31, 1));
  crowd.push_back(row("a-ha", "Celice", 221, 112.0, 9, 0, 0.40, 4));
  crowd.push_back(row("a-ha", "Celice", 221, 118.0, 9, 0, 0.90, 2));
  const std::size_t winner = wamp::pickShareConsensus(crowd);
  check(winner < crowd.size() && crowd[winner].measurements == 4, "consenso pela soma");
  std::vector<wamp::ShareRow> tie;
  tie.push_back(row("x", "y", 100, 100.0, 1, 1, 0.50, 3));
  tie.push_back(row("x", "y", 100, 90.0, 1, 1, 0.50, 3));
  const std::size_t tieWinner = wamp::pickShareConsensus(tie);
  check(tieWinner == 1, "empate total vai para o bpm menor");
  check(wamp::pickShareConsensus({}) == 0, "lista vazia devolve size()");

  // Locale de vírgula decimal (pt_BR): o arquivo é sempre ponto, e o parser não pode
  // depender do locale do processo — foi assim que "0.5" virou linha ilegível no app.
  std::setlocale(LC_NUMERIC, "pt_BR.UTF-8");
  wamp::ShareRow fromLocale;
  check(wamp::parseShareLine(line, &fromLocale, &error),
        "linha lê com locale de vírgula decimal");
  check(fromLocale.confidence > 0.20 && fromLocale.confidence < 0.40,
        "decimal do arquivo não depende do locale");

  // Exportação também não pode depender do locale: o arquivo tem ponto, nunca vírgula.
  std::setlocale(LC_NUMERIC, "pt_BR.UTF-8");
  wamp::ShareRow toLine;
  toLine.key = "abc";
  toLine.artist = "A";
  toLine.album = "B";
  toLine.title = "C";
  toLine.durationS = 100;
  toLine.bpm = 115.5;
  toLine.keyPc = 9;
  toLine.keyMajor = 0;
  toLine.confidence = 1.0;
  toLine.measurements = 1;
  const std::string exported = wamp::shareLine(toLine);
  check(exported.find("115.5") != std::string::npos,
        "decimal exportado usa ponto mesmo em pt_BR");
  check(exported.find(',') == std::string::npos, "nenhuma vírgula no arquivo exportado");

  // Texto hostil é texto: a linha com "cara de SQL" é só um artista esquisito, e a chave
  // que não casa com o próprio texto é recusada — o banco nunca vê a string como SQL.
  wamp::ShareRow hostile = row("x'; DROP TABLE tracks;--", "Celice", 221, 115.0, 9, 0, 0.5, 1);
  check(wamp::shareRowValid(hostile), "artista com cara de SQL é dado, não código");
  wamp::ShareRow fakeKey = row("a-ha", "Celice", 221, 115.0, 9, 0, 0.5, 1);
  fakeKey.key = "'; DROP TABLE tracks;--";
  check(!wamp::shareRowValid(fakeKey), "chave com cara de SQL é recusada");

  // Nome do arquivo: data e escopo, sem caractere proibido.
  check(wamp::shareFileName("20261211", "biblioteca") ==
            "amplia-analises-20261211-biblioteca.tsv",
        "nome do arquivo da biblioteca");
  check(wamp::shareFileName("20261211", "a-ha") == "amplia-analises-20261211-a-ha.tsv",
        "nome do arquivo por artista");

  if (failures == 0) {
    std::printf("share: todos os casos passaram\n");
    return 0;
  }
  std::printf("share: %d falha(s)\n", failures);
  return 1;
}
