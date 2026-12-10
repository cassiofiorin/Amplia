// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
#include <cstdio>
#include <cstdlib>

#include "wamp/analysis_plan.h"

namespace {

int failures = 0;

void expect(bool condition, const char* what) {
  if (condition) return;
  std::fprintf(stderr, "falhou: %s\n", what);
  ++failures;
}

}  // namespace

int main() {
  // Faixa longa: três janelas em 15%, 40% e 65%, todas com 20 s cabendo antes do fim.
  {
    const auto offsets = wamp::analysisOffsets(240000, 20, 3);
    expect(offsets.size() == 3, "faixa de 4 min dá três janelas");
    expect(offsets.at(0) == 36000, "primeira em 15%");
    expect(offsets.at(1) == 96000, "segunda em 40%");
    expect(offsets.at(2) == 156000, "terceira em 65%");
  }
  // Faixa no limite: a última janela encosta no fim, então é puxada para trás.
  {
    const auto offsets = wamp::analysisOffsets(210000, 20, 3);
    expect(offsets.size() == 3, "faixa de 3,5 min ainda dá três janelas");
    expect(offsets.at(2) <= 210000 - 20000 - 500, "a última janela cabe inteira");
  }
  // Curta demais para uma janela: nenhuma posição.
  {
    expect(wamp::analysisOffsets(15000, 20, 3).empty(), "15 s não comporta janela de 20 s");
    expect(wamp::analysisOffsets(20000, 20, 3).empty(), "20 s exatos não comportam nada");
  }
  // Menos tentativas do que janelas.
  {
    const auto only = wamp::analysisOffsets(300000, 20, 1);
    expect(only.size() == 1, "uma tentativa devolve uma posição");
    expect(only.at(0) == 45000, "e é a de 15%");
  }
  // Tentativa zero: nada a fazer.
  expect(wamp::analysisOffsets(300000, 20, 0).empty(), "zero tentativas devolve vazio");

  if (failures != 0) {
    std::fprintf(stderr, "analysis plan: %d falha(s)\n", failures);
    return EXIT_FAILURE;
  }
  std::printf("analysis plan: todos os casos passaram\n");
  return EXIT_SUCCESS;
}
