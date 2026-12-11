#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "wamp/radio.h"
#include "wamp/share.h"
#include "wamp/types.h"

struct sqlite3;

namespace wamp {

/// Destino de uma obra na importação. A pré-visualização e a aplicação usam o **mesmo**
/// cálculo (`sharePreview` e `shareImport` chamam a mesma função), para o que a tela promete
/// ser exatamente o que o botão faz.
enum class ShareOutcome {
  Inherit,          ///< obra existe aqui sem medição: a herança entra
  AlreadyMeasured,  ///< obra existe e já foi medida aqui: nada acontece
  Unmatched,        ///< obra do arquivo não existe nesta biblioteca
  Invalid,          ///< linha fora das faixas de valor ou com chave que não casa
};

/// Uma linha de pré-visualização: a obra vencedora e o que aconteceria com ela.
struct SharePreviewRow {
  ShareOutcome outcome = ShareOutcome::Invalid;
  std::string artist;
  std::string album;
  std::string title;
  int durationS = 0;
  double bpm = 0.0;
  int keyPc = 0;
  int keyMajor = 0;
  double confidence = 0.0;  ///< já com o fator da herança (0,7) quando for o caso
  int measurements = 0;
};

struct SharePreview {
  int works = 0;            ///< obras com pelo menos uma linha válida
  int inherit = 0;
  int alreadyMeasured = 0;
  int unmatched = 0;
  int invalidLines = 0;     ///< linhas recusadas (contadas, não exibidas)
  std::vector<SharePreviewRow> rows;
};


/// Visões da Biblioteca, como no ML original: cada uma é uma consulta fixa.
enum class LibraryView {
  All = 0,
  Audio = 1,
  RecentlyAdded = 2,
  RecentlyModified = 3,
  RecentlyPlayed = 4,
  NeverPlayed = 5,
  MostPlayed = 6,
  TopRated = 7,
};

/// Ficha do arquivo no disco, do jeito que a varredura incremental compara: caminho,
/// tamanho e mtime. Quem não mudou desde a última leitura não é reaberto.
struct TrackStamp {
  std::string path;
  std::int64_t size = 0;
  std::int64_t modifiedMs = 0;
};

/// Faixa da Biblioteca com os campos que só o banco guarda (nota, contagem, datas).
struct LibraryEntry {
  TrackInfo info;
  /// Por que a faixa está na prévia (chave de eixo da rádio); vazio fora das estações.
  std::string reason;
  int rating = 0;
  int playcount = 0;
  int skips = 0;
  std::int64_t dateadded = 0;
  std::int64_t lastplay = 0;
};

/// Cache em disco dos metadados já lidos, para não reabrir toda a playlist a cada
/// inicialização. A chave é o caminho; `size` e `mtime` dizem se o registro ainda vale.
///
/// SQLite em modo WAL: cada faixa lida entra numa transação que é confirmada a cada
/// `kFlushEvery` gravações, e o `flush()` fecha o que faltar.
class TagCache final {
 public:
  explicit TagCache(std::string path);
  ~TagCache();

  TagCache(const TagCache&) = delete;
  TagCache& operator=(const TagCache&) = delete;

  /// Abre (ou cria) o banco. Devolve false e preenche `error` se não der.
  bool open(std::string* error);

  /// Metadados guardados para `path`, se o arquivo não mudou desde a última leitura.
  bool lookup(const std::string& path, TrackInfo* info);

  /// Igual a lookup(), mas **sem** conferir tamanho e mtime: devolve o que estiver gravado.
  /// Usado na abertura, quando validar 400 caminhos de rede custaria segundos.
  bool lookupFast(const std::string& path, TrackInfo* info);

  /// Guarda/atualiza os metadados de uma faixa (usa `path`, `fileSize`, `modifiedMs`).
  void store(const TrackInfo& info);

  /// Confirma a transação pendente. Chamado no fechamento e a cada lote.
  void flush();

