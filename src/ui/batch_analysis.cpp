// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#include "batch_analysis.h"

#include <QDebug>
#include <QMetaObject>
#include <QRunnable>
#include <QString>
#include <QThreadPool>

#include <algorithm>
#include <cmath>

#include "wamp/analysis_plan.h"
#include "wamp/decoder.h"
#include "wamp/tag_cache.h"
#include "wamp/track_analysis.h"

namespace wamp::ui {
namespace {

constexpr int kSampleRate = 48000;
constexpr int kBufferFrames = 2048;

}  // namespace

/// O que os trabalhadores dividem: a lista, o índice do próximo item e o pedido de parada.
/// Um punhado de trabalhadores (no máximo quatro) puxa faixas desta fila, em vez de existir
/// um runnable por faixa — assim o Parar é imediato e a rodada sempre termina avisando a
/// janela, mesmo no meio (era o defeito de a fila ser descartada sem contagem).
struct BatchQueue {
  std::vector<std::string> paths;
  std::atomic<std::size_t> next{0};
  std::atomic<bool> cancelled{false};
  std::atomic<int> workers{0};
};

class WorkerJob final : public QRunnable {
 public:
  WorkerJob(BatchAnalysis* owner, std::shared_ptr<BatchQueue> queue, BatchPlan plan)
      : owner_(owner), queue_(std::move(queue)), plan_(plan) {}

  void run() override {
    for (;;) {
      if (queue_->cancelled.load()) break;
      const std::size_t index = queue_->next.fetch_add(1);
      if (index >= queue_->paths.size()) break;
      analyze(queue_->paths[index]);
    }
    // O último a sair avisa a janela. Todas as gravações desta rodada já foram postadas
    // para a thread da interface antes daqui, então o aviso chega depois delas.
    // `finishRun` mexe no cache e emite sinais: precisa voltar para a thread da interface.
    if (queue_->workers.fetch_sub(1) == 1) {
      QMetaObject::invokeMethod(owner_, &BatchAnalysis::finishRun, Qt::QueuedConnection);
    }
  }

 private:
  void analyze(const std::string& path) {
    if (queue_->cancelled.load()) {
      finish(path, false, "cancelada");
      return;
    }
    auto decoder = wamp::makeFFmpegDecoder();
    std::string error;
    if (!decoder->open(path, &error)) {
      finish(path, false, error.empty() ? "não abriu" : error);
      return;
    }
    const std::int64_t duration = decoder->durationMs();
    const auto offsets = analysisOffsets(duration, plan_.windowSeconds, plan_.attempts);
    if (qEnvironmentVariableIsSet("AMPLIA_BATCH_ANALYSIS_LOG")) {
      qInfo("amplia: avaliação %s dur=%lld janelas=%zu", path.c_str(),
            static_cast<long long>(duration), offsets.size());
    }
    if (offsets.empty()) {
      finish(path, false, "curta demais");
      return;
    }

    // Uma janela por vez, com o analisador zerado: cada trecho dá uma estimativa
    // independente, e fica a de maior confiança.
    wamp::TrackAnalysis best;
    std::int64_t bestOffset = 0;
    for (const std::int64_t offset : offsets) {
      if (queue_->cancelled.load()) break;
      if (!decoder->seek(offset)) continue;
      wamp::TrackAnalyzer analyzer;
      analyzer.setSampleRate(kSampleRate);
      // O analisador nasce com os anéis vazios: quem usa precisa chamar reset(), que é o
      // que aloca envelope, anel do croma e histograma. Sem isso o push estoura.
      analyzer.reset();
      std::vector<float> buffer(static_cast<std::size_t>(kBufferFrames) * 2);
      const int need = plan_.windowSeconds * kSampleRate;
      int got = 0;
      while (got < need && !queue_->cancelled.load()) {
        const int frames = decoder->read(buffer.data(), kBufferFrames);
        if (frames <= 0) break;
        analyzer.push(buffer.data(), frames, 2);
        got += frames;
      }
      if (got < need) continue;
      const wamp::TrackAnalysis result = analyzer.result();
      if (!result.valid) continue;
      if (!best.valid || result.confidence > best.confidence) {
        best = result;
        bestOffset = offset;
      }
      if (best.confidence >= plan_.stopConfidence) break;
    }

    if (qEnvironmentVariableIsSet("AMPLIA_BATCH_ANALYSIS_LOG")) {
      qInfo("amplia: avaliação %s -> valid=%d bpm=%.1f conf=%.0f s=%.1f offset=%lld",
            path.c_str(), best.valid ? 1 : 0, best.bpm, best.confidence, best.seconds,
            static_cast<long long>(bestOffset));
    }
    if (!best.valid || best.bpm < 40.0f || best.bpm > 300.0f || best.keyPitchClass < 0 ||
        best.confidence < plan_.floorConfidence) {
      finish(path, false, best.valid ? "confiança baixa" : "não mediu");
      return;
    }
    finish(path, true, {}, best.bpm, best.keyPitchClass, best.keyMajor,
           static_cast<int>(best.confidence), best.seconds, bestOffset);
  }

