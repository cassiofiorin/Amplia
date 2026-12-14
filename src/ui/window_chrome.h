// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
//
// Chrome próprio para as janelas auxiliares no Windows: diálogos, Biblioteca e
// Playlist externa deixam de usar a moldura nativa e passam a ter a mesma barra de
// título da janela principal.

#ifndef AMPLIA_UI_WINDOW_CHROME_H
#define AMPLIA_UI_WINDOW_CHROME_H

#include <QRect>

class QWidget;

namespace wamp::ui {

/// Instala o filtro global uma vez, depois do QApplication existir. No Linux não faz nada.
void installFramelessWindowChrome();

/// Prepara o chrome de uma janela auxiliar antes de posicioná-la (usado ao restaurar a
/// geometria nativa). Idempotente; a partir daí o filtro global não soma a barra de novo.
void prepareAuxiliaryChrome(QWidget* window);

/// Retângulo ajustado ao encaixe magnético mais próximo (bordas da área de trabalho e das
/// janelas irmãs). Devolve `rect` sem mudanças quando nenhum alvo está dentro do limiar.
QRect snapAuxiliaryWindowRect(QWidget* moving, const QRect& rect);

/// Trata o WM_NCCALCSIZE de uma janela sem moldura. Quando a janela está maximizada, o
/// Windows estende o retângulo externo por cima da borda invisível; sem descontar essa
/// borda o cliente (e a barra de título própria) fica cortado. Fora do Windows não faz nada.
bool adjustFramelessMaximizedClient(void* windowHandle, unsigned int wParam, void* lParam);

}  // namespace wamp::ui

#endif
