#pragma once

// Janela de marcadores: lista os pontos salvos, permite saltar para um deles ou
// removê-los. A persistência fica com o chamador (MainWindow::openBookmarks).

#include "bookmarks.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QListWidget;
class QPushButton;

namespace wamp::ui {

class BookmarkDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit BookmarkDialog(QVector<Bookmark>* bookmarks, QWidget* parent = nullptr);

  /// True se algum marcador foi removido nesta janela.
  bool changed() const { return changed_; }
  /// Preenchidos quando o usuário pede para ir a um marcador.
  QString jumpPath() const { return jumpPath_; }
  std::int64_t jumpPositionMs() const { return jumpPositionMs_; }

 private:
  void refresh(int selectRow = -1);
  void updateButtons();
  void jumpToCurrent();
  void removeCurrent();

  QVector<Bookmark>* bookmarks_ = nullptr;
  QListWidget* list_ = nullptr;
  QLabel* counter_ = nullptr;
  QPushButton* jump_ = nullptr;
  QPushButton* remove_ = nullptr;
  bool changed_ = false;
  QString jumpPath_;
  std::int64_t jumpPositionMs_ = 0;
};

}  // namespace wamp::ui
