// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#include "batch_analysis_dialog.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>
#include <thread>

#include "batch_analysis.h"
#include "translator.h"
#include "wamp/tag_cache.h"

namespace wamp::ui {

int batchThreads() {
  const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
  const int free = static_cast<int>(cores) - 2;  // dois núcleos ficam para o resto
  return std::clamp(free, 1, 8);
}

BatchAnalysisDialog::BatchAnalysisDialog(wamp::TagCache* cache, QWidget* parent)
    : QDialog(parent), cache_(cache) {
  setWindowTitle(tr("Avaliação rápida da biblioteca"));
  setModal(false);
  setMinimumWidth(560);

  auto* layout = new QVBoxLayout(this);
  layout->setSpacing(10);

  intro_ = new QLabel(this);
  intro_->setWordWrap(true);
  layout->addWidget(intro_);

  // Dois modos, nome que o autor escolheu: um para conviver com o uso, outro para quando a
  // máquina estiver livre. A diferença é só quantas threads decodificam.
  backgroundMode_ = new QRadioButton(tr("Modo segundo plano — 1 thread, pode usar o computador enquanto roda"), this);
  focusedMode_ = new QRadioButton(this);
  backgroundMode_->setChecked(true);
  layout->addWidget(backgroundMode_);
  layout->addWidget(focusedMode_);

  // Teto de 8 decodificadores, medido com o medidor do repo (200 faixas por rodada):
  // 1 thread ≈ 328 faixas/min, 4 ≈ 382, 8 ≈ 469, 10 ≈ 483. Acima de oito o ganho some e
  // sobra disputa de memória; oito é o ponto em que a passada dobra de velocidade sem
  // tirar o computador de quem está usando.
  const QString focused =
      tr("Modo focado — %1 faixas em paralelo, deixa 2 núcleos livres para o resto")
          .arg(batchThreads());
  focusedMode_->setText(focused);

  lowConfidence_ = new QCheckBox(tr("Re-medir também as faixas com confiança baixa"), this);
  lowConfidence_->setToolTip(
      tr("Sem esta opção a passada olha só o que nunca foi medido; com ela, repete as que "
         "ficaram abaixo do piso de confiança."));
  layout->addWidget(lowConfidence_);

  progress_ = new QProgressBar(this);
  progress_->setRange(0, 100);
  progress_->setValue(0);
  layout->addWidget(progress_);

  status_ = new QLabel(tr("Nada em execução."), this);
  status_->setWordWrap(true);
  layout->addWidget(status_);

  counters_ = new QLabel(this);
  counters_->setEnabled(false);
  layout->addWidget(counters_);

  auto* buttons = new QHBoxLayout();
  startButton_ = new QPushButton(tr("Começar"), this);
  stopButton_ = new QPushButton(tr("Parar"), this);
  stopButton_->setEnabled(false);
  closeButton_ = new QPushButton(tr("Fechar"), this);
  buttons->addWidget(startButton_);
  buttons->addWidget(stopButton_);
  buttons->addStretch(1);
  buttons->addWidget(closeButton_);
  layout->addLayout(buttons);

  run_ = new BatchAnalysis(cache_, this);

  connect(startButton_, &QPushButton::clicked, this, &BatchAnalysisDialog::start);
  connect(stopButton_, &QPushButton::clicked, this, &BatchAnalysisDialog::stop);
  connect(closeButton_, &QPushButton::clicked, this, &QDialog::accept);
  connect(run_, &BatchAnalysis::progress, this,
          [this](int done, int total, const QString& path, int measured, int skipped, int failed) {
            progress_->setMaximum(std::max(1, total));
            progress_->setValue(done);
            updateCounters(path, measured, skipped, failed);
          });
  connect(run_, &BatchAnalysis::finished, this, [this](int measured, int skipped, int failed) {
    if (!stopped_) progress_->setValue(progress_->maximum());
    if (stopped_) {
      status_->setText(tr("Parado: %1 medida(s), %2 não medida(s), %3 com erro. "
                          "Clique em Começar para continuar de onde parou.")
                           .arg(measured).arg(skipped).arg(failed));
    } else if (measured == 0 && failed > 0) {
      status_->setText(tr("Nenhuma faixa pôde ser medida (%1 erro(s)); nada foi alterado.")
                           .arg(failed));
    } else if (measured == 0 && skipped > 0) {
      status_->setText(tr("Nada passou do piso de confiança (%1 não medida(s)); nada foi alterado.")
                           .arg(skipped));
    } else {
      status_->setText(tr("Terminou: %1 medida(s), %2 não medida(s), %3 com erro.")
                           .arg(measured).arg(skipped).arg(failed));
    }
    startButton_->setEnabled(true);
    stopButton_->setEnabled(false);
    stopped_ = false;
    emit finished();
  });

  setPendingCount(cache_ ? static_cast<int>(cache_->tracksToAnalyze(0, false, 40, nullptr).size())
                         : 0);
}

BatchAnalysisDialog::~BatchAnalysisDialog() = default;

void BatchAnalysisDialog::setPendingCount(int count) {
  intro_->setText(
      tr("A avaliação lê 20 segundos de cada faixa direto do arquivo, sem tocar nenhum som, "
         "sem scrobbling e sem mexer na playlist. O resultado fica no banco do Amplia e é o "
         "que alimenta o BPM e o tom da Rádio local e do Humor."));
  status_->setText(count > 0 ? tr("%1 faixa(s) para avaliar.").arg(count)
                             : tr("Toda a biblioteca já foi medida."));
  counters_->setText(QString());
}

void BatchAnalysisDialog::start() {
  if (run_ == nullptr || run_->running()) return;
  BatchPlan plan;
  // 2 núcleos livres no focado, como pedido; segundo plano é uma thread só.
  const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
  plan.threads = focusedMode_->isChecked() ? batchThreads() : 1;
  plan.includeLowConfidence = lowConfidence_->isChecked();
  // A mesma régua que a reprodução usa (aba Análise das Preferências).
  QSettings settings(wamp::ui::settingsFileForTests(), QSettings::IniFormat);
  plan.floorConfidence = settings.value("analysis/minConfidence", 40).toInt();
  plan.stopConfidence = settings.value("analysis/stopConfidence", 60).toInt();
  plan.attempts = std::clamp(settings.value("analysis/attempts", 3).toInt(), 1, 6);

  // Gancho de teste: limitar a passada a n faixas e forçar o modo sem clique.
  const QString mode = qEnvironmentVariable("AMPLIA_BATCH_ANALYSIS_MODE");
  if (mode.compare(QStringLiteral("focado"), Qt::CaseInsensitive) == 0) plan.threads = batchThreads();
  const int limit = qEnvironmentVariableIntValue("AMPLIA_BATCH_ANALYSIS_LIMIT");
  std::vector<std::string> first;
  if (limit > 0 && cache_ != nullptr) {
    first = cache_->tracksToAnalyze(limit, plan.includeLowConfidence, plan.floorConfidence, nullptr);
  }

  progress_->setMaximum(1);
  progress_->setValue(0);
  rate_.start();
  stopped_ = false;
  startButton_->setEnabled(false);
  stopButton_->setEnabled(true);
  status_->setText(tr("Preparando a lista…"));
  run_->start(plan, first);
}

void BatchAnalysisDialog::stop() {
  stopped_ = true;
  if (run_ != nullptr) run_->stop();
  status_->setText(tr("Parando depois da faixa atual…"));
  stopButton_->setEnabled(false);
}

void BatchAnalysisDialog::updateCounters(const QString& path, int measured, int skipped,
                                         int failed) {
  counters_->setToolTip(tr("Não medidas: faixa curta demais, introdução falada ou sem "
                           "definição suficiente para BPM e tom."));
  // A taxa é o que permite comparar os dois modos com número, em vez de impressão.
  const double minutes = std::max(0.001, rate_.elapsed() / 60000.0);
  const double perMinute = static_cast<double>(measured + skipped + failed) / minutes;
  counters_->setText(tr("%1 medida(s) · %2 não medida(s) · %3 com erro · %4 faixa(s)/min · agora: %5")
                         .arg(measured)
                         .arg(skipped)
                         .arg(failed)
                         .arg(perMinute, 0, 'f', 1)
                         .arg(QFileInfo(path).fileName()));
  status_->setText(tr("Avaliando %1 de %2…").arg(run_->total() > 0 ? run_->measured() +
                                                                       run_->skipped() +
                                                                       run_->failed()
                                                                   : 0)
                         .arg(run_->total()));
}

}  // namespace wamp::ui
