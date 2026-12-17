#pragma once

// Playlist: carregar/salvar, ordens, arrastar e o painel integrado (item 13).

#include <memory>
#include <string>

#include <QList>
#include <QString>
#include <QStringList>

namespace wamp {
class Playlist;
}

class PlaylistDelegate;
class QListWidget;
class QWidget;

class MainWindow;

/// PlaylistController: a lista de faixas e o painel da playlist.
class PlaylistController final {
 public:
  explicit PlaylistController(MainWindow* window);
  ~PlaylistController();

  void loadPlaylistDialog();

  void savePlaylistDialog();

  void newPlaylist();

  void addFolderDialog();

  void selectAllItems();

  void selectNone();

  void invertSelection();

  /// Início/fim da lista (Ctrl+Z / Ctrl+B): mostra a playlist, seleciona e foca a linha.
  void selectFirst();

  void selectLast();

  void cropSelected();

  void clearPlaylist();

  void removeMissing();

  void sortPlaylist(int mode);

  void reverseList();

  void shuffleList();

  void removeDuplicatePlaylistRows();

  /// Acrescenta à playlist na posição `at` (arrastar para um ponto da lista, não só para o fim).
  void insertDroppedAt(const QStringList& paths, int at);

  /// Move as linhas da playlist para a posição `at`, mantendo a faixa atual.
  void movePlaylistRows(const QList<int>& rows, int at);

  /// Move a seleção uma posição para cima (-1) ou para baixo (+1) (Alt+setas).
  void moveSelectedRows(int direction);

  /// Abre a pasta da primeira faixa selecionada (Ctrl+F, com a playlist em foco).
  void openSelectedFolder();

  void removeSelected();

  void rebuildPlaylist();

  /// Reencaixa o painel da playlist no dono do modo atual (principal ou janela própria).
  void applyPlaylistMode();

  bool playlistIntegrated() const;

  /// Onde a playlist mora: "integrada" (painel da janela principal, padrão) ou "externa"
  /// (janela própria). A troca vale na hora e a lista não é recriada.
  void setPlaylistMode(const QString& mode);

  void setPlaylistVisible(bool visible);

  /// Acrescenta à playlist sem tocar (o "Adicionar à playlist" da Biblioteca).
  void appendToPlaylist(const QStringList& paths);

  void addPaths(const QStringList& paths);

 private:
  friend class MainWindow;
  friend class QueueController;
  friend class LibraryController;
  MainWindow* w_ = nullptr;

  std::unique_ptr<wamp::Playlist> playlist_;

  QListWidget* list_ = nullptr;

  PlaylistDelegate* delegate_ = nullptr;

  QWidget* playlistPanel_ = nullptr;

  QWidget* playlistWindow_ = nullptr;

  QString playlistMode_ = QStringLiteral("integrada");

  int integratedHeight_ = 300;

  bool playlistOpen_ = false;

  bool playlistAutoShown_ = false;

  /// Só grava a lista no fim se ela veio da sessão ou foi mexida nesta execução.
  bool sessionRestored_ = true;

  bool playlistDirty_ = false;

  int playlistFontPx_ = 11;

  bool showPath_ = false;

  // Estado da playlist no momento de fechar: a janela auxiliar é fechada ANTES de
  // salvar, então ler isVisible() ali sempre daria false.
  bool playlistOpenAtExit_ = false;

  bool pendingPlaylistVisible_ = false;

  bool playlistShowScheduled_ = false;

};
