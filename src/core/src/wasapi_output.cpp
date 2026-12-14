// Saída de áudio do Windows: WASAPI em modo compartilhado.
//
// Compilado e executado no Windows no spike de 13/12 (D-172): o `.exe` toca a
// biblioteca pelo mixer compartilhado. O desenho segue o que o projeto já faz no
// PipeWire: uma thread de áudio puxa N frames do motor e entrega ao dispositivo, no
// formato float intercalado de `kChannels` canais.
//
// Pendência conhecida: o buffer mono de `scratch` deveria ser pré-alocado em `start()`,
// não no laço de render (hoje o motor é sempre estéreo, então o ramo não é usado).
//
// Decisões:
//  * modo **compartilhado** (o Windows mistura com os outros apps, volume do sistema
//    continua valendo) — exclusivo fica fora porque muda o volume de todos;
//  * o stream é aberto no formato do motor (float32, 48 kHz, estéreo) e o audio engine
//    converte para o mix do dispositivo com AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM. Antes a
//    saída usava a taxa do mix; num dispositivo a 44,1 kHz isso desafinava o som e
//    deslocava as bandas do EQ;
//  * modo evento (AUDCLNT_STREAMFLAGS_EVENTCALLBACK) com buffer de ~30 ms, que dá
//    folga sem trocar latência por estabilidade.
#include "wamp/audio_output.h"
#include "wamp/types.h"

#if defined(_WIN32)

#include <windows.h>

#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#endif
#ifndef AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif

#include <atomic>
#include <cstring>
#include <future>
#include <thread>

namespace wamp {
namespace {

using Microsoft::WRL::ComPtr;

constexpr REFERENCE_TIME kBufferHundredNs = 300000;  // 30 ms
constexpr int kPullChannels = 2;  // o motor entrega sempre 2 canais intercalados

class WasapiOutput final : public IAudioOutput {
 public:
  ~WasapiOutput() override { stop(); }

  bool start(PullFn pull, std::string* error) override {
    stop();
    pull_ = std::move(pull);
    paused_.store(false);
    quit_.store(false);
    errorText_.clear();
    sampleRate_ = 0;
    channels_ = 0;

    // Os objetos COM do WASAPI (inclusive o IAudioClient) pertencem ao apartment
    // MTA da thread que os criou. Criar tudo na thread de render e só então devolver
    // o resultado evita usar interfaces de um apartment (ou de uma thread já morta) a
    // partir da thread da interface.
    std::promise<bool> ready;
    auto readyFuture = ready.get_future();
    try {
      thread_ = std::thread([this, ready = std::move(ready)]() mutable {
        const bool ok = initializeAudio();
        ready.set_value(ok);
        if (ok) renderLoop();
        cleanupAudio();
      });
    } catch (const std::exception&) {
      if (error != nullptr) *error = "WASAPI: não foi possível criar a thread de áudio";
      return false;
    }

    const bool ok = readyFuture.get();
    if (!ok) {
      if (thread_.joinable()) thread_.join();
      closeEvent();
      if (error != nullptr) *error = errorText_;
      return false;
    }
    return true;
  }

  void stop() override {
    quit_.store(true);
    if (event_ != nullptr) SetEvent(event_);
    if (thread_.joinable()) thread_.join();
    closeEvent();
  }

  void setPaused(bool paused) override { paused_.store(paused); }

  int sampleRate() const override { return sampleRate_; }
  int channels() const override { return channels_; }

 private:
  bool initializeAudio() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
      fail(&errorText_, "CoInitializeEx", hr);
      return false;
    }
    comReady_ = true;

    ComPtr<IMMDeviceEnumerator> enumerator;
    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                          IID_PPV_ARGS(enumerator.GetAddressOf()));
    if (FAILED(hr)) {
      fail(&errorText_, "CoCreateInstance(MMDeviceEnumerator)", hr);
      return false;
    }

