// Controle de mídia do Windows: System Media Transport Controls (SMTC).
// É o equivalente ao MPRIS2 no Linux — a sobreposição de mídia, as teclas de
// multimídia e o SMTC do menu de volume.
#ifndef WAMP_SMTC_SERVER_H
#define WAMP_SMTC_SERVER_H

#include <memory>

#include "wamp/media_server.h"

namespace wamp {

/// `window` é o HWND da janela principal: no Windows desktop o SMTC é obtido por
/// janela (GetForWindow), não por "view".
std::unique_ptr<IMediaServer> makeSmtcServer(MediaHooks hooks, void* window);

}  // namespace wamp

#endif  // WAMP_SMTC_SERVER_H
