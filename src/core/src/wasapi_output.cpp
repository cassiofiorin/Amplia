// Saída de áudio do Windows: WASAPI em modo compartilhado.
//
// Compilado e executado no Windows no spike de 13/12 (D-172): o `.exe` toca a
// biblioteca pelo mixer compartilhado. O desenho segue o que o projeto já faz no
// PipeWire: uma thread de áudio puxa N frames do motor e entrega ao dispositivo, no
// formato float intercalado de `kChannels` canais.
//
// Pendências conhecidas: o motor é fixo em 48 kHz e este arquivo aceita a taxa do mix
// (num dispositivo a 44,1 kHz o som sairia mais grave — recusar ou reamostrar); e o
// buffer mono de `scratch` deveria ser pré-alocado em `start()`, não no laço de render.
//
// Decisões:
//  * modo **compartilhado** (o Windows mistura com os outros apps, volume do sistema
//    continua valendo) — exclusivo fica fora porque muda o volume de todos;
//  * formato do **mix do dispositivo** (quase sempre float32 estereofônico); se o
//    dispositivo não aceitar float, a saída recusa abrir com erro claro em vez de
//    converter no escuro;
//  * modo evento (AUDCLNT_STREAMFLAGS_EVENTCALLBACK) com buffer de ~30 ms, que dá
//    folga sem trocar latência por estabilidade.
#include "wamp/audio_output.h"

#if defined(_WIN32)

#include <windows.h>

#include <audioclient.h>
#include <avrt.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <atomic>
#include <cstring>
#include <thread>

namespace wamp {
namespace {

using Microsoft::WRL::ComPtr;

constexpr REFERENCE_TIME kBufferHundredNs = 300000;  // 30 ms
constexpr int kPullChannels = 2;  // o motor entrega sempre 2 canais intercalados

bool isFloatFormat(const WAVEFORMATEX* format) {
  if (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) return true;
  if (format->wFormatTag != WAVE_FORMAT_EXTENSIBLE) return false;
  const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(format);
  return IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) != 0;
}

class WasapiOutput final : public IAudioOutput {
 public:
  ~WasapiOutput() override { stop(); }

  bool start(PullFn pull, std::string* error) override {
    stop();
    pull_ = std::move(pull);
    paused_.store(false);
    quit_.store(false);

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
      fail(error, "CoInitializeEx", hr);
      return false;
    }
    comReady_ = SUCCEEDED(hr);

    ComPtr<IMMDeviceEnumerator> enumerator;
    hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                          IID_PPV_ARGS(enumerator.GetAddressOf()));
    if (FAILED(hr)) {
      fail(error, "CoCreateInstance(MMDeviceEnumerator)", hr);
      releaseCom();
      return false;
    }

    ComPtr<IMMDevice> device;
    hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, device.GetAddressOf());
    if (FAILED(hr)) {
      fail(error, "GetDefaultAudioEndpoint", hr);
      releaseCom();
      return false;
    }

    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                          reinterpret_cast<void**>(client_.GetAddressOf()));
    if (FAILED(hr)) {
      fail(error, "Activate(IAudioClient)", hr);
      releaseCom();
      return false;
    }

    WAVEFORMATEX* mix = nullptr;
    hr = client_->GetMixFormat(&mix);
    if (FAILED(hr) || mix == nullptr) {
      fail(error, "GetMixFormat", hr);
      releaseCom();
      return false;
    }
    mixFormat_ = mix;  // CoTaskMemFree no releaseCom()

    if (!isFloatFormat(mixFormat_)) {
      if (error != nullptr) *error = "WASAPI: o dispositivo não usa float (formato do mix não suportado)";
      releaseCom();
      return false;
    }
    if (mixFormat_->nChannels < 1 || mixFormat_->nChannels > 2) {
      if (error != nullptr) *error = "WASAPI: só 1 ou 2 canais são suportados";
      releaseCom();
      return false;
    }

    sampleRate_ = static_cast<int>(mixFormat_->nSamplesPerSec);
    channels_ = static_cast<int>(mixFormat_->nChannels);

    hr = client_->Initialize(AUDCLNT_SHAREMODE_SHARED,
                             AUDCLNT_STREAMFLAGS_EVENTCALLBACK, kBufferHundredNs, 0,
                             mixFormat_, nullptr);
    if (FAILED(hr)) {
      fail(error, "IAudioClient::Initialize", hr);
      releaseCom();
      return false;
    }

    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (event_ == nullptr) {
      if (error != nullptr) *error = "WASAPI: CreateEventW falhou";
      releaseCom();
      return false;
    }
    hr = client_->SetEventHandle(event_);
    if (FAILED(hr)) {
      fail(error, "SetEventHandle", hr);
      releaseCom();
      return false;
    }

    hr = client_->GetBufferSize(&bufferFrames_);
    if (FAILED(hr)) {
      fail(error, "GetBufferSize", hr);
      releaseCom();
      return false;
    }

    hr = client_->GetService(IID_PPV_ARGS(render_.GetAddressOf()));
    if (FAILED(hr)) {
      fail(error, "GetService(IAudioRenderClient)", hr);
      releaseCom();
      return false;
    }

    hr = client_->Start();
    if (FAILED(hr)) {
      fail(error, "IAudioClient::Start", hr);
      releaseCom();
      return false;
    }

    thread_ = std::thread([this] { renderLoop(); });
    return true;
  }

  void stop() override {
    quit_.store(true);
    if (event_ != nullptr) SetEvent(event_);
    if (thread_.joinable()) thread_.join();
    if (client_ != nullptr) client_->Stop();
    releaseCom();
  }

  void setPaused(bool paused) override { paused_.store(paused); }

  int sampleRate() const override { return sampleRate_; }
  int channels() const override { return channels_; }

 private:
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

  void releaseCom() {
    if (mixFormat_ != nullptr) {
      CoTaskMemFree(mixFormat_);
      mixFormat_ = nullptr;
    }
    if (event_ != nullptr) {
      CloseHandle(event_);
      event_ = nullptr;
    }
    render_.Reset();
    client_.Reset();
    if (comReady_) {
      CoUninitialize();
      comReady_ = false;
    }
    bufferFrames_ = 0;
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
  WAVEFORMATEX* mixFormat_ = nullptr;
  HANDLE event_ = nullptr;
  std::thread thread_;
  UINT32 bufferFrames_ = 0;
  int sampleRate_ = 0;
  int channels_ = 0;
  bool comReady_ = false;
  std::atomic<bool> quit_{false};
  std::atomic<bool> paused_{false};
};

}  // namespace

std::unique_ptr<IAudioOutput> makeWASAPIOutput() { return std::make_unique<WasapiOutput>(); }

}  // namespace wamp

#endif  // _WIN32
