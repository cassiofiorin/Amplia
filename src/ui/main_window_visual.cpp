#include "main_window_common.h"

using namespace wamp::ui::detail;

void MainWindow::applyVisualSettings() {
  if (visualTimer_ == nullptr) return;
  visualTimer_->setInterval(1000 / std::max(10, std::min(60, visualFps_)));
  if (visualEnabled_) {
    visualTimer_->start();
  } else {
    visualTimer_->stop();
    display_->setVisual(wamp::AudioAnalyzer::Frame{});
  }
}

void MainWindow::calibrateVisual(PreferencesDialog* dialog) {
  if (display_ == nullptr) return;

  // Mede o custo real de desenhar o painel: alimenta um analisador local com um tom e
  // desenha o painel de verdade num pixmap, quadro a quadro. O primeiro segundo é descartado
  // (cache de fonte e primeira pintura não representam o regime).
  constexpr double kSeconds = 10.0;
  constexpr double kWarmup = 1.0;

  QProgressDialog progress(tr("Calibrando o visualizador…"), tr("Cancelar"),
                           0, 100, this);
  progress.setWindowTitle(tr("Calibração"));
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  progress.setValue(0);

  wamp::AudioAnalyzer analyzer;
  std::vector<float> chunk(1024 * 2);
  QPixmap target(display_->size());
  QElapsedTimer wall;
  wall.start();
  std::vector<double> costs;
  double phase = 0.0;
  bool cancelled = false;

  while (true) {
    const double elapsed = wall.nsecsElapsed() / 1e9;
    if (elapsed >= kSeconds) break;
    if (progress.wasCanceled()) {
      cancelled = true;
      break;
    }
    progress.setValue(static_cast<int>(elapsed / kSeconds * 100.0));
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

    for (std::size_t i = 0; i < chunk.size() / 2; ++i) {
      const float sample = static_cast<float>(std::sin(phase));
      phase += 2.0 * M_PI * 1000.0 / 48000.0;
      chunk[i * 2] = sample;
      chunk[i * 2 + 1] = sample * 0.7f;
    }
    analyzer.push(chunk.data(), 1024, 2);
    display_->setVisual(analyzer.analyze(1.0 / std::max(10, visualFps_), 0));

    QElapsedTimer frame;
    frame.start();
    target.fill(Qt::transparent);
    display_->render(&target);
    const double ms = frame.nsecsElapsed() / 1e6;
    if (elapsed >= kWarmup) costs.push_back(ms);
  }
  display_->setVisual(wamp::AudioAnalyzer::Frame{});
  progress.close();

  if (cancelled || costs.empty()) {
    if (dialog != nullptr) dialog->setCalibrationResult(visualFps_, 0.0);
    return;
  }

  std::sort(costs.begin(), costs.end());
  const double p95 = costs[static_cast<std::size_t>(0.95 * (costs.size() - 1))];
  // 40% de folga: o desenho pode ocupar no máximo 60% do orçamento de um quadro.
  const int fps = std::clamp(static_cast<int>(std::floor(600.0 / std::max(0.05, p95))), 10, 60);
  const double cpu = p95 * fps / 10.0;
  if (AMPLIA_TEST_HOOK("AMPLIA_CALIBRATE_LOG")) {
    qInfo("calibracao: p95=%.2f ms fps=%d cpu=%.1f%% (%zu amostras)", p95, fps, cpu, costs.size());
  }
  if (dialog != nullptr) dialog->setCalibrationResult(fps, p95);
}

