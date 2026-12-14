// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
//
// Barra de título própria: substitui a moldura do sistema quando a janela é frameless
// (no Windows, para a identidade visual do chrome acompanhar o resto do app).
// Desenha fundo, ícone, título e os três botões; arrastar/maximizar vão pelo
// gerenciador de janelas (startSystemMove) para manter o snap nativo.

#ifndef AMPLIA_UI_TITLE_BAR_H
#define AMPLIA_UI_TITLE_BAR_H

#include <QAbstractButton>
#include <QWidget>

namespace wamp::ui {

/// Botão de janela (minimizar, maximizar/restaurar, fechar) com glifo desenhado por
/// QPainter: no título frameless não existe QStyle do sistema para emprestar.
class WindowButton final : public QAbstractButton {
  Q_OBJECT

 public:
  enum class Kind { Minimize, Maximize, Restore, Close };

  explicit WindowButton(Kind kind, QWidget* parent = nullptr);

  /// Maximizar vira restaurar (e vice-versa) quando o estado da janela muda.
  void setKind(Kind kind);
  Kind kind() const { return kind_; }

  QSize sizeHint() const override;

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  Kind kind_;
};

class TitleBar final : public QWidget {
  Q_OBJECT

 public:
  explicit TitleBar(QWidget* parent = nullptr);

  /// Repinta com a paleta ativa (troca de tema) e acerta o glifo de maximizar.
  void applyTheme();

  /// Janelas auxiliares (diálogos fixos) podem esconder controles que não fazem sentido.
  void setMinimizeVisible(bool visible);
  void setMaximizeVisible(bool visible);
  void setCloseVisible(bool visible);

  QSize sizeHint() const override;

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void mouseDoubleClickEvent(QMouseEvent* event) override;
  void changeEvent(QEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void toggleMaximize();
  void updateMaximizeGlyph();

  WindowButton* minimize_ = nullptr;
  WindowButton* maximize_ = nullptr;
  WindowButton* close_ = nullptr;
  bool maximizeAllowed_ = true;

  // Arrasto manual: só entra quando o gerenciador de janelas não aceita startSystemMove.
  bool dragging_ = false;
  QPoint dragOffset_;
};

}  // namespace wamp::ui

#endif
