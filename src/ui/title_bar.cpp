// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.

#include "title_bar.h"

#include "theme.h"
#include "window_chrome.h"

#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPixmap>
#include <QWindow>

#include <algorithm>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace wamp::ui {

WindowButton::WindowButton(Kind kind, QWidget* parent) : QAbstractButton(parent), kind_(kind) {
  setCursor(Qt::ArrowCursor);
  setFocusPolicy(Qt::NoFocus);
  setAttribute(Qt::WA_Hover, true);
}

void WindowButton::setKind(Kind kind) {
  if (kind_ == kind) return;
  kind_ = kind;
  update();
}

QSize WindowButton::sizeHint() const { return QSize(46, 30); }

void WindowButton::paintEvent(QPaintEvent* /*event*/) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);

  const Theme& th = activeTheme();
  const bool hover = underMouse();
  const bool down = isDown();

  // O fechar usa o vermelho do Windows (é o único que muda de cor no hover);
  // minimizar e maximizar usam os estados do tema, como os botões redondos.
  QColor fill;
  if (hover) fill = (kind_ == Kind::Close) ? QColor(196, 43, 28) : th.controlHover;
  if (down) fill = (kind_ == Kind::Close) ? QColor(160, 30, 20) : th.controlPressed;
  if (fill.isValid()) painter.fillRect(rect(), fill);

  const bool lightGlyph = (kind_ == Kind::Close) && (hover || down);
  const QColor ink = lightGlyph ? QColor(255, 255, 255) : th.windowText;

  QPen pen(ink, 1.2);
  pen.setCapStyle(Qt::RoundCap);
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);

  const QPointF c = QRectF(rect()).center();
  switch (kind_) {
    case Kind::Minimize:
      painter.drawLine(QPointF(c.x() - 5.0, c.y() + 4.0), QPointF(c.x() + 5.0, c.y() + 4.0));
      break;
    case Kind::Maximize:
      painter.drawRect(QRectF(c.x() - 5.0, c.y() - 5.0, 10.0, 10.0));
      break;
    case Kind::Restore: {
      // Retângulo de trás (só as linhas visíveis) e o da frente por cima.
      const QRectF back(c.x() - 3.0, c.y() - 5.0, 8.0, 8.0);
      const QRectF front(c.x() - 5.0, c.y() - 3.0, 8.0, 8.0);
      painter.drawLine(back.topLeft(), back.topRight());
      painter.drawLine(back.topRight(), back.bottomRight());
      painter.drawLine(back.bottomRight(), QPointF(front.right(), back.bottom()));
      painter.fillRect(front, fill.isValid() ? fill : th.windowBg);
      painter.drawRect(front);
      break;
    }
    case Kind::Close:
      painter.drawLine(QPointF(c.x() - 4.5, c.y() - 4.5), QPointF(c.x() + 4.5, c.y() + 4.5));
      painter.drawLine(QPointF(c.x() + 4.5, c.y() - 4.5), QPointF(c.x() - 4.5, c.y() + 4.5));
      break;
  }
}

TitleBar::TitleBar(QWidget* parent) : QWidget(parent) {
  // A barra cobre a largura inteira: pinta tudo, sem deixar o fundo da janela aparecer.
  setAttribute(Qt::WA_OpaquePaintEvent, true);
  setFixedHeight(30);

  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(0);
  row->addStretch(1);

  minimize_ = new WindowButton(WindowButton::Kind::Minimize, this);
  maximize_ = new WindowButton(WindowButton::Kind::Maximize, this);
  close_ = new WindowButton(WindowButton::Kind::Close, this);
  row->addWidget(minimize_);
  row->addWidget(maximize_);
  row->addWidget(close_);

  connect(minimize_, &QAbstractButton::clicked, this, [this] {
    if (QWidget* w = window()) w->showMinimized();
  });
  connect(maximize_, &QAbstractButton::clicked, this, [this] { toggleMaximize(); });
  connect(close_, &QAbstractButton::clicked, this, [this] {
    if (QWidget* w = window()) w->close();
  });

  // A janela avisa quando muda de estado (maximizada/restaurada) para o glifo acompanhar.
  if (QWidget* w = window()) w->installEventFilter(this);
}

QSize TitleBar::sizeHint() const { return QSize(0, 30); }

void TitleBar::applyTheme() {
  updateMaximizeGlyph();
  minimize_->update();
  close_->update();
  update();
}

void TitleBar::setMinimizeVisible(bool visible) {
  minimize_->setVisible(visible);
  update();
}

void TitleBar::setMaximizeVisible(bool visible) {
  maximizeAllowed_ = visible;
  maximize_->setVisible(visible);
  update();
}

void TitleBar::setCloseVisible(bool visible) {
  close_->setVisible(visible);
  update();
}

void TitleBar::updateMaximizeGlyph() {
  QWidget* w = window();
  const bool maximized = w != nullptr && w->isMaximized();
  maximize_->setKind(maximized ? WindowButton::Kind::Restore : WindowButton::Kind::Maximize);
}

