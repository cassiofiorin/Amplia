#include "main_window_common.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QScrollBar>
#include <QUrl>

using namespace wamp::ui::detail;

PlaylistController::PlaylistController(MainWindow* window)
    : w_(window), playlist_(std::make_unique<wamp::Playlist>()) {}

PlaylistController::~PlaylistController() = default;

void PlaylistController::loadPlaylistDialog() {
  const QString path = QFileDialog::getOpenFileName(
      w_, MainWindow::tr("Abrir playlist"), QString(),
      MainWindow::tr("Playlists (*.m3u *.m3u8 *.pls *.b4s *.wpl);;Todos os arquivos (*)"));
  if (path.isEmpty()) return;

  std::string error;
  if (!w_->appendPlaylistFile(path, &error)) {
    w_->showError(QString::fromStdString(error));
    return;
  }
  setPlaylistVisible(true);
  w_->updateNextUp();
  w_->statusBar()->showMessage(
      MainWindow::tr("%1 faixas carregadas de %2").arg(playlist_->size()).arg(QFileInfo(path).fileName()),
      4000);
}

void PlaylistController::savePlaylistDialog() {
  const QString path = QFileDialog::getSaveFileName(
      w_, MainWindow::tr("Salvar playlist"), QStringLiteral("wamp.m3u"),
      MainWindow::tr("Playlist (*.m3u *.pls *.b4s *.wpl)"));
  if (path.isEmpty()) return;

  // Sem extensão conhecida, grava no .m3u: é o formato que qualquer player abre.
  QString target = path;
  const QString suffix = QFileInfo(target).suffix().toLower();
  if (suffix != QLatin1String("m3u") && suffix != QLatin1String("m3u8") &&
      suffix != QLatin1String("pls") && suffix != QLatin1String("b4s") &&
      suffix != QLatin1String("wpl")) {
    target += QStringLiteral(".m3u");
  }

  std::string error;
  if (!playlist_->savePlaylist(target.toStdString(), &error)) {
    w_->showError(QString::fromStdString(error));
    return;
  }
  w_->statusBar()->showMessage(MainWindow::tr("Playlist salva em ") + QFileInfo(target).fileName(),
                           4000);
}

