#include "round_button.h"

#include "theme.h"

#include <QPainter>
#include <QRadialGradient>
#include <QPaintEvent>

#include <cmath>

namespace wamp::ui {
namespace {

}  // namespace

RoundButton::RoundButton(QWidget* parent) : QAbstractButton(parent) {
  setCursor(Qt::PointingHandCursor);
  setFocusPolicy(Qt::TabFocus);
}

QSize RoundButton::sizeHint() const { return QSize(30, 30); }

void RoundButton::setGlyph(GlyphPainter painter) {
  glyph_ = std::move(painter);
  update();
}

void RoundButton::paintEvent(QPaintEvent* /*event*/) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);

  const double diameter = std::min(width(), height()) - 1.0;
  const QRectF circle((width() - diameter) / 2.0, (height() - diameter) / 2.0, diameter,
                      diameter);

  const Theme& th = activeTheme();
  QColor fill(th.controlBg);
  if (isChecked()) {
    fill = th.controlCheckedBg;
  } else if (isDown()) {
    fill = th.controlPressed;
  } else if (underMouse()) {
    fill = th.controlHover;
  }

  // Sem anel: o relevo vem da própria cor de preenchimento. Três camadas, todas derivadas
  // dela, dão a sensação de superfície curva: sombra deslocada embaixo/direita, gradiente
  // mais contrastado e um arco de luz no canto de cima/esquerda. Pressionado, a luz troca de
  // lado — é o que faz o clique "afundar" sem trocar de cor.
  const bool pressed = isDown();
  {
    QColor shadow(0, 0, 0, 90);
    QRadialGradient drop(circle.center() + QPointF(diameter * 0.05, diameter * 0.12),
                         diameter * 0.80);
    drop.setColorAt(0.0, shadow);
    drop.setColorAt(0.75, shadow);
    drop.setColorAt(1.0, QColor(0, 0, 0, 0));
    painter.setPen(Qt::NoPen);
    painter.setBrush(drop);
    painter.drawEllipse(circle.translated(pressed ? 0.0 : 0.5, pressed ? 0.0 : 1.0));
  }
  const QPointF lightAt = pressed ? circle.center() + QPointF(0.0, diameter * 0.22)
                                  : circle.center() - QPointF(diameter * 0.10, diameter * 0.26);
  QRadialGradient shade(lightAt, diameter * 1.15);
  shade.setColorAt(0.0, fill.lighter(pressed ? 106 : 142));
  shade.setColorAt(0.55, fill);
  shade.setColorAt(1.0, fill.darker(pressed ? 108 : 132));
  painter.setPen(Qt::NoPen);
  painter.setBrush(shade);
  painter.drawEllipse(circle);

  // Arco de luz: 1,5 px de espessura, uns 80° no canto iluminado. Curto de propósito — arco
  // inteiro viraria anel, que é justamente o que o botão não deve parecer ter.
  {
    const double inset = std::max(1.0, diameter * 0.06);
    const QRectF arcRect = circle.adjusted(inset, inset, -inset, -inset);
    QPen light(fill.lighter(pressed ? 118 : 170));
    light.setWidthF(std::max(1.0, diameter * 0.055));
    light.setCapStyle(Qt::RoundCap);
    painter.setPen(light);
    painter.setBrush(Qt::NoBrush);
    const int start = pressed ? 285 : 105;
    painter.drawArc(arcRect, start * 16, (pressed ? 70 : 80) * 16);
  }

  // O glifo é pintado direto no quadrado centrado no círculo: passar por QIcon custava
  // um deslocamento de meio pixel que aparecia em 28 px.
  const double side = diameter * 0.62;
  const QRectF target(circle.center().x() - side / 2.0, circle.center().y() - side / 2.0, side,
                      side);
  if (glyph_) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    glyph_(painter, target, isChecked() ? th.accent : th.windowText);
    painter.restore();
  } else if (!text().isEmpty()) {
    QFont font = this->font();
    font.setBold(true);
    font.setPointSizeF(std::max(7.0, font.pointSizeF() - 1.0));
    painter.setFont(font);
    painter.setPen(isChecked() ? th.accent : th.windowText);
    painter.drawText(circle, Qt::AlignCenter, text());
  }
}

}  // namespace wamp::ui