void TitleBar::toggleMaximize() {
  QWidget* w = window();
  if (w == nullptr || !maximizeAllowed_) return;
  if (w->isMaximized()) {
    w->showNormal();
  } else {
    w->showMaximized();
  }
}

void TitleBar::paintEvent(QPaintEvent* /*event*/) {
  const Theme& th = activeTheme();
  QPainter painter(this);
  painter.fillRect(rect(), th.windowBg);

  // Linha de separação na base, no tom da moldura do tema.
  painter.fillRect(QRect(0, height() - 1, width(), 1), th.border);

  // Ícone (o mesmo da janela; no Windows cai no ícone embutido no exe quando não há
  // tema de ícones) e título, como no título nativo.
  int x = 10;
  const QPixmap icon = window() != nullptr ? window()->windowIcon().pixmap(16, 16) : QPixmap();
  if (!icon.isNull()) {
    painter.drawPixmap(x, (height() - icon.height()) / 2, icon);
    x += icon.width() + 8;
  }

  // O texto ocupa o espaço até o primeiro botão visível; a fonte do app fica em negrito
  // discreto.
  int rightEdge = width() - 8;
  for (QAbstractButton* button : {minimize_, maximize_, close_}) {
    if (button->isVisibleTo(this)) {
      rightEdge = button->geometry().left() - 8;
      break;
    }
  }
  QFont titleFont = font();
  titleFont.setBold(true);
  painter.setFont(titleFont);
  painter.setPen(th.windowText);
  const QRect textRect(x, 0, std::max(0, rightEdge - x), height());
  // No Windows o título da janela pode estar rolando para a taskbar; a barra própria
  // continua mostrando o nome completo guardado em `ampliaStaticTitle`.
  const QWidget* owner = window();
  QString title = owner != nullptr ? owner->windowTitle() : QString();
  if (owner != nullptr && owner->property("ampliaStaticTitle").isValid()) {
    title = owner->property("ampliaStaticTitle").toString();
  }
  painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                   title);
}

void TitleBar::mousePressEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton) {
    QWidget::mousePressEvent(event);
    return;
  }
  QWidget* w = window();
  if (w == nullptr) return;

#if defined(Q_OS_WIN)
  // Janelas auxiliares: o arrasto é manual para o encaixe magnético poder ajustar cada
  // passo (o movimento nativo do Windows não entrega WM_MOVING ao filtro do Qt aqui).
  if (w->property("ampliaAuxChrome").toBool() && !w->isMaximized() && !w->isFullScreen()) {
    POINT cursor{};
    RECT windowRect{};
    GetCursorPos(&cursor);
    GetWindowRect(reinterpret_cast<HWND>(w->winId()), &windowRect);
    dragging_ = true;
    dragOffset_ = QPoint(cursor.x - windowRect.left, cursor.y - windowRect.top);
    return;
  }
#endif

  // O gerenciador de janelas faz o arrasto (e o snap) quando a janela está maximizada.
  if (QWindow* handle = w->windowHandle()) {
    if (handle->startSystemMove()) return;
  }

  dragging_ = true;
  dragOffset_ = event->globalPosition().toPoint() - w->frameGeometry().topLeft();
}

void TitleBar::mouseMoveEvent(QMouseEvent* event) {
  if (!dragging_) {
    QWidget::mouseMoveEvent(event);
    return;
  }
  QWidget* w = window();
  if (w != nullptr) {
    QPoint target = event->globalPosition().toPoint() - dragOffset_;
#if defined(Q_OS_WIN)
    if (w->property("ampliaAuxChrome").toBool()) {
      const HWND hwnd = reinterpret_cast<HWND>(w->winId());
      POINT cursor{};
      RECT windowRect{};
      GetCursorPos(&cursor);
      GetWindowRect(hwnd, &windowRect);
      const QRect proposed(cursor.x - dragOffset_.x(), cursor.y - dragOffset_.y(),
                           windowRect.right - windowRect.left,
                           windowRect.bottom - windowRect.top);
      const QRect snapped = snapAuxiliaryWindowRect(w, proposed);
      SetWindowPos(hwnd, nullptr, snapped.left(), snapped.top(), 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      return;
    }
#endif
    w->move(target);
  }
}

void TitleBar::mouseReleaseEvent(QMouseEvent* event) {
  dragging_ = false;
  QWidget::mouseReleaseEvent(event);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton) {
    QWidget::mouseDoubleClickEvent(event);
    return;
  }
  toggleMaximize();
}

void TitleBar::changeEvent(QEvent* event) {
  if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) update();
  QWidget::changeEvent(event);
}

bool TitleBar::eventFilter(QObject* watched, QEvent* event) {
  if (watched == window() && event->type() == QEvent::WindowStateChange) updateMaximizeGlyph();
  return QWidget::eventFilter(watched, event);
}

}  // namespace wamp::ui