void PlaylistController::newPlaylist() {
  if (playlist_->empty()) {
    w_->statusBar()->showMessage(MainWindow::tr("A playlist já está vazia"), 3000);
    return;
  }
  const auto answer = QMessageBox::question(
      w_, MainWindow::tr("Nova playlist"),
      QStringLiteral("Começar uma playlist nova? As %1 faixas atuais saem da lista "
                     "(os arquivos continuam no disco).")
          .arg(playlist_->size()),
      QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
  if (answer != QMessageBox::Yes) return;

  playlist_->clear();
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  w_->statusBar()->showMessage(MainWindow::tr("Playlist nova"), 3000);
}

void PlaylistController::addFolderDialog() {
  const QString dir = QFileDialog::getExistingDirectory(
      w_, MainWindow::tr("Adicionar pasta"), QDir::homePath());
  if (dir.isEmpty()) return;
  addPaths(QStringList{dir});
}

void PlaylistController::selectAllItems() {
  if (list_->count() == 0) return;
  list_->selectAll();
}

void PlaylistController::selectNone() { list_->clearSelection(); }

void PlaylistController::invertSelection() {
  const QList<QListWidgetItem*> selected = list_->selectedItems();
  const bool allSelected = selected.size() == list_->count();
  list_->clearSelection();
  if (allSelected) return;
  for (int row = 0; row < list_->count(); ++row) {
    QListWidgetItem* item = list_->item(row);
    if (!selected.contains(item)) item->setSelected(true);
  }
}

void PlaylistController::selectFirst() {
  if (list_ == nullptr || list_->count() == 0) return;
  w_->focusPlaylist();
  list_->clearSelection();
  list_->setCurrentRow(0);
  if (QListWidgetItem* item = list_->item(0)) {
    item->setSelected(true);
    list_->scrollToItem(item);
  }
  list_->setFocus(Qt::OtherFocusReason);
}

void PlaylistController::selectLast() {
  if (list_ == nullptr || list_->count() == 0) return;
  w_->focusPlaylist();
  const int last = list_->count() - 1;
  list_->clearSelection();
  list_->setCurrentRow(last);
  if (QListWidgetItem* item = list_->item(last)) {
    item->setSelected(true);
    list_->scrollToItem(item);
  }
  list_->setFocus(Qt::OtherFocusReason);
}

void PlaylistController::cropSelected() {
  const QList<QListWidgetItem*> selected = list_->selectedItems();
  if (selected.isEmpty()) {
    w_->statusBar()->showMessage(MainWindow::tr("Nada selecionado para manter"), 3000);
    return;
  }
  std::vector<std::string> keep;
  keep.reserve(static_cast<std::size_t>(selected.size()));
  for (int row = 0; row < list_->count(); ++row) {
    if (!list_->item(row)->isSelected()) continue;
    keep.push_back(playlist_->at(static_cast<std::size_t>(row)));
  }

  const std::string currentPath =
      playlist_->hasCurrent() ? playlist_->at(playlist_->currentIndex()) : std::string();
  auto position = [&keep](const std::string& path) {
    const auto it = std::find(keep.begin(), keep.end(), path);
    return it == keep.end() ? wamp::Playlist::kNone
                            : static_cast<std::size_t>(it - keep.begin());
  };
  playlist_->setItems(std::move(keep), position(currentPath));
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  w_->statusBar()->showMessage(MainWindow::tr("Só a seleção ficou na playlist"), 3000);
}

void PlaylistController::clearPlaylist() {
  if (playlist_->empty()) return;
  const auto answer = QMessageBox::question(
      w_, MainWindow::tr("Limpar playlist"),
      MainWindow::tr("Remover as %1 faixas da playlist? (os arquivos não são apagados)")
          .arg(playlist_->size()),
      QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
  if (answer != QMessageBox::Yes) return;

  playlist_->clear();
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  w_->statusBar()->showMessage(MainWindow::tr("Playlist limpa"), 3000);
}

void PlaylistController::removeMissing() {
  const std::size_t removed = playlist_->removeMissingFiles();
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  if (removed == 0) {
    w_->statusBar()->showMessage(MainWindow::tr("Todas as faixas existem no disco"), 4000);
  } else {
    w_->statusBar()->showMessage(
        MainWindow::tr("%1 faixa(s) fora do disco removida(s) da lista").arg(removed), 5000);
  }
}

void PlaylistController::sortPlaylist(int mode) {
  if (!w_->metadataReady() || playlist_->size() < 2) return;

  const std::string currentPath =
      playlist_->hasCurrent() ? playlist_->at(playlist_->currentIndex()) : std::string();

  QCollator collator;
  collator.setNumericMode(true);
  collator.setCaseSensitivity(Qt::CaseInsensitive);

  auto keyFor = [this, mode](const std::string& path) -> QString {
    if (mode == 0) {
      const auto it = w_->metadata_.find(path);
      if (it != w_->metadata_.end() && !it->second.title.empty()) {
        return QString::fromStdString(it->second.title);
      }
      return QFileInfo(QString::fromStdString(path)).fileName();
    }
    if (mode == 1) return QFileInfo(QString::fromStdString(path)).fileName();
    return QString::fromStdString(path);
  };

  std::vector<std::string> items = playlist_->items();
  std::stable_sort(items.begin(), items.end(), [&](const std::string& a, const std::string& b) {
    const int order = collator.compare(keyFor(a), keyFor(b));
    if (order != 0) return order < 0;
    return collator.compare(QString::fromStdString(a), QString::fromStdString(b)) < 0;
  });

  std::size_t current = wamp::Playlist::kNone;
  if (!currentPath.empty()) {
    const auto it = std::find(items.begin(), items.end(), currentPath);
    if (it != items.end()) current = static_cast<std::size_t>(it - items.begin());
  }
  playlist_->setItems(std::move(items), current);
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  w_->statusBar()->showMessage(MainWindow::tr("Playlist ordenada"), 3000);
}

void PlaylistController::reverseList() {
  if (playlist_->size() < 2) return;
  playlist_->reverseOrder();
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  w_->statusBar()->showMessage(MainWindow::tr("Ordem invertida"), 3000);
}

void PlaylistController::shuffleList() {
  if (playlist_->size() < 2) return;
  playlist_->shuffleOrder();
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  w_->statusBar()->showMessage(MainWindow::tr("Lista embaralhada"), 3000);
}

void PlaylistController::removeDuplicatePlaylistRows() {
  // Conta antes de mexer: a confirmação precisa do número, e depois da limpeza ele não existe.
  std::set<std::string> seen;
  std::size_t repeats = 0;
  for (const std::string& path : playlist_->items()) {
    if (!seen.insert(path).second) ++repeats;
  }
  if (repeats == 0) {
    w_->statusBar()->showMessage(MainWindow::tr("Nenhuma faixa repetida na playlist"), 4000);
    return;
  }
  QMessageBox box(w_);
  box.setIcon(QMessageBox::Question);
  box.setWindowTitle(MainWindow::tr("Remover faixas repetidas"));
  box.setText(MainWindow::tr("%1 linha(s) repetida(s) serão removidas. A primeira ocorrência de cada "
                 "faixa fica, e a faixa tocando não se perde.")
                  .arg(repeats));
  QPushButton* confirm = box.addButton(MainWindow::tr("Remover"), QMessageBox::AcceptRole);
  box.addButton(MainWindow::tr("Cancelar"), QMessageBox::RejectRole);
  box.exec();
  if (box.clickedButton() != confirm) return;

  const std::size_t removed = playlist_->removeDuplicates();
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
  w_->refresh();
  w_->statusBar()->showMessage(MainWindow::tr("%1 linha(s) repetida(s) removida(s)").arg(removed), 4000);
}

void PlaylistController::insertDroppedAt(const QStringList& paths, int at) {
  if (paths.isEmpty()) return;
  const int before = static_cast<int>(playlist_->size());
  w_->handleDroppedPaths(paths);  // acrescenta no fim: expande pastas, ordena e não toca
  const int after = static_cast<int>(playlist_->size());
  if (after <= before) return;
  if (at < 0) at = before;
  if (at >= after) return;  // caiu no fim: já está no lugar
  QList<int> rows;
  for (int row = before; row < after; ++row) rows.append(row);
  movePlaylistRows(rows, at);
}

void PlaylistController::movePlaylistRows(const QList<int>& rows, int at) {
  if (rows.isEmpty()) return;
  std::vector<std::string> items = playlist_->items();
  const int total = static_cast<int>(items.size());
  if (at < 0 || at > total) at = total;
  std::vector<std::size_t> moving;
  moving.reserve(static_cast<std::size_t>(rows.size()));
  for (int row : rows) {
    if (row >= 0 && row < total) moving.push_back(static_cast<std::size_t>(row));
  }
  if (moving.empty()) return;
  const std::size_t current = playlist_->currentIndex();
  const std::string playing = playlist_->hasCurrent() ? playlist_->at(current) : std::string();
  int before = 0;
  for (std::size_t row : moving) {
    if (static_cast<int>(row) < at) ++before;
  }
  std::vector<std::string> taken;
  taken.reserve(moving.size());
  for (std::size_t row : moving) taken.push_back(items[row]);
  for (auto it = moving.rbegin(); it != moving.rend(); ++it) {
    items.erase(items.begin() + static_cast<long>(*it));
  }
  int target = at - before;
  if (target < 0) target = 0;
  if (static_cast<std::size_t>(target) > items.size()) target = static_cast<int>(items.size());
  items.insert(items.begin() + target, taken.begin(), taken.end());

  std::size_t nextCurrent = static_cast<std::size_t>(target);
  if (!playing.empty()) {
    const auto found = std::find(items.begin(), items.end(), playing);
    if (found != items.end()) {
      nextCurrent = static_cast<std::size_t>(found - items.begin());
    }
  }
  playlist_->setItems(std::move(items), playing.empty() ? wamp::Playlist::kNone : nextCurrent);
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
}

void PlaylistController::moveSelectedRows(int direction) {
  if (list_ == nullptr || direction == 0 || playlist_->empty()) return;
  QList<int> rows;
  for (QListWidgetItem* item : list_->selectedItems()) rows.append(list_->row(item));
  if (rows.isEmpty()) {
    const int current = list_->currentRow();
    if (current < 0) return;
    rows.append(current);
  }
  std::sort(rows.begin(), rows.end());
  if (direction < 0) {
    if (rows.first() <= 0) return;
    movePlaylistRows(rows, rows.first() - 1);
  } else {
    if (rows.last() >= list_->count() - 1) return;
    movePlaylistRows(rows, rows.last() + 2);
  }
}

void PlaylistController::openSelectedFolder() {
  if (list_ == nullptr) return;
  QList<int> rows;
  for (QListWidgetItem* item : list_->selectedItems()) rows.append(list_->row(item));
  if (rows.isEmpty()) {
    const int current = list_->currentRow();
    if (current >= 0) rows.append(current);
  }
  if (rows.isEmpty()) {
    w_->statusBar()->showMessage(MainWindow::tr("Nenhuma faixa selecionada"), 3000);
    return;
  }
  const int row = rows.first();
  if (row < 0 || static_cast<std::size_t>(row) >= playlist_->size()) return;
  const QString folder =
      QFileInfo(QString::fromStdString(playlist_->at(static_cast<std::size_t>(row))))
          .absolutePath();
  if (folder.isEmpty() || !QDesktopServices::openUrl(QUrl::fromLocalFile(folder))) {
    w_->statusBar()->showMessage(MainWindow::tr("Não foi possível abrir a pasta"), 3000);
  }
}

void PlaylistController::removeSelected() {
  const QList<QListWidgetItem*> selected = list_->selectedItems();
  if (selected.isEmpty()) return;
  std::vector<std::size_t> rows;
  rows.reserve(static_cast<std::size_t>(selected.size()));
  for (QListWidgetItem* item : selected) rows.push_back(static_cast<std::size_t>(list_->row(item)));
  std::sort(rows.rbegin(), rows.rend());
  for (std::size_t row : rows) playlist_->removeAt(row);
  playlistDirty_ = true;
  rebuildPlaylist();
  w_->updateNextUp();
}

void PlaylistController::rebuildPlaylist() {
  if (list_ == nullptr) return;
  const bool hasCurrent = playlist_->hasCurrent();
  const std::size_t current = hasCurrent ? playlist_->currentIndex() : wamp::Playlist::kNone;
  // Reconstruir não pode perder rolagem nem seleção (itens 5/50): o drop e o rebuild
  // agendado preservam os dois; o estado da seleção continua valendo mesmo sem foco.
  const int scrollV = list_->verticalScrollBar()->value();
  const int scrollH = list_->horizontalScrollBar()->value();
  std::set<std::string> selectedPaths;
  for (const QListWidgetItem* item : list_->selectedItems()) {
    selectedPaths.insert(item->data(Qt::UserRole).toString().toStdString());
  }
  list_->clear();
  for (std::size_t i = 0; i < playlist_->size(); ++i) {
    const std::string& path = playlist_->at(i);
    auto* item = new QListWidgetItem(w_->rowLabel(path, i == current), list_);
    item->setData(kMissingRole, w_->missingFiles_.count(path) != 0);
    item->setData(Qt::UserRole, QString::fromStdString(path));
    item->setData(kDurationRole, w_->durationText(path));
    item->setToolTip(QString::fromStdString(path));
    if (selectedPaths.count(path) != 0) item->setSelected(true);
  }
  if (playlist_->hasCurrent()) {
    const int row = static_cast<int>(playlist_->currentIndex());
    if (row >= 0 && row < list_->count()) {
      list_->selectionModel()->setCurrentIndex(list_->model()->index(row, 0),
                                               QItemSelectionModel::NoUpdate);
    }
  }
  delegate_->setTrackCount(static_cast<int>(playlist_->size()));
  w_->queueController_->refreshQueue();
  w_->playlistButton_->setToolTip(MainWindow::tr("Playlist (%1 faixas)").arg(playlist_->size()));
  list_->verticalScrollBar()->setValue(scrollV);
  list_->horizontalScrollBar()->setValue(scrollH);
  QTimer::singleShot(0, list_, [list = list_, scrollV, scrollH] {
    if (list == nullptr) return;
    list->verticalScrollBar()->setValue(scrollV);
    list->horizontalScrollBar()->setValue(scrollH);
  });
}

void PlaylistController::applyPlaylistMode() {
  if (playlistPanel_ == nullptr || playlistWindow_ == nullptr) return;
  if (playlistIntegrated()) {
    if (playlistWindow_->isVisible()) playlistWindow_->hide();
    if (playlistPanel_->parentWidget() != w_) playlistPanel_->setParent(w_);
    if (w_->mainLayout_ != nullptr && w_->mainLayout_->indexOf(playlistPanel_) < 0) {
      // Stretch 1: o espaço extra da janela é da lista, nunca do bloco do display.
      w_->mainLayout_->addWidget(playlistPanel_, 1);
    }
    playlistPanel_->setVisible(playlistOpen_);
  } else {
    if (w_->mainLayout_ != nullptr) w_->mainLayout_->removeWidget(playlistPanel_);
    if (playlistPanel_->parentWidget() != playlistWindow_) {
      playlistPanel_->setParent(playlistWindow_);
      if (auto* windowLayout = qobject_cast<QVBoxLayout*>(playlistWindow_->layout())) {
        windowLayout->addWidget(playlistPanel_);
      }
    }
    playlistPanel_->show();
  }
}

bool PlaylistController::playlistIntegrated() const { return playlistMode_ != QLatin1String("externa"); }

void PlaylistController::setPlaylistMode(const QString& mode) {
  const QString wanted =
      mode == QLatin1String("externa") ? QStringLiteral("externa") : QStringLiteral("integrada");
  if (wanted == playlistMode_) return;
  // Guarda a altura do painel antes de trocar de dono.
  if (playlistIntegrated() && playlistOpen_ && w_->height() > w_->compactHeight_) {
    integratedHeight_ = std::clamp(w_->height() - w_->compactHeight_, 160, 900);
  }
  playlistMode_ = wanted;
  applyPlaylistMode();
  setPlaylistVisible(playlistOpen_);
  w_->saveSettings();
}

void PlaylistController::setPlaylistVisible(bool visible) {
  if (playlistPanel_ == nullptr || playlistWindow_ == nullptr) return;
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("setPlaylistVisible(%d) entrada: modo=%s altura=%d", visible ? 1 : 0,
          qPrintable(playlistMode_), w_->height());
  }
  playlistOpen_ = visible;
  // O botão reflete o estado; emitir toggled aqui chamaria este método de novo.
  const QSignalBlocker blocker(w_->playlistButton_);
  w_->playlistButton_->setChecked(visible);

  // Piso de altura (decisão do usuário): com a lista integrada e aberta, o mínimo é o
  // DOBRO do compacto — garante que display+transporte nunca sejam espremidos por uma
  // sobra de layout/compositor. Fechada (ou em janela externa), o piso volta a ser o
  // player sozinho. Fixar máximo nunca: era o que impedia redimensionar depois.
  w_->setMinimumHeight(playlistIntegrated() && visible ? w_->compactHeight_ * 2 : w_->compactHeight_);
  w_->setMaximumHeight(QWIDGETSIZE_MAX);

  if (playlistIntegrated()) {
    // Padrão: a lista é painel da principal e a janela cresce para baixo.
    if (visible) {
      playlistPanel_->show();
      w_->resize(w_->width(), w_->compactHeight_ + integratedHeight_);
    } else {
      if (w_->height() > w_->compactHeight_) {
        integratedHeight_ = std::clamp(w_->height() - w_->compactHeight_, 160, 900);
      }
      playlistPanel_->hide();
      w_->resize(w_->width(), w_->compactHeight_);
    }
  } else if (visible) {
    // Janela própria (preparada para o porte de Windows). O handle é criado só agora: se a
    // principal já estiver mapeada, o Qt envia o xdg_toplevel.set_parent junto com o
    // mapeamento e o KWin trata a janela como dependente.
    auto showExternal = [this] {
      if (playlistWindow_->windowHandle() == nullptr) playlistWindow_->createWinId();
      if (playlistWindow_->windowHandle() != nullptr && w_->windowHandle() != nullptr) {
        playlistWindow_->windowHandle()->setTransientParent(w_->windowHandle());
      }
      playlistWindow_->show();
      if (playlistWindow_->windowHandle() != nullptr && w_->windowHandle() != nullptr) {
        playlistWindow_->windowHandle()->setTransientParent(w_->windowHandle());
      }
      playlistWindow_->raise();
      playlistWindow_->activateWindow();
    };
    if (windowPositionSupported()) {
      showExternal();
    } else {
      // Wayland: mapear no mesmo ciclo em que o painel muda de dono deixa a janela saindo
      // sem o set_parent (o KWin a trata como independente). Um ciclo de espera resolve,
      // e é o mesmo remédio da abertura inicial.
      QTimer::singleShot(200, w_, showExternal);
    }
  } else {
    playlistWindow_->hide();
  }

  // Modo externo nunca deixa a principal esticada: a lista está na outra janela.
  if (!playlistIntegrated() && w_->height() != w_->compactHeight_) w_->resize(w_->width(), w_->compactHeight_);

  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("setPlaylistVisible(%d) saída: altura=%d", visible ? 1 : 0, w_->height());
    qInfo("janelas: modo=%s playlist visivel=%d principal=%dx%d", qPrintable(playlistMode_),
          playlistOpen_ ? 1 : 0, w_->width(), w_->height());
  }
  w_->saveSettings();
}