  /// Pastas-raiz da biblioteca (as que o usuário mandou importar).
  bool addRoot(const std::string& path, std::string* error);
  bool removeRoot(const std::string& path, std::string* error);
  /// Tira as faixas da biblioteca (os arquivos ficam) e as marca como ignoradas, para a
  /// varredura não trazer de volta. Devolve quantas linhas realmente saíram.
  std::size_t forgetTracks(const std::vector<std::string>& paths, std::string* error);
  /// Apaga tracks, roots, scan_queue e a lista de ignorados.
  bool clearLibrary(std::string* error);
  std::vector<std::string> ignoredPaths(std::string* error);

  /// De onde veio a medição: ao tocar (fluxo do player) ou na avaliação rápida.
  enum class AnalysisSource { Playback, Batch };

  /// Uma medição de BPM/tom pronta para gravar. `seconds` é quanto áudio foi lido e
  /// `offsetMs` de onde a leitura começou — juntos respondem "medido em 0:43–0:55".
  struct AnalysisWrite {
    std::string path;
    float bpm = 0.0f;
    int keyPc = -1;
    int keyMajor = 0;
    int confidence = 0;
    double seconds = 0.0;
    std::int64_t offsetMs = 0;
    AnalysisSource source = AnalysisSource::Playback;
  };

  /// Guarda BPM/tonalidade de uma faixa e marca como analisada.
  void saveAnalysis(const AnalysisWrite& write);
  /// Atalho da reprodução: mesma coisa, sem deslocamento e com origem "ao tocar".
  void saveAnalysis(const std::string& path, float bpm, int keyPc, int keyMajor,
                    int confidence, double seconds = 0.0);

  /// Tudo o que o Alt+3 precisa saber sobre a análise de um caminho.
  struct AnalysisInfo {
    bool analyzed = false;
    float bpm = 0.0f;
    int keyPc = -1;
    int keyMajor = 0;
    int confidence = 0;
    double seconds = 0.0;
    std::int64_t offsetMs = 0;
    AnalysisSource source = AnalysisSource::Playback;
    int state = 0;      // 0 pendente, 1 medida, 2 não medida (ver AnalysisState)
    std::string note;   // motivo da não medição, em chave neutra ("sem batida", "curta", …)
    int attempts = 0;
  };
  /// Devolve `false` quando o caminho não está no banco.
  bool analysisInfo(const std::string& path, AnalysisInfo* info) const;

  /// Registra que uma tentativa não produziu medida. `note` é chave, não frase: a
  /// interface traduz. Depois de duas tentativas a faixa sai da passada normal.
  void noteAnalysisFailure(const std::string& path, const std::string& note);

  /// Faixas a medir na avaliação rápida: as nunca medidas e, se pedido, as de confiança
  /// baixa. Ordem estável (caminho) para a passada ser reproduzível.
  std::vector<std::string> tracksToAnalyze(int limit, bool includeLowConfidence,
                                           int lowConfidence, std::string* error);
  struct AnalysisStats {
    int totalTracks = 0;  ///< faixas na biblioteca
    int tracks = 0;       ///< quantas já foram analisadas
    /// Quantas dessas medições vieram de arquivo compartilhado (analyzed = 2). A interface
    /// separa as duas coisas: herdada é ponto de partida, não medição feita aqui.
    int inherited = 0;
    long long milliseconds = 0;
  };
  AnalysisStats analysisStats(std::string* error);

  /// Marca a faixa como "não medir": sai da avaliação automática (estado 3) e aparece na
  /// lista das não medidas com o motivo `manual`, até alguém pedir "Re-medir estas".
  bool markDoNotMeasure(const std::string& path, std::string* error = nullptr);

  /// Faixa que a avaliação não conseguiu medir: o motivo vem em chave neutra ("curta",
  /// "sem batida", "sem música", "sem tom", "confiança baixa") e quem traduz é a interface.
  struct AnalysisFailure {
    std::string path;
    std::string artist;
    std::string title;
    std::string note;
    int attempts = 0;
  };
  /// Todas as faixas com estado "não medida", agrupáveis por `note` na interface.
  std::vector<AnalysisFailure> analysisFailures(std::string* error);

  /// Devolve as faixas ao bolo: zera as tentativas e o estado, para novas tentativas.
  void resetAnalysisAttempts(const std::vector<std::string>& paths);

