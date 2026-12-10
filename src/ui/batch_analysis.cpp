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

class AnalysisJob final : public QRunnable {
 public:
  AnalysisJob(BatchAnalysis* owner, std::string path, BatchPlan plan,
              std::shared_ptr<std::atomic<bool>> cancelled)
      : owner_(owner), path_(std::move(path)), plan_(plan), cancelled_(std::move(cancelled)) {}

  void run() override {
    if (cancelled_->load()) {
      finish(false, "cancelada");
      return;
    }
    auto decoder = wamp::makeFFmpegDecoder();
    std::string error;
    if (!decoder->open(path_, &error)) {
      finish(false, error.empty() ? "não abriu" : error);
      return;
    }
    const std::int64_t duration = decoder->durationMs();
    const auto offsets = analysisOffsets(duration, plan_.windowSeconds, plan_.attempts);
    if (qEnvironmentVariableIsSet("AMPLIA_BATCH_ANALYSIS_LOG")) {
      qInfo("amplia: avaliação %s dur=%lld janelas=%zu", path_.c_str(),
            static_cast<long long>(duration), offsets.size());
    }
    if (offsets.empty()) {
      finish(false, "curta demais");
      return;
    }

    // Uma janela por vez, com o analisador zerado: cada trecho dá uma estimativa
    // independente, e fica a de maior confiança.
    wamp::TrackAnalysis best;
    std::int64_t bestOffset = 0;
    for (const std::int64_t offset : offsets) {
      if (cancelled_->load()) break;
      if (!decoder->seek(offset)) continue;
      wamp::TrackAnalyzer analyzer;
      analyzer.setSampleRate(kSampleRate);
      // O analisador nasce com os anéis vazios: quem usa precisa chamar reset(), que é o
      // que aloca envelope, anel do croma e histograma. Sem isso o push estoura.
      analyzer.reset();
      std::vector<float> buffer(static_cast<std::size_t>(kBufferFrames) * 2);
      const int need = plan_.windowSeconds * kSampleRate;
      int got = 0;
      while (got < need && !cancelled_->load()) {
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
            path_.c_str(), best.valid ? 1 : 0, best.bpm, best.confidence, best.seconds,
            static_cast<long long>(bestOffset));
    }
    if (!best.valid || best.bpm < 40.0f || best.bpm > 300.0f || best.keyPitchClass < 0 ||
        best.confidence < plan_.floorConfidence) {
      finish(false, best.valid ? "confiança baixa" : "sem música");
      return;
    }
    finish(true, {}, best.bpm, best.keyPitchClass, best.keyMajor,
           static_cast<int>(best.confidence), best.seconds, bestOffset);
  }

 private:
  void finish(bool ok, const std::string& why, float bpm = 0.0f, int keyPc = -1,
              int keyMajor = 0, int confidence = 0, double seconds = 0.0,
              std::int64_t offsetMs = 0) {
    BatchAnalysis* owner = owner_;
    const std::string path = path_;
    QMetaObject::invokeMethod(
        owner,
        [owner, path, ok, why, bpm, keyPc, keyMajor, confidence, seconds, offsetMs] {
          owner->store(path, ok, why, bpm, keyPc, keyMajor, confidence, seconds, offsetMs);
        },
        Qt::QueuedConnection);
  }

  BatchAnalysis* owner_ = nullptr;
  std::string path_;
  BatchPlan plan_;
  std::shared_ptr<std::atomic<bool>> cancelled_;
};

BatchAnalysis::BatchAnalysis(wamp::TagCache* cache, QObject* parent)
    : QObject(parent), cache_(cache) {}

BatchAnalysis::~BatchAnalysis() = default;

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
  cancelled_ = std::make_shared<std::atomic<bool>>(false);
  pending_ = std::make_shared<std::atomic<int>>(total_);

  pool_ = new QThreadPool(this);
  pool_->setMaxThreadCount(std::max(1, plan.threads));
  for (const std::string& path : list) {
    pool_->start(new AnalysisJob(this, path, plan, cancelled_));
  }
}

void BatchAnalysis::stop() {
  if (cancelled_) cancelled_->store(true);
  // As tarefas que ainda não começaram não precisam rodar: com o sinal ligado elas só
  // sairiam na primeira checagem. Descartar a fila deixa o Parar imediato e não mantém
  // milhares de runnables alocados.
  if (pool_ != nullptr) pool_->clear();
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
  } else if (why == "cancelada" || why == "confiança baixa") {
    // "Confiança baixa" é resultado, não erro: a faixa foi lida e não passou do piso.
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
  if (pending_) {
    if (pending_->fetch_sub(1) <= 1) {
      cache_->flush();
      running_ = false;
      emit finished(measured_, skipped_, failed_);
    }
  }
}

}  // namespace wamp::ui
