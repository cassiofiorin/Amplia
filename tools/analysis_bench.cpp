// Mede faixas/minuto do mesmo caminho que a Avaliação rápida usa, sem tocar no app,
// sem banco e sem áudio. Uso: bench <n> <threads> <lista.tsv>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "wamp/analysis_plan.h"
#include "wamp/decoder.h"
#include "wamp/track_analysis.h"

namespace {
constexpr int kRate = 48000;
constexpr int kBuffer = 2048;

bool analyzeOne(const std::string& path, float* bpmOut, int* confOut) {
  auto decoder = wamp::makeFFmpegDecoder();
  std::string error;
  if (!decoder->open(path, &error)) return false;
  const auto offsets = wamp::analysisOffsets(decoder->durationMs(), 20, 3);
  if (offsets.empty()) return false;
  wamp::TrackAnalysis best;
  std::vector<float> buffer(static_cast<std::size_t>(kBuffer) * 2);
  for (std::int64_t offset : offsets) {
    if (!decoder->seek(offset)) continue;
    wamp::TrackAnalyzer analyzer;
    analyzer.setSampleRate(kRate);
    analyzer.reset();
    const int need = 20 * kRate;
    int got = 0;
    while (got < need) {
      const int frames = decoder->read(buffer.data(), kBuffer);
      if (frames <= 0) break;
      analyzer.push(buffer.data(), frames, 2);
      got += frames;
    }
    if (got < need) continue;
    const auto result = analyzer.result();
    if (!result.valid) continue;
    if (!best.valid || result.confidence > best.confidence) best = result;
    if (best.confidence >= 60) break;
  }
  if (!best.valid) return false;
  if (bpmOut) *bpmOut = best.bpm;
  if (confOut) *confOut = static_cast<int>(best.confidence);
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  const int count = argc > 1 ? std::atoi(argv[1]) : 24;
  const int threads = argc > 2 ? std::atoi(argv[2]) : 1;
  const char* listPath = argc > 3 ? argv[3] : "/tmp/bench/list.txt";
  std::vector<std::string> paths;
  std::ifstream in(listPath);
  for (std::string line; std::getline(in, line) && static_cast<int>(paths.size()) < count;) {
    if (!line.empty()) paths.push_back(line);
  }
  if (paths.empty()) { std::fprintf(stderr, "lista vazia\n"); return 1; }

  std::atomic<std::size_t> next{0};
  std::atomic<int> ok{0};
  const auto start = std::chrono::steady_clock::now();
  std::vector<std::thread> workers;
  for (int t = 0; t < threads; ++t) {
    workers.emplace_back([&] {
      for (;;) {
        const std::size_t i = next.fetch_add(1);
        if (i >= paths.size()) break;
        if (analyzeOne(paths[i], nullptr, nullptr)) ok.fetch_add(1);
      }
    });
  }
  for (auto& w : workers) w.join();
  const double seconds =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  const double perMinute = paths.size() / seconds * 60.0;
  std::printf("threads=%d faixas=%zu medidas=%d tempo=%.1fs taxa=%.1f faixas/min\n", threads,
              paths.size(), ok.load(), seconds, perMinute);
  return 0;
}
