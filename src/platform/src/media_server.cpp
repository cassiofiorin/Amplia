#include "wamp/media_server.h"

#include <utility>

#if defined(_WIN32)
#include "wamp/smtc_server.h"
#else
#include "wamp/mpris_server.h"
#endif

namespace wamp {

#if defined(_WIN32)

std::unique_ptr<IMediaServer> makeMediaServer(MediaHooks hooks, void* window) {
  return makeSmtcServer(std::move(hooks), window);
}

#else

namespace {

/// Adapta o servidor MPRIS2 à interface comum. O MPRIS continua sendo o mesmo
/// código de sempre; o adaptador só evita que a janela dependa dele.
class MprisAdapter final : public IMediaServer {
 public:
  explicit MprisAdapter(MediaHooks hooks) : server_(std::move(hooks)) {}

  bool start() override { return server_.start(); }
  void stop() override { server_.stop(); }
  void refreshStatus() override { server_.refreshStatus(); }
  void refreshMetadata() override { server_.refreshMetadata(); }
  const MediaHooks& hooks() const override { return server_.hooks(); }

 private:
  MprisServer server_;
};

}  // namespace

std::unique_ptr<IMediaServer> makeMediaServer(MediaHooks hooks, void* /*window*/) {
  return std::make_unique<MprisAdapter>(std::move(hooks));
}

#endif

}  // namespace wamp
