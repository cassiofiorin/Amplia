#include "main_window_common.h"

using namespace wamp::ui::detail;

QueueController::QueueController(MainWindow* window) : w_(window) {}

QueueController::~QueueController() = default;

void QueueController::toggleQueue(int row) {
  if (row < 0 || static_cast<std::size_t>(row) >= w_->playlistController_->playlist_->size()) return;
  const std::string path = w_->playlistController_->playlist_->at(static_cast<std::size_t>(row));
  // Mesma tecla, dois sentidos: quem já está na fila sai dela.
  for (auto it = pathQueue_.begin(); it != pathQueue_.end(); ++it) {
    if (it->path == path) {
      pathQueue_.erase(it);
      refreshQueuePanel();
      w_->libraryController_->maybeReplenishStation();
      w_->updateNextUp();
      w_->statusBar()->showMessage(MainWindow::tr("Tirada da fila"), 2000);
      return;
    }
  }
  enqueuePaths({QString::fromStdString(path)}, 0);
  w_->updateNextUp();
}

void QueueController::rejectQueuedItem(std::size_t index) {
  if (index >= pathQueue_.size()) return;
  const QueueEntry entry = pathQueue_[index];
  // Recusa explícita: só a rádio aprende com isso (é ela que escolheu a faixa).
  if (entry.origin == 2 && w_->cache_ != nullptr) {
    wamp::RadioContext context;
    wamp::TrackInfo info;
    if (w_->cache_->lookupFast(entry.path, &info)) {
      context.genre = info.genre;
      context.artist = info.artist;
    }
    float bpm = 0.0f;
    int keyPc = -1;
    int keyMajor = 0;
    bool analysed = false;
    if (w_->cache_->analysisFor(entry.path, &bpm, &keyPc, &keyMajor, &analysed) && analysed) {
      context.bpmBucket = wamp::radioBpmBucket(bpm);
      context.keyCamelot = wamp::radioCamelot(keyPc, keyMajor);
    } else if (info.bpmTag > 0.0f) {
      context.bpmBucket = wamp::radioBpmBucket(info.bpmTag);
      context.keyCamelot = wamp::radioCamelot(info.keyPcTag, info.keyMajorTag);
    }
    w_->cache_->recordRadioEvent(entry.path, 2, context);
  }
  pathQueue_.erase(pathQueue_.begin() + static_cast<std::ptrdiff_t>(index));
  refreshQueuePanel();
}

void QueueController::toggleQueuePanel() {
  if (queuePanel_ == nullptr) return;
  queuePanelUserHidden_ = !queuePanelUserHidden_;
  refreshQueuePanel();
}

void QueueController::clearQueue() {
  if (pathQueue_.empty()) return;
  pathQueue_.clear();
  // A estação escolhe as próximas justamente para a fila: sem fila, o aviso "a estação
  // repõe" deixaria de ser verdade e a próxima reposição traria faixas de volta.
  if (w_->libraryController_ != nullptr) {
    w_->libraryController_->stationRunning_ = false;
    w_->libraryController_->stationPlayed_.clear();
  }
  w_->scheduleSettingsSave();
  refreshQueuePanel();
  w_->updateNextUp();
  w_->statusBar()->showMessage(MainWindow::tr("Fila limpa"), 3000);
}

