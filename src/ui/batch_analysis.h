// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wamp {
class TagCache;
}

class QThreadPool;

namespace wamp::ui {

/// Como a passada roda. Uma faixa por vez, sempre: é o modo que o autor escolheu por
/// estabilidade, depois de medir que o paralelismo não pagava em uso real.
struct BatchPlan {
  bool includeLowConfidence = false;
  int windowSeconds = 20;  // 12 s não dava janelas: o analisador precisa de ~11 s só de aquecimento
  int attempts = 3;
  int floorConfidence = 40;
  int stopConfidence = 60;
};

/// Avaliação rápida da biblioteca: decodifica cada faixa **fora** do player (sem tocar,
/// sem mutar, sem scrobbling, sem mexer na playlist), mede BPM/tom e grava no banco.
///
/// A decodificação e o cálculo rodam no `QThreadPool`; a gravação volta para a thread da
/// interface, uma a uma, porque o `TagCache` é usado pela janela principal.
class BatchAnalysis final : public QObject {
  Q_OBJECT
 public:
  explicit BatchAnalysis(wamp::TagCache* cache, QObject* parent = nullptr);
  ~BatchAnalysis() override;

  /// `paths` vazio = todas as faixas que a consulta devolver (ver `tracksToAnalyze`).
  void start(const BatchPlan& plan, const std::vector<std::string>& paths);
  /// Pede parada: as faixas em voo terminam, as da fila não começam.
  void stop();
  bool running() const { return running_; }

  int total() const { return total_; }
  int measured() const { return measured_; }
  int skipped() const { return skipped_; }
  int failed() const { return failed_; }

 signals:
  /// Emitido a cada faixa concluída (medida, pulada ou não deu).
  void progress(int done, int total, const QString& path, int measured, int skipped, int failed);
  void finished(int measured, int skipped, int failed);
  /// Motivo de uma faixa não medida ("sem batida", "curta", …), para o resumo do fim.
  void skipNoted(const QString& note);

 public:
  /// Chamado pelas tarefas na thread da interface (uma faixa por vez).
  void store(const std::string& path, bool ok, const std::string& why, float bpm, int keyPc,
             int keyMajor, int confidence, double seconds, std::int64_t offsetMs);

  /// Chamado pelo último trabalhador quando a fila acaba (UI thread).
  void finishRun();

 private:
  wamp::TagCache* cache_ = nullptr;
  QThreadPool* pool_ = nullptr;
  std::shared_ptr<struct BatchQueue> queue_;
  bool running_ = false;
  int total_ = 0;
  int done_ = 0;
  int measured_ = 0;
  int skipped_ = 0;
  int failed_ = 0;
};

}  // namespace wamp::ui
