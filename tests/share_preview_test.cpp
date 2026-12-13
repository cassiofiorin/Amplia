// A pré-visualização precisa dizer exatamente o que a importação faria — é o consentimento.
// Se as duas contas divergirem, a tela mente sobre o que o botão grava.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "wamp/tag_cache.h"
#include "wamp/work_key.h"

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
  std::printf("%s %s\n", condition ? "ok  " : "FALHA", what);
  if (!condition) ++failures;
}

wamp::ShareRow makeRow(const std::string& artist, const std::string& album,
                       const std::string& title, int durationS, double bpm) {
  wamp::ShareRow row;
  row.artist = artist;
  row.album = album;
  row.title = title;
  row.durationS = durationS;
  row.bpm = bpm;
  row.keyPc = 4;
  row.keyMajor = 1;
  row.confidence = 0.5;
  row.measurements = 1;
  row.key = wamp::workKey(artist, album, title);
  return row;
}

}  // namespace

int main() {
  const fs::path db = fs::temp_directory_path() / "amplia-share-preview-test.db";
  const fs::path audioA = fs::temp_directory_path() / "amplia-share-preview-a.mp3";
  const fs::path audioB = fs::temp_directory_path() / "amplia-share-preview-b.mp3";
  std::error_code ec;
  fs::remove(db, ec);
  { std::ofstream(audioA) << "a"; }
  { std::ofstream(audioB) << "bb"; }

  {
    wamp::TagCache cache(db.string());
  std::string error;
  if (!cache.open(&error)) {
    std::printf("FALHA ao abrir o banco: %s\n", error.c_str());
    return 1;
  }

  wamp::TrackInfo info;
  info.path = audioA.string();
  info.fileSize = static_cast<std::int64_t>(fs::file_size(audioA));
  info.modifiedMs = wamp::fileMtimeMs(audioA.string());
  info.artist = "ABBA";
  info.album = "Ring Ring (Deluxe Edition, 2013)";
  info.title = "I Am Just A Girl";
  info.durationMs = 183565;
  cache.store(info);

  info.path = audioB.string();
  info.fileSize = static_cast<std::int64_t>(fs::file_size(audioB));
  info.modifiedMs = wamp::fileMtimeMs(audioB.string());
  info.title = "Valkommen Till Varlden";
  info.durationMs = 199683;
  cache.store(info);
  cache.flush();

  // A está medida aqui; B existe sem medição; o trabalho do "Mamma Mia" não existe.
  cache.saveAnalysis(audioA.string(), 128.0f, 4, 1, 50);

  std::vector<wamp::ShareRow> rows;
  rows.push_back(makeRow("ABBA", "Ring Ring (Deluxe Edition, 2013)", "I Am Just A Girl", 183, 120.0));
  rows.push_back(makeRow("ABBA", "Ring Ring (Deluxe Edition, 2013)", "Valkommen Till Varlden", 200, 128.0));
  rows.push_back(makeRow("ABBA", "Mamma Mia (Deluxe Edition)", "Mamma Mia", 217, 100.0));

  const wamp::SharePreview preview = cache.sharePreview(rows);
  check(preview.works == 3, "três obras no arquivo");
  check(preview.inherit == 1, "uma obra seria herdada");
  check(preview.alreadyMeasured == 1, "uma obra já está medida aqui");
  check(preview.unmatched == 1, "uma obra não existe nesta biblioteca");
  check(preview.invalidLines == 0, "nenhuma linha recusada");
  check(preview.rows.size() == 3, "a lista mostra uma linha por obra");

  const auto report = cache.shareImport(rows, "teste.tsv", nullptr);
  check(report.inherited == 1, "a importação herda exatamente o que a prévia prometeu");
  check(report.alreadyMeasured == 1, "e conta a já medida do mesmo jeito");
  check(report.unmatched == 1, "e a ausente do mesmo jeito");

  float bpm = 0.0f;
  int keyPc = -1;
  int keyMajor = 0;
  bool valid = false;
  int confidence = 0;
  check(cache.analysisFor(audioB.string(), &bpm, &keyPc, &keyMajor, &valid, &confidence),
        "a faixa herdada aparece no banco");
  check(valid, "a faixa herdada está marcada como medida");
  check(bpm > 127.9f && bpm < 128.1f, "BPM herdado é o do arquivo");
  check(confidence == 35, "confiança herdada entra com 70% do valor do arquivo");

  const wamp::SharePreview again = cache.sharePreview(rows);
  check(again.inherit == 0, "reimportar o mesmo arquivo não herda de novo");
  check(again.alreadyMeasured == 2, "as duas obras passam a contar como já medidas");

  // Desfazer: a importação guardou o estado anterior, e o desfazer devolve a faixa a ele.
  wamp::TagCache::ShareImportRecord record;
  check(cache.latestShareImport(&record, nullptr), "a importação ficou registrada");
  check(record.inherited == 1, "o registro conta a faixa herdada");
  check(record.file == "teste.tsv", "o registro guarda o nome do arquivo");
  const auto undone = cache.undoShareImport(record.id, nullptr);
  check(undone.restored == 1, "o desfazer devolve a faixa herdada");
  check(undone.keptMeasured == 0, "nada a preservar nesta importação");

  bpm = 1.0f;
  keyPc = 5;
  keyMajor = 1;
  valid = true;
  confidence = 99;
  const bool hasAfterUndo = cache.analysisFor(audioB.string(), &bpm, &keyPc, &keyMajor, &valid,
                                              &confidence);
  check(hasAfterUndo, "a faixa continua na biblioteca");
  check(!valid, "a faixa volta a não ter medição");
  check(bpm == 0.0f && keyPc == -1 && keyMajor == 0 && confidence == 0,
        "BPM, tom e confiança voltam a zero");

  wamp::TagCache::ShareImportRecord gone;
  check(!cache.latestShareImport(&gone, nullptr), "não sobra importação para desfazer");
  check(cache.undoShareImport(record.id, nullptr).restored == 0,
        "desfazer de novo não restaura nada");
  }

  fs::remove(db, ec);
  fs::remove(audioA, ec);
  fs::remove(audioB, ec);
  std::printf(failures == 0 ? "share preview: todos os casos passaram\n"
                            : "share preview: %d falha(s)\n",
              failures);
  return failures == 0 ? 0 : 1;
}
