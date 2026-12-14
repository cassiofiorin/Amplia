// SMTC no Windows desktop (C++/WinRT).
//
// Compilado e executado no Windows no spike de 13/12 (D-172). Falta a conferência
// visual numa barra de mídia real (botões, título/artista) e a miniatura, que segue
// como TODO. Sem SMTC o app continua funcionando: o player só não aparece no controle
// de mídia do sistema.
#include "wamp/smtc_server.h"

#if defined(_WIN32)

#include <windows.h>

#include <windows.media.h>  // tipos ABI (ABI::Windows::Media::...) que o interop pede
#include <systemmediatransportcontrolsinterop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/base.h>

#include <QCoreApplication>
#include <QMetaObject>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

namespace wamp {
namespace {

using winrt::Windows::Media::MediaPlaybackStatus;
using winrt::Windows::Media::MediaPlaybackType;
using winrt::Windows::Media::SystemMediaTransportControls;
using winrt::Windows::Media::SystemMediaTransportControlsButton;

struct SmtcCallbacks {
  MediaHooks hooks;
  std::atomic<bool> alive{true};
};

/// Os eventos do WinRT chegam em threads do sistema. Toda chamada aos hooks (que mexem
/// no motor e em widgets) é devolvida para a thread do Qt; o handler só carrega o estado
/// compartilhado, nunca `this`, então uma janela destruída não vira ponteiro pendurado.
void postToQt(const std::shared_ptr<SmtcCallbacks>& state, std::function<void(const MediaHooks&)> action) {
  QCoreApplication* app = QCoreApplication::instance();
  if (app == nullptr || !state->alive.load()) return;
  QMetaObject::invokeMethod(
      app,
      [state, action = std::move(action)] {
        if (!state->alive.load()) return;
        action(state->hooks);
      },
      Qt::QueuedConnection);
}

winrt::hstring toHstring(const std::string& text) {
  return winrt::to_hstring(text);
}

// Abre a capa já extraída como referência de stream. GetFileFromPathAsync é
// assíncrono e o .get() bloqueia a thread do Qt por alguns milissegundos —
// aceitável para um arquivo local pequeno. Arquivo sumido ou ilegível devolve
// referência nula (o SMTC mostra só o texto).
winrt::Windows::Storage::Streams::RandomAccessStreamReference thumbnailFor(
    const std::string& path) {
  if (path.empty()) return nullptr;
  try {
    const std::filesystem::path file = std::filesystem::u8path(path);
    if (!std::filesystem::is_regular_file(file)) return nullptr;
    const auto storage =
        winrt::Windows::Storage::StorageFile::GetFileFromPathAsync(file.wstring()).get();
    return winrt::Windows::Storage::Streams::RandomAccessStreamReference::CreateFromFile(
        storage);
  } catch (const winrt::hresult_error&) {
    return nullptr;
  }
}

// O processo é Qt: pode não ter nenhum apartment COM inicializado (e o Qt não
// garante qual). init_apartment falha com RPC_E_CHANGED_MODE quando já existe um de
// outra modalidade — nesse caso o WinRT segue utilizável e o erro é ignorado; erro
// de verdade cai no try/catch de start().
void ensureApartment() {
  try {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
  } catch (const winrt::hresult_error&) {
  }
}

class SmtcServer final : public IMediaServer {
 public:
  SmtcServer(MediaHooks hooks, HWND window) : hooks_(std::move(hooks)), window_(window) {}
  ~SmtcServer() override { stop(); }