void PlaylistController::appendToPlaylist(const QStringList& paths) {
  if (playlist_ == nullptr || paths.isEmpty()) return;

  // "Adicionar à playlist" é ação explícita: re-adicionar o que já está lá só cria
  // linha repetida na tela (o mesmo caminho duas vezes não é uma faixa a mais).
  std::vector<std::string> items = playlist_->items();
  std::set<std::string> known(items.begin(), items.end());
  std::vector<std::string> addedPaths;
  addedPaths.reserve(static_cast<std::size_t>(paths.size()));
  int added = 0;
  int skipped = 0;
  for (const QString& path : paths) {
    const std::string native = path.toStdString();
    if (!known.insert(native).second) {
      ++skipped;
      continue;
    }
    items.push_back(native);
    addedPaths.push_back(native);
    ++added;
  }

  if (added == 0) {
    w_->statusBar()->showMessage(skipped == 1
                                 ? MainWindow::tr("A faixa já está na playlist")
                                 : MainWindow::tr("As %1 faixas já estão na playlist").arg(skipped),
                             4000);
    return;
  }

  playlist_->setItems(items, playlist_->currentIndex());
  playlistDirty_ = true;
  const std::vector<std::string> missing = w_->missesFor(addedPaths);
  w_->metadataTotal_ += missing.size();
  if (w_->scanner_ != nullptr) w_->scanner_->enqueueAll(missing);
  w_->updateMetadataStatus();
  rebuildPlaylist();
  w_->updateNextUp();
  w_->refresh();
  w_->startReading();
  w_->statusBar()->showMessage(
      skipped == 0
          ? MainWindow::tr("%1 faixa(s) adicionada(s) ao fim da playlist").arg(added)
          : MainWindow::tr("%1 faixa(s) adicionada(s); %2 já estavam na playlist").arg(added).arg(skipped),
      4000);
}