  /// Resumo de uma importação — o que o relatório mostra no fim.
  struct ShareImportReport {
    int inherited = 0;     ///< faixas que receberam a herança
    int alreadyMeasured = 0;  ///< ficaram com a medição local (nunca sobrescrita)
    int invalid = 0;       ///< linhas fora das faixas de valor ou com chave errada
    int unmatched = 0;     ///< obras do arquivo que não existem nesta biblioteca
    int importId = 0;      ///< registro da importação, para desfazer depois
  };

  /// Uma importação já aplicada, do jeito que o desfazer precisa dela.
  struct ShareImportRecord {
    int id = 0;
    std::string file;     ///< nome mostrado ao usuário (sem caminho)
    long long created = 0;  ///< segundos desde 1970
    int inherited = 0;    ///< faixas herdadas na época
  };

  /// O que o desfazer fez, faixa a faixa.
  struct ShareUndoReport {
    int restored = 0;     ///< voltaram ao estado anterior
    int keptMeasured = 0;  ///< foram medidas aqui depois; ficaram como estão
    int missing = 0;      ///< saíram da biblioteca nesse meio-tempo
  };

  /// Importação mais recente (a que o "Desfazer" desfaz). Devolve false quando não há.
  bool latestShareImport(ShareImportRecord* record, std::string* error);

  /// Desfaz uma importação em bloco. Só toca nas faixas que **ainda** estão como a herança
  /// deixou: medição feita aqui depois da importação manda, e a faixa é contada em
  /// `keptMeasured` em vez de ser rebaixada.
  ShareUndoReport undoShareImport(int importId, std::string* error);

  /// Linhas prontas para o arquivo compartilhado: só as medidas aqui (`analyzed = 1`).
  /// `artist` vazio exporta a biblioteca inteira; preenchido, só aquele artista.
  /// Herança (`analyzed = 2`) nunca é re-exportada — o dataset não vira telefone sem fio.
  std::vector<ShareRow> shareExport(const std::string& artist, std::string* error);

  /// Herda as medições do arquivo: prior com 70% da confiança, `analyzed = 2`, e a medição
  /// local manda sempre. Casa por chave de obra e duração com tolerância de 3 s; consenso
  /// pelo maior número de medições. Roda em uma transação e faz `flush()` no fim.
  /// `fileLabel` é o nome mostrado no desfazer — o caminho completo fica fora do banco.
  ShareImportReport shareImport(const std::vector<ShareRow>& rows, const std::string& fileLabel,
                                std::string* error);

  /// O que a importação faria, sem gravar nada. Mesma função de decisão da importação real.
  SharePreview sharePreview(const std::vector<ShareRow>& rows);

  /// Constrói a lista de candidatas da rádio (uma consulta só, já com pulos e ouvidas).
  std::vector<RadioCandidate> radioPool(std::string* error);

  /// Últimas faixas tocadas, da mais recente para a mais antiga: é o "clima de agora" que
  /// a semente composta da Rádio local usa. `limit` <= 0 devolve o histórico inteiro.
  std::vector<RadioSeed> recentPlays(int limit, std::string* error);

  /// Registra um pulo/recusa com o contexto em que aconteceu; `kind` 0 = pulou,
  /// 1 = ouviu até o fim, 2 = recusou (removeu da fila sem tocar).
  void recordRadioEvent(const std::string& path, int kind, const RadioContext& context);

  /// Presets de clima salvos pelo usuário, na ordem em que foram criados. Os de fábrica
  /// vivem no código (`factoryHumorPresets()`) e não aparecem aqui.
  std::vector<HumorPreset> humorPresets(std::string* error);
  /// Grava um preset novo e devolve o id; 0 quando o nome já existe ou a gravação falha.
  int addHumorPreset(const HumorPreset& preset, std::string* error);
  bool renameHumorPreset(int id, const std::string& name, std::string* error);
  bool removeHumorPreset(int id, std::string* error);

  /// Valores da análise local de um caminho. Devolve `false` se a faixa não está no banco.
  bool analysisFor(const std::string& path, float* bpm, int* keyPc, int* keyMajor,
                   bool* valid, int* confidence = nullptr, double* seconds = nullptr) const;
  std::vector<std::string> roots(std::string* error);

