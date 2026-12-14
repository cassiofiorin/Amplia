// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.

#include "window_chrome.h"

#include "title_bar.h"

#include <QApplication>
#include <QAbstractNativeEventFilter>
#include <QEvent>
#include <QLayout>
#include <QMainWindow>
#include <QDialog>
#include <QMargins>
#include <QWidget>

#include <cmath>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace wamp::ui {

namespace {

#if defined(Q_OS_WIN)

constexpr int kChromeHeight = 30;
constexpr int kResizeEdge = 6;

bool wantsChrome(QWidget* w) {
  if (w == nullptr || !w->isWindow()) return false;
  if (qobject_cast<QMainWindow*>(w) != nullptr) return false;
  const Qt::WindowType type = w->windowType();
  if (type == Qt::Popup || type == Qt::ToolTip || type == Qt::SplashScreen ||
      type == Qt::Desktop) {
    return false;
  }
  // Mensagens nativas e seletores de arquivo têm barras próprias.
  if (w->inherits("QMessageBox") || w->inherits("QInputDialog") ||
      w->inherits("QFileDialog") || w->inherits("QColorDialog")) {
    return false;
  }
  return w->layout() != nullptr;
}

void ensureResizeFrame(QWidget* w, bool allowMaximize) {
  const HWND hwnd = reinterpret_cast<HWND>(w->winId());
  if (hwnd == nullptr) return;
  const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
  LONG_PTR wanted = style | WS_THICKFRAME;
  wanted &= ~WS_MINIMIZEBOX;
  if (allowMaximize) {
    wanted |= WS_MAXIMIZEBOX;
  } else {
    wanted &= ~WS_MAXIMIZEBOX;
  }
  if (wanted != style) {
    SetWindowLongPtrW(hwnd, GWL_STYLE, wanted);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  }
}

class ChromeFilter final : public QObject, public QAbstractNativeEventFilter {
 public:
  ChromeFilter() {
    qApp->installEventFilter(this);
    qApp->installNativeEventFilter(this);
  }

  bool eventFilter(QObject* watched, QEvent* event) override {
    auto* w = qobject_cast<QWidget*>(watched);
    if (w == nullptr || !w->isWindow()) return false;
    if (event->type() == QEvent::Show && !w->property("ampliaAuxChrome").toBool() &&
        wantsChrome(w)) {
      install(w);
    } else if (event->type() == QEvent::Resize &&
               w->property("ampliaAuxChrome").toBool()) {
      if (auto* bar = w->findChild<TitleBar*>(QStringLiteral("ampliaTitleBar"),
                                              Qt::FindDirectChildrenOnly)) {
        bar->setGeometry(0, 0, w->width(), kChromeHeight);
      }
    }
    return false;
  }

  bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override {
    if (eventType != QByteArrayLiteral("windows_generic_MSG") || message == nullptr) return false;
    MSG* msg = static_cast<MSG*>(message);
    QWidget* w = QWidget::find(reinterpret_cast<WId>(msg->hwnd));
    if (w == nullptr || !w->isWindow() || !w->property("ampliaAuxChrome").toBool()) return false;

    if (msg->message == WM_NCCALCSIZE) {
      *result = 0;
      return true;
    }
    if (msg->message == WM_NCACTIVATE) {
      // A janela é desenhada inteira pelo Qt; o DefWindowProc não deve pintar a moldura
      // clássica (que aparecia branca/cinza quando a janela ficava inativa).
      *result = 1;
      return true;
    }
    if (msg->message == WM_NCPAINT) {
      *result = 0;
      return true;
    }
    if (msg->message == WM_NCHITTEST && !w->isMaximized() && !w->isFullScreen()) {
      RECT frame;
      if (GetWindowRect(reinterpret_cast<HWND>(w->winId()), &frame) != 0) {
        const int x = static_cast<short>(LOWORD(msg->lParam));
        const int y = static_cast<short>(HIWORD(msg->lParam));
        const int edge = static_cast<int>(std::lround(kResizeEdge * w->devicePixelRatioF()));
        const bool left = x < frame.left + edge;
        const bool right = x >= frame.right - edge;
        const bool top = y < frame.top + edge;
        const bool bottom = y >= frame.bottom - edge;
        int hit = 0;
        if (top && left) hit = HTTOPLEFT;
        else if (top && right) hit = HTTOPRIGHT;
        else if (bottom && left) hit = HTBOTTOMLEFT;
        else if (bottom && right) hit = HTBOTTOMRIGHT;
        else if (left) hit = HTLEFT;
        else if (right) hit = HTRIGHT;
        else if (top) hit = HTTOP;
        else if (bottom) hit = HTBOTTOM;
        if (hit != 0) {
          *result = hit;
          return true;
        }
      }
    }
    return false;
  }

 private:
  static void install(QWidget* w) {
    w->setProperty("ampliaAuxChrome", true);

    auto* bar = new TitleBar(w);
    bar->setObjectName(QStringLiteral("ampliaTitleBar"));
    bar->setGeometry(0, 0, w->width(), kChromeHeight);

    if (QLayout* layout = w->layout()) {
      const QMargins margins = layout->contentsMargins();
      layout->setContentsMargins(margins.left(), margins.top() + kChromeHeight, margins.right(),
                                 margins.bottom());
    }

    // A barra propria so tem maximizar e fechar: minimizar fica de fora em todas as janelas
    // auxiliares. Dialogos escondem tambem o maximizar (ficam so com fechar).
    bar->setMinimizeVisible(false);
    const bool dialog = qobject_cast<QDialog*>(w) != nullptr;
    if (dialog) {
      bar->setMaximizeVisible(false);
    }

    if (w->minimumHeight() > 0) w->setMinimumHeight(w->minimumHeight() + kChromeHeight);
    if (w->maximumHeight() < QWIDGETSIZE_MAX) {
      w->setMaximumHeight(w->maximumHeight() + kChromeHeight);
    }
    w->resize(w->width(), w->height() + kChromeHeight);
    bar->show();
    bar->raise();
    ensureResizeFrame(w, !dialog);
  }
};

#endif

}  // namespace

void installFramelessWindowChrome() {
#if defined(Q_OS_WIN)
  static bool installed = false;
  if (installed) return;
  installed = true;
  new ChromeFilter();  // vive enquanto o QApplication existir
#endif
}

}  // namespace wamp::ui
