// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
//
// Integração com a barra de tarefas do Windows: botões de mídia na miniatura da janela
// e o recorte da capa do álbum na mesma miniatura. Fora do Windows tudo vira no-op.

#pragma once

#include <QRect>
#include <QString>

#include <memory>

class QWidget;

namespace wamp::ui {

class WindowsTaskbar {
 public:
  enum Button { Previous = 1, PlayPause = 2, Next = 3 };

  WindowsTaskbar();
  ~WindowsTaskbar();
  WindowsTaskbar(const WindowsTaskbar&) = delete;
  WindowsTaskbar& operator=(const WindowsTaskbar&) = delete;

  /// Cria os botões de mídia na miniatura da janela. Idempotente por janela; chame
  /// depois que a janela já tem HWND (por exemplo no primeiro show).
  void attach(QWidget* window, const QString& previousTip, const QString& playTip,
              const QString& pauseTip, const QString& nextTip);

  /// Alterna o ícone/dica do botão do meio entre Reproduzir e Pausar.
  void setPlaying(bool playing);

  /// Recorta a miniatura para o retângulo (coordenadas cliente) — a capa do álbum.
  /// Um QRect nulo tira o recorte.
  void setThumbnailClip(const QRect& clientRect);

  /// Devolve o botão clicado (Previous/PlayPause/Next), ou 0 se o WM_COMMAND não veio
  /// da miniatura.
  int clickedButton(unsigned int wParam) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace wamp::ui
