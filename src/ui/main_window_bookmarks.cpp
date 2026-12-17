#include "main_window_common.h"

#include "bookmark_dialog.h"

#include <algorithm>

using namespace wamp::ui::detail;

namespace {

QString titleForPath(const std::string& path,
                     const std::map<std::string, wamp::TrackInfo>& metadata) {
  const auto found = metadata.find(path);
  if (found != metadata.end() && !found->second.title.empty()) {
    if (!found->second.artist.empty()) {
      return QString::fromStdString(found->second.artist + " - " + found->second.title);
    }
    return QString::fromStdString(found->second.title);
  }
  return baseName(path);
}

/// Aceita mm:ss, h:mm:ss ou só segundos.
bool parseTimeText(const QString& text, std::int64_t* outMs) {
  const QString trimmed = text.trimmed();
  if (trimmed.isEmpty()) return false;
  const QStringList parts = trimmed.split(QLatin1Char(':'));
  if (parts.isEmpty() || parts.size() > 3) return false;
  qint64 totalSeconds = 0;
  for (int i = 0; i < parts.size(); ++i) {
    const QString& part = parts.at(i);
    bool ok = false;
    const qint64 value = part.toLongLong(&ok);
    if (!ok || value < 0) return false;
    if (i > 0 && value >= 60) return false;
    totalSeconds = totalSeconds * 60 + value;
    if (totalSeconds > 24 * 60 * 60) return false;
  }
  *outMs = totalSeconds * 1000;
  return true;
}

}  // namespace

void MainWindow::addBookmark() {
  const auto track = engine_->track();
  if (track.path.empty()) {
    statusBar()->showMessage(tr("Nenhuma faixa tocando para marcar"), 3000);
    return;
  }
  const QString path = QString::fromStdString(track.path);
  const std::int64_t positionMs = std::max<std::int64_t>(0, engine_->positionMs());
  for (const wamp::ui::Bookmark& bookmark : bookmarks_) {
    if (bookmark.path == path && bookmark.positionMs == positionMs) {
      statusBar()->showMessage(tr("Este ponto já está marcado"), 3000);
      return;
    }
  }

  wamp::ui::Bookmark bookmark;
  bookmark.path = path;
  bookmark.positionMs = positionMs;
  if (track.title.empty()) {
    bookmark.title = baseName(track.path);
  } else if (track.artist.empty()) {
    bookmark.title = QString::fromStdString(track.title);
  } else {
    bookmark.title = QString::fromStdString(track.artist + " - " + track.title);
  }
  bookmarks_.push_back(bookmark);
  if (!wamp::ui::saveBookmarks(bookmarks_)) {
    bookmarks_.pop_back();
    statusBar()->showMessage(tr("Não foi possível salvar o marcador"), 4000);
    return;
  }
  statusBar()->showMessage(
      tr("Marcador adicionado em %1").arg(wamp::ui::formatBookmarkTime(positionMs)), 3000);
}

void MainWindow::bookmarkSelectedPlaylistItems() {
  if (playlistController_->list_ == nullptr) return;
  QList<int> rows;
  for (QListWidgetItem* item : playlistController_->list_->selectedItems()) {
    rows.append(playlistController_->list_->row(item));
  }
  if (rows.isEmpty()) {
    const int current = playlistController_->list_->currentRow();
    if (current < 0) {
      statusBar()->showMessage(tr("Nenhuma faixa selecionada para marcar"), 3000);
      return;
    }
    rows.append(current);
  }
  std::sort(rows.begin(), rows.end());

  const int before = static_cast<int>(bookmarks_.size());
  for (int row : rows) {
    if (row < 0 || static_cast<std::size_t>(row) >= playlistController_->playlist_->size()) {
      continue;
    }
    const std::string path =
        playlistController_->playlist_->at(static_cast<std::size_t>(row));
    const QString qpath = QString::fromStdString(path);
    bool exists = false;
    for (const wamp::ui::Bookmark& bookmark : bookmarks_) {
      if (bookmark.path == qpath && bookmark.positionMs == 0) {
        exists = true;
        break;
      }
    }
    if (exists) continue;
    wamp::ui::Bookmark bookmark;
    bookmark.path = qpath;
    bookmark.title = titleForPath(path, metadata_);
    bookmark.positionMs = 0;
    bookmarks_.push_back(bookmark);
  }
  if (static_cast<int>(bookmarks_.size()) == before) {
    statusBar()->showMessage(tr("Nenhuma faixa nova para marcar"), 3000);
    return;
  }
  if (!wamp::ui::saveBookmarks(bookmarks_)) {
    bookmarks_.resize(before);
    statusBar()->showMessage(tr("Não foi possível salvar os marcadores"), 4000);
    return;
  }
  statusBar()->showMessage(
      tr("%1 faixa(s) marcada(s)").arg(static_cast<int>(bookmarks_.size()) - before), 3000);
}

void MainWindow::openBookmarks() {
  if (QApplication::activeModalWidget() != nullptr) return;
  wamp::ui::BookmarkDialog dialog(&bookmarks_, this);
  dialog.exec();
  if (dialog.changed() && !wamp::ui::saveBookmarks(bookmarks_)) {
    statusBar()->showMessage(tr("Não foi possível salvar os marcadores"), 4000);
  }
  if (!dialog.jumpPath().isEmpty()) {
    jumpToBookmark(dialog.jumpPath(), dialog.jumpPositionMs());
  }
}

void MainWindow::jumpToBookmark(const QString& path, std::int64_t positionMs) {
  if (path.isEmpty()) return;
  if (!openPath(path, true, false)) return;
  if (positionMs > 0) {
    const std::int64_t duration = engine_->durationMs();
    engine_->seek(duration > 0 ? std::min(positionMs, duration) : positionMs);
  }
  refresh();
}

void MainWindow::jumpToTime() {
  if (engine_->track().path.empty()) {
    statusBar()->showMessage(tr("Nenhuma faixa tocando"), 3000);
    return;
  }
  bool ok = false;
  const std::int64_t current = std::max<std::int64_t>(0, engine_->positionMs());
  const QString text = QInputDialog::getText(
      this, tr("Ir para o tempo"), tr("Tempo (mm:ss):"), QLineEdit::Normal,
      wamp::ui::formatBookmarkTime(current), &ok);
  if (!ok) return;
  std::int64_t targetMs = 0;
  if (!parseTimeText(text, &targetMs)) {
    statusBar()->showMessage(tr("Tempo inválido; use mm:ss"), 4000);
    return;
  }
  if (targetMs < 0) targetMs = 0;
  const std::int64_t duration = engine_->durationMs();
  if (duration > 0 && targetMs > duration) {
    statusBar()->showMessage(tr("Tempo além do fim da faixa"), 4000);
    return;
  }
  engine_->seek(targetMs);
  refresh();
}

void MainWindow::jumpToPercent(int percent) {
  if (engine_->track().path.empty()) {
    statusBar()->showMessage(tr("Nenhuma faixa tocando"), 3000);
    return;
  }
  const std::int64_t duration = engine_->durationMs();
  if (duration <= 0) {
    statusBar()->showMessage(tr("Duração desconhecida"), 3000);
    return;
  }
  const int clamped = std::clamp(percent, 0, 100);
  engine_->seek(duration * clamped / 100);
  refresh();
}
