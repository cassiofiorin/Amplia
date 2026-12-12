// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#include "batch_analysis_dialog.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QTime>

#include "test_hooks.h"
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>

#include "batch_analysis.h"
#include "translator.h"
#include "wamp/tag_cache.h"

namespace wamp::ui {

namespace {

/// Duração curta e legível para a previsão: "45 segundos", "12 minutos", "1 hora e 5 minutos".
QString estimateText(int seconds) {
  if (seconds < 60) return QCoreApplication::translate("wamp::ui::BatchAnalysisDialog", "%1 s").arg(seconds);
  const int minutes = (seconds + 30) / 60;
  if (minutes < 60) {
    return QCoreApplication::translate("wamp::ui::BatchAnalysisDialog", "%1 min").arg(minutes);
  }
  const int hours = minutes / 60;
  const int rest = minutes % 60;
  return rest == 0 ? QCoreApplication::translate("wamp::ui::BatchAnalysisDialog", "%1 h").arg(hours)
                   : QCoreApplication::translate("wamp::ui::BatchAnalysisDialog", "%1 h %2 min")
                         .arg(hours)
                         .arg(rest);
}

}  // namespace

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

  // Uma faixa por vez, decisão do autor: é o modo mais estável e mais seguro. O paralelismo
  // media mais rápido no medidor do repo, mas em uso real o ganho não se pagava — a passada
  // de uma faixa conversa melhor com o player tocando, com a memória da máquina e com o
  // cancelamento, e não existe estado intermediário para explicar quando algo dá errado.

  // O critério dito na própria tela: sem isso, "6924 de 7651" vira um número sem regra, e
  // a pessoa não sabe por que uma faixa não aparece mais na passada nem por que outra insiste.
  auto* rules = new QLabel(this);
  rules->setObjectName(QStringLiteral("hint"));
  rules->setWordWrap(true);
  rules->setText(tr(
      "Como funciona:\n"
      "• Uma faixa medida com confiança de pelo menos %1% sai da avaliação para sempre.\n"
      "• A que falha duas vezes — aqui ou durante a reprodução — fica em Opções ▸ Faixas "
      "não medidas, com o motivo, e só volta se você pedir.\n"
      "• Faixas de até 20 segundos são curtas para a leitura e não são medidas.\n"
      "• As que você marcou “Não medir esta faixa” no Alt+3 nunca entram.")
                      .arg(40));
  layout->addWidget(rules);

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
  skipSummary_ = new QLabel(this);
  skipSummary_->setObjectName(QStringLiteral("hint"));
  skipSummary_->setWordWrap(true);
  skipSummary_->hide();
  layout->addWidget(skipSummary_);
  counters_->setEnabled(false);
  layout->addWidget(counters_);

  // Previsão de término: sai da taxa medida nesta rodada, então aparece depois das
  // primeiras faixas (antes disso o número seria chute) e some quando a passada para.
  eta_ = new QLabel(this);
  eta_->setEnabled(false);
  layout->addWidget(eta_);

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
  connect(run_, &BatchAnalysis::skipNoted, this, [this](const QString& note) {
    ++skipReasons_[note];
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
    // A previsão vira registro do que aconteceu: hora em que a passada acabou.
    // Resumo por motivo: "não medidas" sozinho não diz o que fazer com elas.
    QStringList parts;
    for (auto it = skipReasons_.constBegin(); it != skipReasons_.constEnd(); ++it) {
      parts << tr("%1: %2").arg(noteLabel(it.key())).arg(it.value());
    }
    if (!parts.isEmpty()) {
      skipSummary_->setText(tr("Não medidas por motivo — %1").arg(parts.join(QStringLiteral(", "))));
      skipSummary_->show();
    } else {
      skipSummary_->hide();
    }
    eta_->setText(stopped_ ? tr("Parado às %1").arg(QTime::currentTime().toString(QStringLiteral("HH:mm")))
                           : tr("Terminou às %1").arg(QTime::currentTime().toString(QStringLiteral("HH:mm"))));
    startButton_->setEnabled(true);
    stopButton_->setEnabled(false);
    stopped_ = false;
    emit finished(measured, skipped, failed);
  });

  setPendingCount(cache_ ? static_cast<int>(cache_->tracksToAnalyze(0, false, 40, nullptr).size())
                         : 0);
}

BatchAnalysisDialog::~BatchAnalysisDialog() {
  // O diálogo pode ser fechado no meio; o `BatchAnalysis` é filho, e ele mesmo cancela e
  // espera a tarefa atual no próprio destrutor.
  if (run_ != nullptr) run_->stop();
}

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
  plan.includeLowConfidence = lowConfidence_->isChecked();
  // A mesma régua que a reprodução usa (aba Análise das Preferências).
  QSettings settings(wamp::ui::settingsFileForTests(), QSettings::IniFormat);
  plan.floorConfidence = settings.value("analysis/minConfidence", 40).toInt();
  plan.stopConfidence = settings.value("analysis/stopConfidence", 60).toInt();
  plan.attempts = std::clamp(settings.value("analysis/attempts", 3).toInt(), 1, 6);

  // Gancho de teste: limitar a passada a n faixas e forçar o modo sem clique.
  const int limit = AMPLIA_TEST_HOOK("AMPLIA_BATCH_ANALYSIS_LIMIT")
                        ? qEnvironmentVariableIntValue("AMPLIA_BATCH_ANALYSIS_LIMIT")
                        : 0;
  std::vector<std::string> first;
  if (limit > 0 && cache_ != nullptr) {
    first = cache_->tracksToAnalyze(limit, plan.includeLowConfidence, plan.floorConfidence, nullptr);
  }

  progress_->setMaximum(1);
  progress_->setValue(0);
  rate_.start();
  skipReasons_.clear();
  skipSummary_->hide();
  stopped_ = false;
  startButton_->setEnabled(false);
  stopButton_->setEnabled(true);
  status_->setText(tr("Preparando a lista…"));
  run_->start(plan, first);
  emit started();
}

QString BatchAnalysisDialog::noteLabel(const QString& note) const {
  if (note == QStringLiteral("curta")) return tr("curta demais");
  if (note == QStringLiteral("sem música")) return tr("sem música");
  if (note == QStringLiteral("sem batida")) return tr("sem batida");
  if (note == QStringLiteral("sem tom")) return tr("sem tom");
  if (note == QStringLiteral("confiança baixa")) return tr("confiança baixa");
  return note;
}

void BatchAnalysisDialog::updateEstimate() {
  if (run_ == nullptr || !run_->running()) {
    eta_->clear();
    return;
  }
  const int done = run_->measured() + run_->skipped() + run_->failed();
  const int total = run_->total();
  const double seconds = rate_.elapsed() / 1000.0;
  // Poucas faixas ainda dão taxa instável; abaixo de dez a previsão é chute.
  if (done < 10 || total <= done || seconds <= 0.0) {
    eta_->setText(tr("Previsão: calculando…"));
    return;
  }
  const double perTrack = seconds / done;
  const int remaining = static_cast<int>(perTrack * (total - done));
  const QTime finish = QTime::currentTime().addSecs(remaining);
  eta_->setText(tr("Previsão: %1 · termina por volta das %2")
                    .arg(estimateText(remaining))
                    .arg(finish.toString(QStringLiteral("HH:mm"))));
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
  updateEstimate();

  // A previsão só vale enquanto a passada anda: parada, o número mentiria.
  eta_->setVisible(true);
}

}  // namespace wamp::ui
