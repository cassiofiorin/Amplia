// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
//
// Chrome próprio para as janelas auxiliares no Windows: diálogos, Biblioteca e
// Playlist externa deixam de usar a moldura nativa e passam a ter a mesma barra de
// título da janela principal.

#ifndef AMPLIA_UI_WINDOW_CHROME_H
#define AMPLIA_UI_WINDOW_CHROME_H

namespace wamp::ui {

/// Instala o filtro global uma vez, depois do QApplication existir. No Linux não faz nada.
void installFramelessWindowChrome();

}  // namespace wamp::ui

#endif