  bool start() override {
    if (controls_ != nullptr) return true;
    if (window_ == nullptr) return false;
    callbacks_ = std::make_shared<SmtcCallbacks>();
    callbacks_->hooks = hooks_;
    try {
      ensureApartment();
      // No Windows desktop o SMTC é por janela: GetForCurrentView() não existe.
      auto interop = winrt::get_activation_factory<SystemMediaTransportControls,
                                                   ISystemMediaTransportControlsInterop>();
      winrt::com_ptr<ABI::Windows::Media::ISystemMediaTransportControls> abi;
      winrt::check_hresult(interop->GetForWindow(
          window_, winrt::guid_of<ABI::Windows::Media::ISystemMediaTransportControls>(),
          abi.put_void()));
      controls_ = abi.as<SystemMediaTransportControls>();
    } catch (const winrt::hresult_error&) {
      return false;
    }

    controls_.IsEnabled(true);
    controls_.IsPlayEnabled(true);
    controls_.IsPauseEnabled(true);
    controls_.IsStopEnabled(true);
    controls_.IsNextEnabled(true);
    controls_.IsPreviousEnabled(true);

    const std::shared_ptr<SmtcCallbacks> callbacks = callbacks_;
    buttonToken_ = controls_.ButtonPressed(
        [callbacks](const SystemMediaTransportControls&, const auto& args) {
          const auto button = args.Button();
          // PlayPause (10) só existe do Win10 1809 em diante e o metadata do cppwinrt
          // instalado pelo vcpkg é anterior: compara o valor cru em vez do enum.
          const int id = static_cast<int>(button);
          postToQt(callbacks, [id](const MediaHooks& hooks) {
            if (id == 10) {
              if (hooks.playPause) hooks.playPause();
              return;
            }
            switch (static_cast<SystemMediaTransportControlsButton>(id)) {
              case SystemMediaTransportControlsButton::Play:
                if (hooks.play) hooks.play();
                break;
              case SystemMediaTransportControlsButton::Pause:
                if (hooks.pause) hooks.pause();
                break;
              case SystemMediaTransportControlsButton::Stop:
                if (hooks.stop) hooks.stop();
                break;
              case SystemMediaTransportControlsButton::Next:
                if (hooks.next) hooks.next();
                break;
              case SystemMediaTransportControlsButton::Previous:
                if (hooks.previous) hooks.previous();
                break;
              default:
                break;
            }
          });
        });

    seekToken_ = controls_.PlaybackPositionChangeRequested(
        [callbacks](const SystemMediaTransportControls&, const auto& args) {
          const std::int64_t positionMs =
              static_cast<std::int64_t>(args.RequestedPlaybackPosition().count() / 10000);
          postToQt(callbacks, [positionMs](const MediaHooks& hooks) {
            if (hooks.seekTo) hooks.seekTo(positionMs);
          });
        });

    refreshStatus();
    refreshMetadata();
    return true;
  }

  void stop() override {
    if (callbacks_) callbacks_->alive.store(false);
    if (controls_ != nullptr) {
      controls_.ButtonPressed(buttonToken_);
      controls_.PlaybackPositionChangeRequested(seekToken_);
      controls_.IsEnabled(false);
      controls_ = nullptr;
    }
    callbacks_.reset();
  }

  void refreshStatus() override {
    if (controls_ == nullptr) return;
    MediaPlaybackStatus status = MediaPlaybackStatus::Closed;
    if (hooks_.state) {
      switch (hooks_.state()) {
        case PlaybackState::Playing: status = MediaPlaybackStatus::Playing; break;
        case PlaybackState::Paused: status = MediaPlaybackStatus::Paused; break;
        case PlaybackState::Loading: status = MediaPlaybackStatus::Changing; break;
        case PlaybackState::Idle:
        case PlaybackState::Error: status = MediaPlaybackStatus::Stopped; break;
      }
    }
    controls_.PlaybackStatus(status);

    // Linha do tempo: só quando há duração conhecida (arquivo). Fluxo ao vivo não
    // tem duração e o SMTC mostra só "tocando".
    if (hooks_.track && hooks_.positionMs) {
      const TrackInfo info = hooks_.track();
      if (info.durationMs > 0) {
        winrt::Windows::Media::SystemMediaTransportControlsTimelineProperties timeline;
        timeline.StartTime(std::chrono::milliseconds(0));
        timeline.MinSeekTime(std::chrono::milliseconds(0));
        timeline.MaxSeekTime(std::chrono::milliseconds(info.durationMs));
        timeline.EndTime(std::chrono::milliseconds(info.durationMs));
        timeline.Position(std::chrono::milliseconds(hooks_.positionMs()));
        controls_.UpdateTimelineProperties(timeline);
      }
    }
  }

  void refreshMetadata() override {
    if (controls_ == nullptr || !hooks_.track) return;
    const TrackInfo info = hooks_.track();
    auto updater = controls_.DisplayUpdater();
    updater.Type(MediaPlaybackType::Music);
    auto music = updater.MusicProperties();
    music.Title(toHstring(info.title.empty() ? info.path : info.title));
    music.Artist(toHstring(info.artist));
    music.AlbumTitle(toHstring(info.album));
    // Sem capa na faixa atual, limpa a anterior; caso contrário o SMTC continua
    // mostrando a arte da faixa passada.
    winrt::Windows::Storage::Streams::RandomAccessStreamReference thumbnail{nullptr};
    if (hooks_.artPath) {
      thumbnail = thumbnailFor(hooks_.artPath());
    }
    updater.Thumbnail(thumbnail);
    updater.Update();
  }

  const MediaHooks& hooks() const override { return hooks_; }

 private:
  MediaHooks hooks_;
  HWND window_ = nullptr;
  SystemMediaTransportControls controls_{nullptr};
  std::shared_ptr<SmtcCallbacks> callbacks_;
  winrt::event_token buttonToken_{};
  winrt::event_token seekToken_{};
};

}  // namespace

std::unique_ptr<IMediaServer> makeSmtcServer(MediaHooks hooks, void* window) {
  return std::make_unique<SmtcServer>(std::move(hooks), static_cast<HWND>(window));
}

}  // namespace wamp

#endif  // _WIN32