void QueueController::refreshQueuePanel() {
  if (queueList_ == nullptr || queueHeader_ == nullptr) return;
  queueList_->clear();
  for (std::size_t i = 0; i < pathQueue_.size(); ++i) {
    const QueueEntry& entry = pathQueue_[i];
    QString title = QString::fromStdString(entry.path).section(QLatin1Char('/'), -1);
    wamp::TrackInfo info;
    if (w_->cache_ != nullptr && w_->cache_->lookupFast(entry.path, &info)) {
      const QString name = QString::fromStdString(info.title);
      const QString artist = QString::fromStdString(info.artist);
      if (!name.isEmpty()) {
        title = artist.isEmpty() ? name : artist + QStringLiteral(" — ") + name;
      }
    }
    const QString origin = entry.origin == 2 ? MainWindow::tr("RÁDIO")
                          : entry.origin == 1 ? MainWindow::tr("BIBLIOTECA")
                                              : MainWindow::tr("PLAYLIST");
    const qint64 seconds = info.durationMs / 1000;
    const QString duration = QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
    auto* row = new QListWidgetItem(title, queueList_);
    row->setData(Qt::UserRole, QString::fromStdString(entry.path));
    row->setData(kDurationRole, duration);
    row->setData(kOriginRole, origin);
  }
  const bool empty = pathQueue_.empty();
  // Vazia, o convite fica no cabeçalho — a lista continua ali, porque é ela que recebe
  // o arrasto (esconder a lista esconderia o alvo do drop).
  if (w_->libraryController_->stationRunning_) {
    // Aviso no divisor entre a playlist e a fila, com fila cheia ou vazia: a estação é quem
    // escolhe o que vem depois, e o lugar de ver isso é aqui — não a Biblioteca.
    queueHeader_->setText(empty
                              ? MainWindow::tr("Na fila (0) — a estação repõe as próximas quando esta lista terminar.")
                              : MainWindow::tr("Na fila (%1) — estação em andamento")
                                    .arg(pathQueue_.size()));
  } else {
    queueHeader_->setText(empty ? MainWindow::tr("Na fila (0) — solte faixas aqui.")
                                : MainWindow::tr("Na fila (%1)").arg(pathQueue_.size()));
  }
  // Os dígitos do gutter vêm do tamanho da fila: sem isso o delegate ficava com o
  // contador da playlist e "10" era pintado como "0" (o número é cortado à esquerda).
  if (queueDelegate_ != nullptr) {
    queueDelegate_->setTrackCount(static_cast<int>(pathQueue_.size()));
    queueList_->viewport()->update();
  }
  if (queueToggle_ != nullptr) {
    const bool open = !queuePanelUserHidden_;
    queueToggle_->setText(open ? MainWindow::tr("Fila (%1) ⌃").arg(pathQueue_.size())
                               : MainWindow::tr("Fila (%1) ⌄").arg(pathQueue_.size()));
    // O botão abre e fecha a caixa mesmo vazia: a visibilidade não depende do número.
    queueToggle_->setEnabled(true);
  }
  if (queueClear_ != nullptr) queueClear_->setEnabled(!empty);
  queuePanel_->setVisible(!queuePanelUserHidden_);
  refreshNowPlaying();
}

void QueueController::refreshNowPlaying() {
  if (queueCurrent_ == nullptr || queueCurrent_->count() == 0 || w_ == nullptr ||
      w_->engine_ == nullptr) {
    return;
  }
  const wamp::PlaybackState state = w_->engine_->state();
  const wamp::TrackInfo track = w_->engine_->track();
  const bool show = !track.path.empty() &&
                    (state == wamp::PlaybackState::Playing || state == wamp::PlaybackState::Paused);
  if (!show) {
    if (!nowPlayingShown_) return;
    nowPlayingShown_ = false;
    nowPlayingTrackCount_ = 0;
    nowPlayingPath_.clear();
    nowPlayingTitle_.clear();
    nowPlayingDuration_.clear();
    queueCurrent_->hide();
    updateFocusStyle();
    return;
  }

  const QString path = QString::fromStdString(track.path);
  const QString name = QString::fromStdString(track.title);
  const QString artist = QString::fromStdString(track.artist.empty() ? track.albumArtist : track.artist);
  QString title = path.section(QLatin1Char('/'), -1);
  if (!name.isEmpty()) title = artist.isEmpty() ? name : artist + QStringLiteral(" — ") + name;
  QString duration;
  const std::int64_t length = w_->engine_->durationMs();
  if (length > 0) {
    const qint64 seconds = length / 1000;
    duration = QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
  }
  const int trackCount = std::max(1, static_cast<int>(pathQueue_.size()));
  if (nowPlayingShown_ && path == nowPlayingPath_ && title == nowPlayingTitle_ &&
      duration == nowPlayingDuration_ && trackCount == nowPlayingTrackCount_) {
    return;
  }

  nowPlayingShown_ = true;
  nowPlayingPath_ = path;
  nowPlayingTitle_ = title;
  nowPlayingDuration_ = duration;
  nowPlayingTrackCount_ = trackCount;
  auto* row = queueCurrent_->item(0);
  if (row == nullptr) {
    row = new QListWidgetItem(queueCurrent_);
    row->setFlags(Qt::ItemIsEnabled);
  }
  row->setData(kNowPlayingRole, 1);
  row->setText(title);
  row->setData(kDurationRole, duration);
  row->setData(kOriginRole, QString());
  row->setData(Qt::UserRole, path);
  row->setToolTip(path);
  if (queueCurrentDelegate_ != nullptr) queueCurrentDelegate_->setTrackCount(trackCount);
  if (queueCurrent_->isHidden()) queueCurrent_->show();
  queueCurrent_->viewport()->update();
  updateFocusStyle();
}

