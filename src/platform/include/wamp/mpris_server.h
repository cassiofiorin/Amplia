// Controle de mídia do sistema (MPRIS2) sobre sd-bus.
//
// A interface é publicada em /org/mpris/MediaPlayer2 com dois objetos D-Bus
// (org.mpris.MediaPlayer2 e org.mpris.MediaPlayer2.Player), como o protocolo
// exige. Tudo é feito com sd-bus (systemd) e não com QtDBus: o QtDBus não
// exportou as interfaces do jeito esperado neste runtime, e o sd-bus dá
// controle direto das propriedades e do bombeamento de mensagens.
#ifndef WAMP_MPRIS_SERVER_H
#define WAMP_MPRIS_SERVER_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <QString>

#include "wamp/media_server.h"
#include "wamp/types.h"

namespace wamp {

// Os mesmos ganchos do controle de mídia genérico; o nome fica por compatibilidade
// com o código e a documentação que já falam em MPRIS.
using MprisHooks = MediaHooks;

class MprisServer final {
 public:
  explicit MprisServer(MprisHooks hooks);
  ~MprisServer();

  MprisServer(const MprisServer&) = delete;
  MprisServer& operator=(const MprisServer&) = delete;

  // Conecta ao barramento de sessão e publica o nome. Devolve false se o nome
  // já estiver em uso ou o barramento não estiver acessível.
  bool start(const QString& serviceName = QStringLiteral("org.mpris.MediaPlayer2.amplia"));
  void stop();

  // Chamado pela janela quando o estado muda; só emite sinal se mudou de fato.
  void refreshStatus();
  void refreshMetadata();

  const MprisHooks& hooks() const;
  QString trackId() const;
  void bumpTrackId();

  // Público porque as funções de vtable do sd-bus (arquivo .cpp) precisam do tipo.
  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace wamp

#endif  // WAMP_MPRIS_SERVER_H
