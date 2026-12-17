#include "bookmark_dialog.h"

#include <QAbstractItemView>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace wamp::ui {

BookmarkDialog::BookmarkDialog(QVector<Bookmark>* bookmarks, QWidget* parent)
    : QDialog(parent), bookmarks_(bookmarks) {
  setWindowTitle(tr("Marcadores"));
  resize(540, 360);

  auto* layout = new QVBoxLayout(this);
  counter_ = new QLabel(this);
  layout->addWidget(counter_);

  list_ = new QListWidget(this);
  list_->setSelectionMode(QAbstractItemView::SingleSelection);
  list_->setAlternatingRowColors(true);
  layout->addWidget(list_, 1);

  auto* buttons = new QHBoxLayout();
  jump_ = new QPushButton(tr("Ir para"), this);
  remove_ = new QPushButton(tr("Remover"), this);
  auto* close = new QPushButton(tr("Fechar"), this);
  buttons->addWidget(jump_);
  buttons->addWidget(remove_);
  buttons->addStretch(1);
  buttons->addWidget(close);
  layout->addLayout(buttons);

  connect(list_, &QListWidget::currentRowChanged, this, [this](int) { updateButtons(); });
  connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem*) { jumpToCurrent(); });
  connect(list_, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { jumpToCurrent(); });
  connect(jump_, &QPushButton::clicked, this, &BookmarkDialog::jumpToCurrent);
  connect(remove_, &QPushButton::clicked, this, &BookmarkDialog::removeCurrent);
  connect(close, &QPushButton::clicked, this, &QDialog::reject);
  remove_->setShortcut(QKeySequence::Delete);
  jump_->setDefault(true);

  refresh();
  list_->setFocus(Qt::OtherFocusReason);
}

void BookmarkDialog::refresh(int selectRow) {
  list_->blockSignals(true);
  list_->clear();
  if (bookmarks_ != nullptr) {
    for (int i = 0; i < bookmarks_->size(); ++i) {
      const Bookmark& bookmark = bookmarks_->at(i);
      QString title = bookmark.title;
      if (title.isEmpty()) title = QFileInfo(bookmark.path).fileName();
      auto* item = new QListWidgetItem(
          QStringLiteral("%1  -  %2").arg(title, formatBookmarkTime(bookmark.positionMs)));
      item->setData(Qt::UserRole, i);
      item->setToolTip(bookmark.path);
      list_->addItem(item);
    }
  }
  if (list_->count() > 0) {
    int row = selectRow;
    if (row < 0) row = 0;
    if (row >= list_->count()) row = list_->count() - 1;
    list_->setCurrentRow(row);
  }
  list_->blockSignals(false);
  updateButtons();
}

void BookmarkDialog::updateButtons() {
  const bool hasSelection = list_->currentItem() != nullptr;
  if (jump_ != nullptr) jump_->setEnabled(hasSelection);
  if (remove_ != nullptr) remove_->setEnabled(hasSelection);
  if (counter_ != nullptr) {
    const int count = bookmarks_ == nullptr ? 0 : bookmarks_->size();
    counter_->setText(tr("Marcadores: %1").arg(count));
  }
}

void BookmarkDialog::jumpToCurrent() {
  QListWidgetItem* item = list_->currentItem();
  if (item == nullptr || bookmarks_ == nullptr) return;
  const int index = item->data(Qt::UserRole).toInt();
  if (index < 0 || index >= bookmarks_->size()) return;
  const Bookmark& bookmark = bookmarks_->at(index);
  jumpPath_ = bookmark.path;
  jumpPositionMs_ = bookmark.positionMs;
  accept();
}

void BookmarkDialog::removeCurrent() {
  QListWidgetItem* item = list_->currentItem();
  if (item == nullptr || bookmarks_ == nullptr) return;
  const int index = item->data(Qt::UserRole).toInt();
  if (index < 0 || index >= bookmarks_->size()) return;
  bookmarks_->removeAt(index);
  changed_ = true;
  refresh(index);
}

}  // namespace wamp::ui