    ComPtr<IMMDevice> device;
    hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, device.GetAddressOf());
    if (FAILED(hr)) {
      fail(&errorText_, "GetDefaultAudioEndpoint", hr);
      return false;
    }

    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                          reinterpret_cast<void**>(client_.GetAddressOf()));
    if (FAILED(hr)) {
      fail(&errorText_, "Activate(IAudioClient)", hr);
      return false;
    }

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = static_cast<WORD>(kChannels);
    format.nSamplesPerSec = static_cast<DWORD>(kSampleRate);
    format.wBitsPerSample = 32;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    format.cbSize = 0;

    sampleRate_ = kSampleRate;
    channels_ = kChannels;

    hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED,
                             AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                                 AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                                 AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                             kBufferHundredNs, 0, &format, nullptr);
    if (FAILED(hr)) {
      fail(&errorText_, "IAudioClient::Initialize (48 kHz, AUTOCONVERTPCM)", hr);
      return false;
    }

    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (event_ == nullptr) {
      errorText_ = "WASAPI: CreateEventW falhou";
      return false;
    }
    hr = client_->SetEventHandle(event_);
    if (FAILED(hr)) {
      fail(&errorText_, "SetEventHandle", hr);
      return false;
    }

    hr = client_->GetBufferSize(&bufferFrames_);
    if (FAILED(hr)) {
      fail(&errorText_, "GetBufferSize", hr);
      return false;
    }

    hr = client_->GetService(IID_PPV_ARGS(render_.GetAddressOf()));
    if (FAILED(hr)) {
      fail(&errorText_, "GetService(IAudioRenderClient)", hr);
      return false;
    }

    hr = client_->Start();
    if (FAILED(hr)) {
      fail(&errorText_, "IAudioClient::Start", hr);
      return false;
    }
    return true;
  }

  void renderLoop() {
    DWORD taskIndex = 0;
    HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);

    while (!quit_.load()) {
      DWORD waited = WaitForSingleObject(event_, 200);
      if (quit_.load()) break;
      if (waited != WAIT_OBJECT_0) continue;

      UINT32 padding = 0;
      if (FAILED(client_->GetCurrentPadding(&padding))) break;
      UINT32 available = bufferFrames_ > padding ? bufferFrames_ - padding : 0;
      if (available == 0) continue;

      BYTE* data = nullptr;
      if (FAILED(render_->GetBuffer(available, &data))) break;
      auto* samples = reinterpret_cast<float*>(data);

      if (paused_.load()) {
        std::memset(samples, 0, sizeof(float) * available * channels_);
      } else if (channels_ == 2 && pull_) {
        pull_(samples, static_cast<int>(available));
      } else if (channels_ == 1) {
        // O motor entrega sempre 2 canais intercalados: a saída mono pega o esquerdo.
        static thread_local std::vector<float> scratch;
        scratch.resize(static_cast<std::size_t>(available) * kPullChannels);
        if (pull_) pull_(scratch.data(), static_cast<int>(available));
        for (UINT32 i = 0; i < available; ++i) samples[i] = scratch[i * kPullChannels];
      } else {
        std::memset(samples, 0, sizeof(float) * available * channels_);
      }

      if (FAILED(render_->ReleaseBuffer(available, 0))) break;
    }

    if (mmcss != nullptr) AvRevertMmThreadCharacteristics(mmcss);
  }

  void cleanupAudio() {
    if (client_ != nullptr) client_->Stop();
    render_.Reset();
    client_.Reset();
    if (comReady_) {
      CoUninitialize();
      comReady_ = false;
    }
    bufferFrames_ = 0;
  }

  void closeEvent() {
    if (event_ != nullptr) {
      CloseHandle(event_);
      event_ = nullptr;
    }
  }

  static void fail(std::string* out, const char* what, HRESULT hr) {
    if (out == nullptr) return;
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "0x%08lx", static_cast<unsigned long>(hr));
    *out = std::string("WASAPI: ") + what + " falhou (" + buffer + ")";
  }

  PullFn pull_;
  ComPtr<IAudioClient> client_;
  ComPtr<IAudioRenderClient> render_;
  HANDLE event_ = nullptr;
  std::thread thread_;
  UINT32 bufferFrames_ = 0;
  int sampleRate_ = 0;
  int channels_ = 0;
  bool comReady_ = false;
  std::string errorText_;
  std::atomic<bool> quit_{false};
  std::atomic<bool> paused_{false};
};

}  // namespace

std::unique_ptr<IAudioOutput> makeWASAPIOutput() { return std::make_unique<WasapiOutput>(); }

}  // namespace wamp

#endif  // _WIN32
