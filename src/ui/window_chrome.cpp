// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.

#include "window_chrome.h"

#include "title_bar.h"

#include <QApplication>
#include <QAbstractNativeEventFilter>
#include <QEvent>
#include <QLayout>
#include <QList>
#include <QMainWindow>
#include <QDialog>
#include <QMargins>
#include <QWidget>

#include <algorithm>
#include <cmath>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace wamp::ui {

namespace {

#if defined(Q_OS_WIN)

constexpr int kChromeHeight = 30;
constexpr int kResizeEdge = 6;

// A espessura da borda invisível usada pelo Windows em janelas maximizadas. Em vez de
// chamar GetSystemMetricsForDpi/GetDpiForWindow direto (SDK antigo não declara), resolve
// as funções em tempo de execução e cai para as métricas clássicas se não existirem.
void maximizedFrameThickness(HWND hwnd, int* frameX, int* frameY) {
  UINT dpi = 96;
  int x = GetSystemMetrics(SM_CXFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
  int y = GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
  if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    using GetMetricsForDpiFn = int(WINAPI*)(int, UINT);
    auto getDpi = reinterpret_cast<GetDpiForWindowFn>(
        GetProcAddress(user32, "GetDpiForWindow"));
    auto getMetrics = reinterpret_cast<GetMetricsForDpiFn>(
        GetProcAddress(user32, "GetSystemMetricsForDpi"));
    if (getDpi != nullptr) dpi = getDpi(hwnd);
    if (getMetrics != nullptr) {
      x = getMetrics(SM_CXFRAME, dpi) + getMetrics(SM_CXPADDEDBORDER, dpi);
      y = getMetrics(SM_CYFRAME, dpi) + getMetrics(SM_CXPADDEDBORDER, dpi);
    }
  }
  if (frameX != nullptr) *frameX = x;
  if (frameY != nullptr) *frameY = y;
}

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
  // WS_CAPTION pertence à moldura nativa: quando o Qt recria o HWND (setWindowFlag/
  // show depois de esconder), ela volta e desenha a borda branca ao redor do chrome.
  LONG_PTR wanted = style | WS_THICKFRAME;
  wanted &= ~(WS_MINIMIZEBOX | WS_CAPTION);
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

void installChrome(QWidget* w) {
  if (w == nullptr || w->property("ampliaAuxChrome").toBool() || !wantsChrome(w)) return;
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

// Encaixe magnético das janelas auxiliares: só a janela arrastada se move. As janelas
// irmãs e a área de trabalho servem de alvo para as bordas; o Aero Snap não age em janelas
// Qt::Tool, então isto cobre a playlist desacoplada e a Biblioteca.
bool snapAuxiliaryWindow(QWidget* moving, RECT* rect) {
  if (moving == nullptr || rect == nullptr) return false;
  const HWND hwnd = reinterpret_cast<HWND>(moving->winId());
  if (hwnd == nullptr) return false;

  const int threshold =
      std::max(6, static_cast<int>(std::lround(12.0 * moving->devicePixelRatioF())));
  QList<RECT> targets;
  MONITORINFO monitor{};
  monitor.cbSize = sizeof(monitor);
  if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &monitor) != 0) {
    targets.append(monitor.rcWork);
  }
  for (QWidget* top : QApplication::topLevelWidgets()) {
    if (top == nullptr || top == moving || !top->isVisible() || top->isMinimized()) continue;
    const bool isMain = qobject_cast<QMainWindow*>(top) != nullptr;
    const bool isAuxChrome = top->property("ampliaAuxChrome").toBool() &&
                             qobject_cast<QDialog*>(top) == nullptr;
    if (!isMain && !isAuxChrome) continue;
    RECT other{};
    if (GetWindowRect(reinterpret_cast<HWND>(top->winId()), &other) != 0) targets.append(other);
  }

