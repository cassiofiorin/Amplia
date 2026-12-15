#include "main_window_common.h"

using namespace wamp::ui::detail;

void MainWindow::buildTray() {
  if (AMPLIA_TEST_HOOK("AMPLIA_NO_TRAY")) {
    qInfo("amplia: agente desligado por AMPLIA_NO_TRAY");
    return;
  }
  if (!QSystemTrayIcon::isSystemTrayAvailable()) {
    // Sem observador de bandeja na sessão (SNI): o agente simplesmente não existe.
    qInfo("amplia: sem bandeja neste ambiente; o agente não foi criado");
    return;
  }

  QIcon icon = QIcon::fromTheme(QStringLiteral("io.github.cassiofiorin.Amplia"));
  if (icon.isNull()) icon = windowIcon();
  if (icon.isNull()) icon = QApplication::windowIcon();

  tray_ = std::make_unique<QSystemTrayIcon>(icon, this);
  tray_->setToolTip(QStringLiteral("Amplia"));

  trayMenu_ = std::make_unique<QMenu>();
  trayShowAction_ = trayMenu_->addAction(tr("Mostrar janela"));
  connect(trayShowAction_, &QAction::triggered, this, [this] {
    if (isVisible()) {
      hide();
    } else {
      show();
      raise();
      activateWindow();
    }
    updateTray();
  });

  trayMenu_->addSeparator();
  trayPlayAction_ = trayMenu_->addAction(tr("Reproduzir"));
  connect(trayPlayAction_, &QAction::triggered, this, &MainWindow::togglePlayPause);
  trayPrevAction_ = trayMenu_->addAction(tr("Anterior"));
  connect(trayPrevAction_, &QAction::triggered, this, &MainWindow::playPrevious);
  trayNextAction_ = trayMenu_->addAction(tr("Próxima"));
  connect(trayNextAction_, &QAction::triggered, this, &MainWindow::playNext);

  trayMenu_->addSeparator();
  trayShuffleAction_ = trayMenu_->addAction(tr("Aleatório"));
  trayShuffleAction_->setCheckable(true);
  connect(trayShuffleAction_, &QAction::toggled, this, [this](bool on) {
    if (on == shuffle_) return;
    toggleShuffle();
  });
  trayRepeatAction_ = trayMenu_->addAction(tr("Repetir"));
  trayRepeatAction_->setCheckable(true);
  connect(trayRepeatAction_, &QAction::toggled, this, [this](bool on) {
    if (on == repeatActive()) return;
    setRepeatMode(on ? 1 : 0);
  });

  trayMenu_->addSeparator();
  auto* quitAction = trayMenu_->addAction(QStringLiteral("Sair"));
  connect(quitAction, &QAction::triggered, this, [this] {
    quitting_ = true;
    close();
  });

  // O menu pode ficar minutos sem ser aberto: sincroniza na abertura, senão ele mostra o
  // aleatório/repetir de quando foi montado.
  connect(trayMenu_.get(), &QMenu::aboutToShow, this, [this] { updateTray(); });
  tray_->setContextMenu(trayMenu_.get());
  connect(tray_.get(), &QSystemTrayIcon::activated, this,
          [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger) {
              if (isVisible()) {
                hide();
              } else {
                show();
                raise();
                activateWindow();
              }
              updateTray();
            } else if (reason == QSystemTrayIcon::MiddleClick) {
              togglePlayPause();
            }
          });
  tray_->show();
  updateTray();
}

void MainWindow::updateTray() {
  if (tray_ == nullptr) return;
  const wamp::TrackInfo track = engine_->track();
  const wamp::PlaybackState state = engine_->state();
  const bool playing = state == wamp::PlaybackState::Playing;

  if (track.path.empty()) {
    tray_->setToolTip(QStringLiteral("Amplia"));
  } else {
    tray_->setToolTip(tr("%1\nAmplia — %2")
                          .arg(QString::fromStdString(track.displayTitle()),
                               playing ? QStringLiteral("tocando") : tr("em pausa")));
  }

  if (trayPlayAction_ != nullptr) {
    trayPlayAction_->setText(playing ? tr("Pausar") : tr("Reproduzir"));
  }
  if (trayShowAction_ != nullptr) {
    trayShowAction_->setText(isVisible() ? tr("Ocultar janela")
                                         : tr("Mostrar janela"));
  }
  if (trayShuffleAction_ != nullptr && trayShuffleAction_->isChecked() != shuffle_) {
    QSignalBlocker block(trayShuffleAction_);
    trayShuffleAction_->setChecked(shuffle_);
  }
  if (trayRepeatAction_ != nullptr && trayRepeatAction_->isChecked() != repeatActive()) {
    QSignalBlocker block(trayRepeatAction_);
    trayRepeatAction_->setChecked(repeatActive());
  }
}
