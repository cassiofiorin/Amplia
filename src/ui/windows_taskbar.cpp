// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.

#include "windows_taskbar.h"

#include "icons.h"

#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QWidget>

#include <cwchar>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#endif

namespace wamp::ui {

struct WindowsTaskbar::Impl {
#if defined(Q_OS_WIN)
  HWND hwnd = nullptr;
  ITaskbarList3* taskbar = nullptr;
  int comRefs = 0;
  bool buttonsAdded = false;
  bool playing = false;
  HICON previousIcon = nullptr;
  HICON playIcon = nullptr;
  HICON pauseIcon = nullptr;
  HICON nextIcon = nullptr;
  QString previousTip;
  QString playTip;
  QString pauseTip;
  QString nextTip;
#endif
};

#if defined(Q_OS_WIN)
namespace {

HICON makeIcon(const QIcon& icon, int size) {
  const QImage image = icon.pixmap(size, size).toImage().convertToFormat(QImage::Format_ARGB32);
  return image.isNull() ? nullptr : image.toHICON();
}

void fillTip(THUMBBUTTON& button, const QString& tip) {
  const std::wstring wide = tip.toStdWString();
  wcsncpy_s(button.szTip, wide.c_str(), _TRUNCATE);
}

void fillButton(THUMBBUTTON& button, UINT id, HICON icon, const QString& tip) {
  button = {};
  button.iId = id;
  button.hIcon = icon;
  button.dwMask = THB_ICON | THB_TOOLTIP | THB_FLAGS;
  button.dwFlags = THBF_ENABLED;
  fillTip(button, tip);
}

}  // namespace
#endif

unsigned int taskbarButtonCreatedMessage() {
#if defined(Q_OS_WIN)
  static const UINT message = RegisterWindowMessageW(L"TaskbarButtonCreated");
  return message;
#else
  return 0;
#endif
}

WindowsTaskbar::WindowsTaskbar() : impl_(std::make_unique<Impl>()) {}

WindowsTaskbar::~WindowsTaskbar() {
#if defined(Q_OS_WIN)
  if (impl_->taskbar != nullptr) impl_->taskbar->Release();
  for (HICON icon : {impl_->previousIcon, impl_->playIcon, impl_->pauseIcon, impl_->nextIcon}) {
    if (icon != nullptr) DestroyIcon(icon);
  }
  while (impl_->comRefs > 0) {
    CoUninitialize();
    --impl_->comRefs;
  }
#endif
}

void WindowsTaskbar::attach(QWidget* window, const QString& previousTip, const QString& playTip,
                            const QString& pauseTip, const QString& nextTip, bool forceAdd) {
#if defined(Q_OS_WIN)
  if (window == nullptr) return;
  const HWND hwnd = reinterpret_cast<HWND>(window->winId());
  if (hwnd == nullptr) return;

  if (forceAdd && impl_->taskbar != nullptr) {
    // O Explorer recriou o botão da taskbar (reinício ou saída da bandeja). Um
    // objeto ITaskbarList3 antigo pode continuar devolvendo S_OK sem falar com a
    // nova barra; recriá-lo é mais seguro que reaproveitá-lo.
    impl_->taskbar->Release();
    impl_->taskbar = nullptr;
    impl_->buttonsAdded = false;
  }

  if (impl_->taskbar == nullptr) {
    if (impl_->comRefs == 0) {
      const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
      if (SUCCEEDED(init)) ++impl_->comRefs;
    }
    if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITaskbarList3, reinterpret_cast<void**>(&impl_->taskbar)))) {
      impl_->taskbar = nullptr;
      return;
    }
    if (FAILED(impl_->taskbar->HrInit())) {
      impl_->taskbar->Release();
      impl_->taskbar = nullptr;
      return;
    }
  }

  impl_->previousTip = previousTip;
  impl_->playTip = playTip;
  impl_->pauseTip = pauseTip;
  impl_->nextTip = nextTip;
  if (impl_->previousIcon == nullptr) impl_->previousIcon = makeIcon(previousIcon(), 32);
  if (impl_->playIcon == nullptr) impl_->playIcon = makeIcon(playIcon(), 32);
  if (impl_->pauseIcon == nullptr) impl_->pauseIcon = makeIcon(pauseIcon(), 32);
  if (impl_->nextIcon == nullptr) impl_->nextIcon = makeIcon(nextIcon(), 32);

  auto fillButtons = [this](THUMBBUTTON* buttons) {
    fillButton(buttons[0], Previous, impl_->previousIcon, impl_->previousTip);
    fillButton(buttons[1], PlayPause, impl_->playing ? impl_->pauseIcon : impl_->playIcon,
               impl_->playing ? impl_->pauseTip : impl_->playTip);
    fillButton(buttons[2], Next, impl_->nextIcon, impl_->nextTip);
  };

  if (forceAdd) impl_->buttonsAdded = false;
  if (impl_->buttonsAdded && impl_->hwnd == hwnd) {
    // O botão da taskbar é recriado quando a janela é escondida (ex.: bandeja) e
    // reaparece; a barra de miniaturas fica presa ao botão antigo. Atualizar primeiro
    // detecta o botão novo e, se falhar, volta a adicionar os botões.
    THUMBBUTTON buttons[3]{};
    fillButtons(buttons);
    if (SUCCEEDED(impl_->taskbar->ThumbBarUpdateButtons(hwnd, 3, buttons))) return;
    impl_->buttonsAdded = false;
  }

  THUMBBUTTON buttons[3]{};
  fillButtons(buttons);
  impl_->hwnd = hwnd;
  impl_->buttonsAdded = SUCCEEDED(impl_->taskbar->ThumbBarAddButtons(hwnd, 3, buttons));
#else
  Q_UNUSED(window);
  Q_UNUSED(previousTip);
  Q_UNUSED(playTip);
  Q_UNUSED(pauseTip);
  Q_UNUSED(nextTip);
#endif
}

void WindowsTaskbar::setPlaying(bool playing) {
#if defined(Q_OS_WIN)
  if (impl_->playing == playing) return;
  impl_->playing = playing;
  if (!impl_->buttonsAdded || impl_->taskbar == nullptr) return;
  THUMBBUTTON buttons[3]{};
  fillButton(buttons[0], Previous, impl_->previousIcon, impl_->previousTip);
  fillButton(buttons[1], PlayPause, playing ? impl_->pauseIcon : impl_->playIcon,
             playing ? impl_->pauseTip : impl_->playTip);
  fillButton(buttons[2], Next, impl_->nextIcon, impl_->nextTip);
  impl_->taskbar->ThumbBarUpdateButtons(impl_->hwnd, 3, buttons);
#else
  Q_UNUSED(playing);
#endif
}

int WindowsTaskbar::clickedButton(unsigned int wParam) const {
#if defined(Q_OS_WIN)
  if (HIWORD(wParam) != THBN_CLICKED) return 0;
  const int id = LOWORD(wParam);
  return (id == Previous || id == PlayPause || id == Next) ? id : 0;
#else
  Q_UNUSED(wParam);
  return 0;
#endif
}

}  // namespace wamp::ui
