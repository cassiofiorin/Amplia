#include "wamp/playlist.h"
#include <cassert>
#include <cstdio>

int main() {
  wamp::Playlist list;
  list.addAll({"/a.mp3", "/b.mp3", "/a.mp3", "/c.mp3", "/b.mp3"});
  list.setCurrent(2);  // índice de /a.mp3 (segunda ocorrência)
  const std::size_t removed = list.removeDuplicates();
  if (removed != 2) {
    std::fprintf(stderr, "removidas: %zu (esperado 2)\n", removed);
    return 1;
  }
  assert(list.items().size() == 3);
  assert(list.items()[0] == "/a.mp3");
  assert(list.items()[1] == "/b.mp3");
  assert(list.items()[2] == "/c.mp3");
  // A faixa atual continua a mesma música: /a.mp3 na primeira ocorrência.
  assert(list.items()[list.currentIndex()] == "/a.mp3");
  // Sem repetidas, a segunda chamada não remove nada.
  assert(list.removeDuplicates() == 0);
  std::puts("dedupe: todos os casos passaram");
  return 0;
}