void PlaylistController::addPaths(const QStringList& paths) {
  // Playlist dentro do que foi solto/aberto é lida como lista, não como áudio.
  QStringList playlists;
  QStringList plain;
  QStringList unsupported;
  for (const QString& path : paths) {
    const QFileInfo info(path);
    if (info.isFile() && isPlaylistFile(path)) playlists.append(path);
    else if (info.isFile() && !isAudioFile(path)) unsupported.append(path);
    else plain.append(path);
  }

  // Um arquivo solto pode ser áudio num contêiner fora da lista: pergunta ao FFmpeg.
  // Em lote isso custaria uma abertura por arquivo — aí a lista branca resolve.
  if (unsupported.size() == 1 && paths.size() == 1 &&
      wamp::probeAudioOnly(unsupported.front().toStdString())) {
    plain.append(unsupported.takeFirst());
  }
  int playlistFailures = 0;
  for (const QString& file : playlists) {
    std::string error;
    if (!w_->appendPlaylistFile(file, &error)) {
      ++playlistFailures;
      w_->statusBar()->showMessage(QString::fromStdString(error), 6000);
    }
  }

  // Pastas são varridas antes de entrar na lista: um item de pasta não tem o que tocar.
  int folders = 0;
  int ignored = 0;
  const QStringList files = expandAudioPaths(plain, &folders, &ignored);
  if (files.isEmpty()) {
    if (!playlists.isEmpty()) {
      if (playlistFailures == 0) setPlaylistVisible(true);
      return;
    }
    if (!unsupported.isEmpty()) {
      // Arrastar 200 arquivos não pode virar 200 avisos: em lote, filtra em silêncio.
      if (paths.size() == 1) {
        w_->warnUnsupportedPath(unsupported.front());
      } else {
        w_->statusBar()->showMessage(
            MainWindow::tr("%1 arquivo(s) não suportado(s) ignorado(s)").arg(unsupported.size()),
            6000);
      }
      return;
    }
    w_->statusBar()->showMessage(
        folders > 0 ? MainWindow::tr("Nenhum arquivo de áudio nesta(s) pasta(s)")
                    : MainWindow::tr("Nada para adicionar"),
        6000);
    return;
  }

  std::vector<std::string> native;
  native.reserve(static_cast<std::size_t>(files.size()));
  for (const QString& path : files) native.push_back(path.toStdString());

  const std::vector<std::string> missing = w_->missesFor(native);
  const std::size_t first = playlist_->addAll(native);
  playlistDirty_ = true;
  w_->metadataTotal_ += missing.size();
  w_->scanner_->enqueueAll(missing);
  w_->updateMetadataStatus();
  rebuildPlaylist();
  w_->startReading();

  // Ao importar mais de uma faixa, mostra a lista: é onde o usuário vai rearrumar.
  if (!playlistAutoShown_ && playlist_->size() > 1) {
    playlistAutoShown_ = true;
    setPlaylistVisible(true);
  }

  // Organizar a lista não deve começar a tocar: a primeira faixa só é carregada,
  // em pausa, para a janela já mostrar o que foi adicionado.
  QString note;
  if (folders > 0) {
    note = MainWindow::tr("%1 arquivo(s) de %2 pasta(s)").arg(files.size()).arg(folders);
  }
  ignored += unsupported.size();
  if (ignored > 0) {
    if (!note.isEmpty()) note += MainWindow::tr(" • ");
    note += MainWindow::tr("%1 ignorado(s)").arg(ignored);
  }

  if (first != wamp::Playlist::kNone && w_->engine_->state() != wamp::PlaybackState::Playing &&
      !playlist_->hasCurrent()) {
    playlist_->setCurrent(first);
    w_->openPath(QString::fromStdString(playlist_->at(first)), false);
    list_->setCurrentRow(static_cast<int>(first));
    const QString loaded = MainWindow::tr("Faixa carregada em pausa — Play para ouvir");
    w_->statusBar()->showMessage(note.isEmpty() ? loaded : loaded + MainWindow::tr(" • ") + note, 6000);
  } else if (!note.isEmpty()) {
    w_->statusBar()->showMessage(note, 6000);
  }
}
