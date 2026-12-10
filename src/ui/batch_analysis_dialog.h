// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#pragma once

#include <QDialog>
#include <QElapsedTimer>
#include <QHash>
#include <QTime>
#include <QString>

class QCheckBox;
class QLabel;
class QProgressBar;
class QPushButton;

namespace wamp {
class TagCache;
}

namespace wamp::ui {

class BatchAnalysis;

/// Janela da avaliação rápida: mostra progresso, previsão de término e permite parar.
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
  /// A passada começou: a Biblioteca troca o número por um placeholder.
  void started();
  /// A passada parou (fim ou Parar), com os totais da rodada.
  void finished(int measured, int skipped, int failed);

 private:
  void updateEstimate();
  /// Traduz a chave guardada no banco ("sem batida") para o texto do resumo.
  QString noteLabel(const QString& note) const;
  void updateCounters(const QString& path, int measured, int skipped, int failed);

  wamp::TagCache* cache_ = nullptr;
  BatchAnalysis* run_ = nullptr;
  QElapsedTimer rate_;
  QHash<QString, int> skipReasons_;
  QLabel* skipSummary_ = nullptr;
  bool stopped_ = false;
  QCheckBox* lowConfidence_ = nullptr;
  QLabel* intro_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* counters_ = nullptr;
  QLabel* eta_ = nullptr;
  QProgressBar* progress_ = nullptr;
  QPushButton* startButton_ = nullptr;
  QPushButton* stopButton_ = nullptr;
  QPushButton* closeButton_ = nullptr;
};

}  // namespace wamp::ui
