#pragma once

// Marcadores (bookmarks) de posição: um ponto salvo dentro de uma faixa, como no
// Winamp. O arquivo é a INI do app; a UI fica em bookmark_dialog.cpp e a ponte com a
// reprodução em main_window_bookmarks.cpp.

#include <cstdint>

#include <QString>
#include <QVector>

namespace wamp::ui {

/// Um ponto salvo: caminho da faixa, título para exibição e posição em milissegundos.
struct Bookmark {
  QString path;
  QString title;
  std::int64_t positionMs = 0;
};

/// Lê os marcadores da INI do app. JSON ausente ou inválido devolve lista vazia.
QVector<Bookmark> loadBookmarks();

/// Grava os marcadores na INI do app; devolve false se o arquivo não puder ser gravado.
bool saveBookmarks(const QVector<Bookmark>& bookmarks);

/// Tempo para a lista de marcadores: m:ss ou h:mm:ss.
QString formatBookmarkTime(std::int64_t ms);

}  // namespace wamp::ui