void MainWindow::updateVisual() {
  if (engine_ == nullptr || display_ == nullptr) return;
  if (!visualEnabled_ || !isVisible() || isMinimized()) {
    visualLast_ = std::chrono::steady_clock::now();
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  const double dt = std::chrono::duration<double>(now - visualLast_).count();
  visualLast_ = now;
  const wamp::PlaybackState state = engine_->state();

  if (state == wamp::PlaybackState::Playing) {
    const std::int64_t latency = engine_->analyzerLatencyFrames();
    lastVisual_ = engine_->analyzer().analyze(dt, latency);
    haveVisual_ = true;
    display_->setVisual(lastVisual_);
    if (qEnvironmentVariableIsSet("AMPLIA_VISUAL_LOG")) {
      static int tick = 0;
      if (++tick % 20 == 0) {
        qInfo("visual: atraso=%lld frames (%.0f ms)", static_cast<long long>(latency),
              latency * 1000.0 / 48000.0);
      }
    }
    return;
  }

  // Pausa: congela o quadro. A música vai continuar dali a instantes, e um decaimento daria
  // a impressão falsa de que a faixa acabou.
  if (state == wamp::PlaybackState::Paused) {
    display_->setVisual(haveVisual_ ? lastVisual_ : wamp::AudioAnalyzer::Frame{});
    return;
  }

  // Stop (ou fim da faixa): desvanece o quadro em ~0,25 s. Corte seco parece pane; a queda
  // suave é a transição real de um VU analógico.
  if (!haveVisual_) {
    display_->setVisual(wamp::AudioAnalyzer::Frame{});
    return;
  }
  const auto fall = static_cast<float>(std::exp(-std::max(0.0, dt) / 0.25));
  float loudest = 0.0f;
  for (std::size_t i = 0; i < lastVisual_.bands.size(); ++i) {
    lastVisual_.bands[i] *= fall;
    lastVisual_.peaks[i] *= fall;
    loudest = std::max(loudest, lastVisual_.bands[i]);
  }
  lastVisual_.levelL *= fall;
  lastVisual_.levelR *= fall;
  lastVisual_.peakL *= fall;
  lastVisual_.peakR *= fall;
  if (loudest < 0.01f && lastVisual_.levelL < 0.01f && lastVisual_.levelR < 0.01f) {
    haveVisual_ = false;
    display_->setVisual(wamp::AudioAnalyzer::Frame{});
  } else {
    display_->setVisual(lastVisual_);
  }
}

void MainWindow::applyEqualizer() {
  if (!eqDialog_) return;
  engine_->setEqualizerEnabled(eqDialog_->enabled());
  engine_->setEqualizerBands(eqDialog_->bands());
  engine_->setEqualizerPreamp(eqDialog_->preamp());
  // Arrastar um slider dispara muitos valores: grava a INI só quando a mão para.
  if (eqSaveTimer_ != nullptr) eqSaveTimer_->start();
}

void MainWindow::loadEqualizer() {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  replayGainMode_ = std::clamp(settings.value(QStringLiteral("replaygain/mode"), 0).toInt(), 0, 2);
  visualEnabled_ = settings.value(QStringLiteral("visual/enabled"), true).toBool();
  visualFps_ = std::clamp(settings.value(QStringLiteral("visual/fps"), 15).toInt(), 10, 60);
  visualCostP95Ms_ = settings.value(QStringLiteral("visual/fpsCostP95Ms"), 0.0).toDouble();
  visualCpuPercent_ = settings.value(QStringLiteral("visual/fpsCpuPercent"), 0.0).toDouble();
  const bool enabled = settings.value(QStringLiteral("eq/enabled"), false).toBool();
  const double preamp = settings.value(QStringLiteral("eq/preamp"), 0.0).toDouble();
  std::array<double, wamp::Equalizer::kBands> bands{};
  for (int band = 0; band < wamp::Equalizer::kBands; ++band) {
    bands[static_cast<std::size_t>(band)] =
        settings.value(QStringLiteral("eq/band%1").arg(band), 0.0).toDouble();
  }
  engine_->setEqualizerEnabled(enabled);
  engine_->setEqualizerBands(bands);
  engine_->setEqualizerPreamp(preamp);
  applyVisualSettings();
}

void MainWindow::saveEqualizer() {
  if (!eqDialog_) return;
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("eq/enabled"), eqDialog_->enabled());
  settings.setValue(QStringLiteral("eq/preamp"), eqDialog_->preamp());
  settings.setValue(QStringLiteral("eq/name"), eqDialog_->presetName());
  const std::array<double, wamp::Equalizer::kBands> bands = eqDialog_->bands();
  for (int band = 0; band < wamp::Equalizer::kBands; ++band) {
    settings.setValue(QStringLiteral("eq/band%1").arg(band), bands[static_cast<std::size_t>(band)]);
  }
  settings.sync();
}