void QueueController::updateFocusStyle() {
  if (queueBox_ == nullptr) return;
  const QWidget* focus = QApplication::focusWidget();
  const bool focused = focus != nullptr && queueBox_->isAncestorOf(focus);
  const QString wanted = focused ? QStringLiteral("true") : QStringLiteral("false");
  if (queueBox_->property("focused").toString() == wanted) return;
  queueBox_->setProperty("focused", wanted);
  queueBox_->style()->unpolish(queueBox_);
  queueBox_->style()->polish(queueBox_);
  queueBox_->update();
}

void QueueController::enqueuePaths(const QStringList& paths, int origin, const std::string& seed) {
  enqueuePathsAt(paths, origin, -1, seed);
}

void QueueController::enqueuePathsAt(const QStringList& paths, int origin, int at,
                                const std::string& seed) {
  if (at < 0 || static_cast<std::size_t>(at) > pathQueue_.size()) {
    at = static_cast<int>(pathQueue_.size());
  }
  auto position = pathQueue_.begin() + at;
  for (const QString& path : paths) {
    if (path.isEmpty()) continue;
    position = pathQueue_.insert(position, {path.toStdString(), origin, seed}) + 1;
  }
  // Quem enfileira quer ver a fila: abrir a caixa é parte da resposta.
  queuePanelUserHidden_ = false;
  refreshQueuePanel();
  w_->statusBar()->showMessage(MainWindow::tr("%1 faixa(s) na fila").arg(pathQueue_.size()), 3000);
}

void QueueController::moveQueueRows(const QList<int>& rows, int at) {
  if (rows.isEmpty() || pathQueue_.empty()) return;
  const int total = static_cast<int>(pathQueue_.size());
  if (at < 0 || at > total) at = total;
  std::vector<std::size_t> moving;
  moving.reserve(static_cast<std::size_t>(rows.size()));
  for (int row : rows) {
    if (row >= 0 && row < total) moving.push_back(static_cast<std::size_t>(row));
  }
  if (moving.empty()) return;
  // Quantas linhas movidas estavam antes do destino: o índice cai depois de removê-las.
  int before = 0;
  for (std::size_t row : moving) {
    if (static_cast<int>(row) < at) ++before;
  }
  std::vector<QueueEntry> taken;
  taken.reserve(moving.size());
  for (std::size_t row : moving) taken.push_back(pathQueue_[row]);
  for (auto it = moving.rbegin(); it != moving.rend(); ++it) {
    pathQueue_.erase(pathQueue_.begin() + static_cast<long>(*it));
  }
  int target = at - before;
  if (target < 0) target = 0;
  if (static_cast<std::size_t>(target) > pathQueue_.size()) target = static_cast<int>(pathQueue_.size());
  pathQueue_.insert(pathQueue_.begin() + target, taken.begin(), taken.end());
  refreshQueuePanel();
  queueList_->setCurrentRow(target);
}

void QueueController::queueSelected() {
  const QList<QListWidgetItem*> selected = w_->playlistController_->list_->selectedItems();
  if (selected.isEmpty()) return;
  std::vector<int> rows;
  rows.reserve(static_cast<std::size_t>(selected.size()));
  for (QListWidgetItem* item : selected) rows.push_back(w_->playlistController_->list_->row(item));
  std::sort(rows.begin(), rows.end());
  QStringList paths;
  for (int row : rows) {
    if (QListWidgetItem* item = w_->playlistController_->list_->item(row)) {
      paths.append(item->data(Qt::UserRole).toString());
    }
  }
  enqueuePaths(paths, 0);
  w_->updateNextUp();
}

void QueueController::refreshQueue() {
  if (w_->playlistController_->list_ == nullptr) return;
  for (int row = 0; row < w_->playlistController_->list_->count(); ++row) {
    QListWidgetItem* item = w_->playlistController_->list_->item(row);
    item->setToolTip(QString::fromStdString(w_->playlistController_->playlist_->at(static_cast<std::size_t>(row))));
  }
  w_->playlistController_->list_->viewport()->update();
}
