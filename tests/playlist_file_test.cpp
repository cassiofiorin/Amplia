#include "wamp/playlist_file.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

int main() {
  auto check = [](bool condition, const char* what) {
    if (!condition) std::fprintf(stderr, "falhou: %s\n", what);
    return condition;
  };
  bool ok = true;

  ok &= check(wamp::pathToPlaylistUrl("C:\\Music\\A B.mp3") ==
                  "file:///C:/Music/A%20B.mp3",
              "URL de unidade Windows");
  ok &= check(wamp::playlistEntryToPath("file:///C:/Music/A%20B.mp3") ==
                  "C:/Music/A B.mp3",
              "roundtrip de unidade Windows");
  ok &= check(wamp::playlistEntryToPath("file://C:\\Music\\A%20B.mp3") ==
                  "C:/Music/A B.mp3",
              "formato antigo file://C:");
  ok &= check(wamp::playlistEntryToPath("file:///home/album/A%20B.mp3") ==
                  "/home/album/A B.mp3",
              "caminho POSIX");
  ok &= check(wamp::pathToPlaylistUrl("\\\\server\\share\\A B.mp3") ==
                  "file://server/share/A%20B.mp3",
              "URL UNC");
  if (!ok) return 1;

  const fs::path dir = fs::temp_directory_path() / "amplia-playlist-file-test";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir);

  const fs::path malformed = dir / "malformed.b4s";
  {
    std::ofstream out(malformed);
    out << "<?xml version=\"1.0\"?>\n<WinampXML><playlist num_entries=\"2\">\n"
        << "<entry playstring=\"&#999999999999999999999;\"/>\n"
        << "<entry playstring=\"file:///C:/Music/A%20B.mp3\"/>\n"
        << "</playlist></WinampXML>\n";
  }
  std::vector<std::string> items;
  std::string error;
  ok &= check(wamp::loadPlaylistFile(malformed.string(), &items, &error) &&
                  !items.empty(),
              "b4s com entidade numérica gigante");

  const fs::path hugeIndex = dir / "huge.pls";
  {
    std::ofstream out(hugeIndex);
    out << "[playlist]\n"
        << "File999999999999999999999=file:///C:/Music/ignored.mp3\n"
        << "File1=file:///C:/Music/A%20B.mp3\n";
  }
  items.clear();
  error.clear();
  ok &= check(wamp::loadPlaylistFile(hugeIndex.string(), &items, &error) &&
                  items.size() == 1,
              "pls com índice gigante");

  fs::remove_all(dir, ec);
  if (ok) std::puts("playlist_file: todos os casos passaram");
  return ok ? 0 : 1;
}
