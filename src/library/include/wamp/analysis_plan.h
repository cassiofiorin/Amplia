// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#pragma once

#include <cstdint>
#include <vector>

namespace wamp {

/// Onde a avaliação rápida lê: 15%, 40% e 65% da faixa, sem encostar nos últimos segundos.
/// Pular o começo evita introdução falada; pular o fim evita fade e silêncio. Devolve menos
/// de `attempts` posições quando a faixa é curta, e vazio quando não há janela inteira.
std::vector<std::int64_t> analysisOffsets(std::int64_t durationMs, int windowSeconds,
                                          int attempts);

}  // namespace wamp