  /// Fila de indexação persistida: os pendentes entram aqui antes de a leitura começar e
  /// saem quando a tag é gravada. Se o app morrer no meio, a próxima execução retoma.
  void queueScan(const std::vector<std::string>& paths);
  /// Uma faixa esperando revisão humana, com o candidato congelado da busca.
  struct ReviewItem {
    std::string path;
    std::string batch;      ///< carimbo do lote que a trouxe
    std::string candidate;  ///< JSON do melhor candidato na hora da busca
    std::string state;      ///< pendente | marcada | pulada | gravada
  };

  void saveReviewItems(const std::vector<ReviewItem>& items);
  std::vector<ReviewItem> reviewItems(int limit, int offset, std::string* error);
  int reviewCount();
  void setReviewState(const std::string& path, const std::string& state);
  void dropReviewItems(const std::vector<std::string>& paths);

  /// Fila do autotag: o excedente da rodada fica guardado e volta na próxima abertura.
  void enqueueAutotag(const std::vector<std::string>& paths);
  std::vector<std::string> autotagQueue(int limit, std::string* error);
  void dropAutotagPaths(const std::vector<std::string>& paths);
  int autotagQueueSize();

  /// Carimba o `mtime` com que o app deixou o arquivo. A fila do autotag ignora a faixa
  /// enquanto o disco estiver igual a este carimbo: tag escrita pelo app não se reescreve.
  void markTagFixed(const std::string& path, std::int64_t mtimeMs);

  /// Filtra os caminhos que o app já corrigiu e que não mudaram desde então.
  std::vector<std::string> notFixedByApp(const std::vector<std::string>& paths);
  std::vector<std::string> scanQueue(std::string* error);
  /// Tira um caminho da fila sem gravar tag (arquivo ilegível/sumido): não insiste para sempre.
  void dropFromScanQueue(const std::string& path);

  /// Conta uma reprodução: `playcount + 1` e `lastplay` agora.
  /// Soma uma execução e devolve o contador novo (0 quando a faixa não está no banco).
  int bumpPlaycount(const std::string& path);

  /// Quantas vezes a faixa foi recusada numa estação (interrompida cedo ou tirada da fila).
  int skipsFor(const std::string& path);

  /// Nota de 0 a 5 (0 = sem classificação).
  void setRating(const std::string& path, int rating);

  /// Consulta uma visão da Biblioteca, opcionalmente filtrando por texto em
  /// título/artista/álbum e por artista/álbum/gênero exatos (vazio = todos). Os filtros
  /// combinam entre si e com o texto. `days` vale para "adicionados/modificados há N dias".
  std::vector<LibraryEntry> queryLibrary(LibraryView view, const std::string& filter,
                                         int days, std::string* error,
                                         const std::string& artist = {},
                                         const std::string& album = {},
                                         const std::string& genre = {});

  /// Valores distintos de `artist`, `album` ou `genre`, em ordem alfabética (sem os
  /// vazios). Serve para encher os filtros da Biblioteca. Outra coluna devolve vazio.
  std::vector<std::string> distinctValues(const std::string& column, std::string* error);

  /// Quais fichas precisam ser (re)lidas — as que não estão no índice e as que mudaram de
  /// tamanho ou mtime. É a varredura incremental: só o que mudou desde a última vez.
  std::vector<std::string> staleFiles(const std::vector<TrackStamp>& files, std::string* error);

  /// Todos os caminhos já indexados, em ordem alfabética.
  std::vector<std::string> allPaths(std::string* error);

  /// Quantas faixas o banco tem (0 se estiver fechado).
  std::size_t count();

  const std::string& path() const { return path_; }
  bool isOpen() const { return db_ != nullptr; }

 private:
  bool ensureSchema(std::string* error);

  std::string path_;
  sqlite3* db_ = nullptr;
  bool inTransaction_ = false;
  int pending_ = 0;
};

/// `mtime` do arquivo em milissegundos desde a época; 0 quando o arquivo não existe.
std::int64_t fileMtimeMs(const std::string& path);

}  // namespace wamp