  int bestDx = 0;
  int bestDy = 0;
  int bestX = threshold + 1;
  int bestY = threshold + 1;
  auto considerX = [&](int delta) {
    const int amount = std::abs(delta);
    if (amount <= threshold && amount < bestX) {
      bestX = amount;
      bestDx = delta;
    }
  };
  auto considerY = [&](int delta) {
    const int amount = std::abs(delta);
    if (amount <= threshold && amount < bestY) {
      bestY = amount;
      bestDy = delta;
    }
  };
  for (const RECT& target : targets) {
    considerX(target.left - rect->left);
    considerX(target.left - rect->right);
    considerX(target.right - rect->left);
    considerX(target.right - rect->right);
    considerY(target.top - rect->top);
    considerY(target.top - rect->bottom);
    considerY(target.bottom - rect->top);
    considerY(target.bottom - rect->bottom);
  }
  if (bestX > threshold && bestY > threshold) return false;
  if (bestX <= threshold) {
    rect->left += bestDx;
    rect->right += bestDx;
  }
  if (bestY <= threshold) {
    rect->top += bestDy;
    rect->bottom += bestDy;
  }
  return true;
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
    if (event->type() == QEvent::Show) {
      if (!w->property("ampliaAuxChrome").toBool() && wantsChrome(w)) {
        installChrome(w);
      } else if (w->property("ampliaAuxChrome").toBool()) {
        // O Qt pode recriar o HWND ao alternar Qt::Tool ou reexibir um diálogo; reaplica
        // o estilo sem moldura e o lugar da barra própria.
        const bool dialog = qobject_cast<QDialog*>(w) != nullptr;
        ensureResizeFrame(w, !dialog);
        if (auto* bar = w->findChild<TitleBar*>(QStringLiteral("ampliaTitleBar"),
                                                Qt::FindDirectChildrenOnly)) {
          bar->setGeometry(0, 0, w->width(), kChromeHeight);
          bar->show();
          bar->raise();
        }
      }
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
      adjustFramelessMaximizedClient(reinterpret_cast<void*>(msg->hwnd),
                                     static_cast<unsigned int>(msg->wParam),
                                     reinterpret_cast<void*>(msg->lParam));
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
    if (msg->message == WM_MOVING) {
      if (snapAuxiliaryWindow(w, reinterpret_cast<RECT*>(msg->lParam))) {
        *result = TRUE;
        return true;
      }
      return false;
    }
    if (msg->message == WM_NCHITTEST && !w->isMaximized() && !w->isFullScreen()) {
      RECT frame;
      POINT cursor{};
      if (GetWindowRect(reinterpret_cast<HWND>(w->winId()), &frame) != 0 &&
          GetCursorPos(&cursor) != 0) {
        const int x = cursor.x;
        const int y = cursor.y;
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

void prepareAuxiliaryChrome(QWidget* window) {
#if defined(Q_OS_WIN)
  installChrome(window);
#else
  Q_UNUSED(window);
#endif
}

bool adjustFramelessMaximizedClient(void* windowHandle, unsigned int wParam, void* lParam) {
#if defined(Q_OS_WIN)
  const HWND hwnd = static_cast<HWND>(windowHandle);
  if (hwnd == nullptr || lParam == nullptr || !IsZoomed(hwnd)) return false;
  RECT* rect = nullptr;
  if (wParam != 0) {
    rect = &reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0];
  } else {
    rect = reinterpret_cast<RECT*>(lParam);
  }
  if (rect == nullptr) return false;
  int frameX = 0;
  int frameY = 0;
  maximizedFrameThickness(hwnd, &frameX, &frameY);
  // A janela maximizada "clássica" é estendida além da área de trabalho; é essa extensão
  // que precisa ser descontada. A principal (WS_POPUP com WS_THICKFRAME) já é maximizada
  // exatamente na área de trabalho — nesse caso descontar a borda criaria uma faixa morta
  // de 8 px em volta do conteúdo.
  const HMONITOR monitor = MonitorFromRect(rect, MONITOR_DEFAULTTONEAREST);
  MONITORINFO monitorInfo{};
  monitorInfo.cbSize = sizeof(monitorInfo);
  if (monitor != nullptr && GetMonitorInfoW(monitor, &monitorInfo)) {
    const RECT& work = monitorInfo.rcWork;
    const bool extended = rect->left < work.left || rect->top < work.top ||
                          rect->right > work.right || rect->bottom > work.bottom;
    if (!extended) return false;
  }
  rect->left += frameX;
  rect->right -= frameX;
  rect->top += frameY;
  rect->bottom -= frameY;
  return true;
#else
  Q_UNUSED(windowHandle);
  Q_UNUSED(wParam);
  Q_UNUSED(lParam);
  return false;
#endif
}

QRect snapAuxiliaryWindowRect(QWidget* moving, const QRect& rect) {
#if defined(Q_OS_WIN)
  if (moving == nullptr || !rect.isValid()) return rect;
  RECT native{rect.left(), rect.top(), rect.left() + rect.width(),
              rect.top() + rect.height()};
  if (!snapAuxiliaryWindow(moving, &native)) return rect;
  return QRect(native.left, native.top, native.right - native.left, native.bottom - native.top);
#else
  Q_UNUSED(moving);
  return rect;
#endif
}

}  // namespace wamp::ui
