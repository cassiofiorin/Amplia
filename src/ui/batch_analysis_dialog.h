// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#pragma once

#include <QDialog>
#include <QElapsedTimer>
#include <QString>

class QCheckBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QRadioButton;

namespace wamp {
class TagCache;
}

namespace wamp::ui {

class BatchAnalysis;

/// Janela da avaliação rápida: escolhe o modo, mostra progresso e permite parar.
/// Quantos decodificadores o modo focado abre. Quatro é o teto: acima disso a passada
/// nesta máquina troca CPU por espera de disco (medido com 10 — ficou mais lenta).
int batchThreads();

class BatchAnalysisDialog final : public QDialog {
  Q_OBJECT
 public:
  BatchAnalysisDialog(wamp::TagCache* cache, QWidget* parent = nullptr);
  ~BatchAnalysisDialog() override;

  /// Quantas faixas a passada vai olhar (para o aviso antes de começar).
  void setPendingCount(int count);

 public slots:
  void start();
  void stop();

 signals:
  void finished();

 private:
  void updateCounters(const QString& path, int measured, int skipped, int failed);

  wamp::TagCache* cache_ = nullptr;
  BatchAnalysis* run_ = nullptr;
  QElapsedTimer rate_;
  bool stopped_ = false;
  QRadioButton* backgroundMode_ = nullptr;
  QRadioButton* focusedMode_ = nullptr;
  QCheckBox* lowConfidence_ = nullptr;
  QLabel* intro_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* counters_ = nullptr;
  QProgressBar* progress_ = nullptr;
  QPushButton* startButton_ = nullptr;
  QPushButton* stopButton_ = nullptr;
  QPushButton* closeButton_ = nullptr;
};

}  // namespace wamp::ui
