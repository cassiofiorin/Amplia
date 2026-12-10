// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#include "wamp/analysis_plan.h"

#include <algorithm>

namespace wamp {

std::vector<std::int64_t> analysisOffsets(std::int64_t durationMs, int windowSeconds,
                                          int attempts) {
  std::vector<std::int64_t> offsets;
  const std::int64_t windowMs = static_cast<std::int64_t>(windowSeconds) * 1000;
  if (durationMs <= windowMs || attempts <= 0) return offsets;
  constexpr double kFractions[3] = {0.15, 0.40, 0.65};
  const std::int64_t limit = durationMs - windowMs - 500;
  for (int i = 0; i < std::min(attempts, 3); ++i) {
    const std::int64_t at = static_cast<std::int64_t>(static_cast<double>(durationMs) * kFractions[i]);
    offsets.push_back(std::clamp<std::int64_t>(at, 0, std::max<std::int64_t>(0, limit)));
  }
  return offsets;
}

}  // namespace wamp
