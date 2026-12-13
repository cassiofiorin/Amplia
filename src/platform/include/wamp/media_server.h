// Controle de mídia do sistema, sem sistema no nome.
//
// O Linux fala MPRIS2 (sd-bus); o Windows fala SMTC (System Media Transport
// Controls). A janela não precisa saber qual dos dois está embaixo: ela preenche
// `MediaHooks` com funções que leem e mudam o estado do player, e chama
// `refreshStatus()`/`refreshMetadata()` quando algo muda.
//
// `start()` devolve false quando o sistema não aceitou publicar o player — o app
// continua funcionando, só não aparece no controle de mídia do sistema.
#ifndef WAMP_MEDIA_SERVER_H
#define WAMP_MEDIA_SERVER_H

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "wamp/types.h"

namespace wamp {

/// Tudo o que o sistema precisa saber sobre o player. As funções são chamadas da
/// thread do Qt (ou da thread que atende o controle de mídia), então quem preenche
/// pode ler o estado da janela.
struct MediaHooks {
  std::function<PlaybackState()> state;
  std::function<std::int64_t()> positionMs;
  std::function<TrackInfo()> track;
  /// Caminho local da capa já extraída ("" = sem capa). No MPRIS vira
  /// `mpris:artUrl`; no SMTC, a miniatura quando der para abrir o arquivo.
  std::function<std::string()> artPath;
  std::function<bool()> hasNext;
  std::function<bool()> hasPrevious;
  std::function<void()> play;
  std::function<void()> pause;
  std::function<void()> playPause;
  std::function<void()> stop;
  std::function<void()> next;
  std::function<void()> previous;
  std::function<void(std::int64_t)> seekTo;
  std::function<void(const std::string&)> openPath;
  std::function<bool()> shuffle;
  std::function<void(bool)> setShuffle;
  /// Repetir a lista: o KDE mostra isso como LoopStatus "Playlist".
  std::function<bool()> repeat;
  std::function<void(bool)> setRepeat;
  /// 0 = desligado, 1 = lista, 2 = faixa (LoopStatus None/Playlist/Track). Quando
  /// presente, tem prioridade sobre `repeat`/`setRepeat`.
  std::function<int()> repeatMode;
  std::function<void(int)> setRepeatMode;
  std::function<double()> volume;
  std::function<void(double)> setVolume;
  std::function<void()> raise;
  std::function<void()> quit;
};

class IMediaServer {
 public:
  virtual ~IMediaServer() = default;

  virtual bool start() = 0;
  virtual void stop() = 0;
  /// Chamado pela janela quando o estado muda; só publica se mudou de fato.
  virtual void refreshStatus() = 0;
  virtual void refreshMetadata() = 0;
  virtual const MediaHooks& hooks() const = 0;
};

/// Cria o controle de mídia do sistema. `window` é o handle nativo quando o
/// sistema pede um (SMTC precisa do HWND); no Linux é ignorado e pode ser nulo.
std::unique_ptr<IMediaServer> makeMediaServer(MediaHooks hooks, void* window = nullptr);

}  // namespace wamp

#endif  // WAMP_MEDIA_SERVER_H