 private:
  void finish(const std::string& path, bool ok, const std::string& why, float bpm = 0.0f,
              int keyPc = -1, int keyMajor = 0, int confidence = 0, double seconds = 0.0,
              std::int64_t offsetMs = 0) {
    BatchAnalysis* owner = owner_;
    QMetaObject::invokeMethod(
        owner,
        [owner, path, ok, why, bpm, keyPc, keyMajor, confidence, seconds, offsetMs] {
          owner->store(path, ok, why, bpm, keyPc, keyMajor, confidence, seconds, offsetMs);
        },
        Qt::QueuedConnection);
  }

  BatchAnalysis* owner_ = nullptr;
  std::shared_ptr<BatchQueue> queue_;
  BatchPlan plan_;
};

BatchAnalysis::BatchAnalysis(wamp::TagCache* cache, QObject* parent)
    : QObject(parent), cache_(cache) {}

BatchAnalysis::~BatchAnalysis() {
  // Fechar o app com a passada rodando não pode esperar a biblioteca inteira: o
  // `QThreadPool` destrói a thread esperando a tarefa atual, e a tarefa é um laço que só
  // termina quando a fila acaba. Parar antes é o que devolve o controle na hora.
  if (queue_) queue_->cancelled.store(true);
  if (pool_ != nullptr) {
    pool_->clear();
    pool_->waitForDone(5000);  // no máximo a faixa que já estava sendo decodificada
  }
}

void BatchAnalysis::start(const BatchPlan& plan, const std::vector<std::string>& paths) {
  if (running_ || cache_ == nullptr) return;
  std::vector<std::string> list = paths;
  if (list.empty()) {
    std::string error;
    list = cache_->tracksToAnalyze(0, plan.includeLowConfidence, plan.floorConfidence, &error);
  }
  if (list.empty()) {
    emit finished(0, 0, 0);
    return;
  }
  running_ = true;
  total_ = static_cast<int>(list.size());
  done_ = measured_ = skipped_ = failed_ = 0;
  queue_ = std::make_shared<BatchQueue>();
  queue_->paths = std::move(list);
  queue_->workers = 1;  // uma faixa por vez, sempre

  pool_ = new QThreadPool(this);
  pool_->setMaxThreadCount(1);
  pool_->start(new WorkerJob(this, queue_, plan));
}

void BatchAnalysis::finishRun() {
  if (!running_) return;
  cache_->flush();
  running_ = false;
  emit finished(measured_, skipped_, failed_);
}

void BatchAnalysis::stop() {
  // Só o sinal: cada trabalhador sai na próxima checagem (antes de abrir o arquivo), o
  // último avisa a janela — é isso que devolve o botão Começar depois de um Parar.
  if (queue_) queue_->cancelled.store(true);
}

void BatchAnalysis::store(const std::string& path, bool ok, const std::string& why, float bpm,
                          int keyPc, int keyMajor, int confidence, double seconds,
                          std::int64_t offsetMs) {
  if (!running_) return;
  if (ok) {
    wamp::TagCache::AnalysisWrite write;
    write.path = path;
    write.bpm = bpm;
    write.keyPc = keyPc;
    write.keyMajor = keyMajor;
    write.confidence = confidence;
    write.seconds = seconds;
    write.offsetMs = offsetMs;
    write.source = wamp::TagCache::AnalysisSource::Batch;
    cache_->saveAnalysis(write);
    ++measured_;
  } else if (why == "cancelada") {
    ++skipped_;
  } else if (why == "sem música" || why == "sem batida" || why == "sem tom" ||
             why == "confiança baixa" || why == "curta") {
    // Resultado, não erro: a faixa foi lida (ou é curta) e não passou do piso. O motivo
    // fica gravado para o Alt+3 poder dizer o porquê, e para a faixa não voltar em toda
    // passada.
    cache_->noteAnalysisFailure(path, why);
    emit skipNoted(QString::fromStdString(why));
    ++skipped_;
  } else {
    static std::atomic<int> logged{0};
    if (logged.fetch_add(1) < 12) {
      qInfo("amplia: avaliação não mediu %s: %s", path.c_str(), why.c_str());
    }
    ++failed_;
    // Freio: se nada deu certo em vinte tentativas, o problema é do ambiente ou do código,
    // não da biblioteca. Parar é melhor que varrer 7 mil faixas falhando — foi o que a
    // primeira passada fez.
    if (measured_ == 0 && failed_ >= 20) {
      stop();
      qInfo("amplia: avaliação parada — 20 falhas sem nenhuma medição");
    }
  }
  ++done_;
  emit progress(done_, total_, QString::fromStdString(path), measured_, skipped_, failed_);
}

}  // namespace wamp::ui
