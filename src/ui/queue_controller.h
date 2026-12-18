#pragma once

// A fila: uma só, alimentada pela playlist, pela Biblioteca e pela rádio (item 13).

#include <cstddef>
#include <string>
#include <vector>

#include <QList>
#include <QString>
#include <QStringList>

class PlaylistDelegate;
class QFrame;
class QLabel;
class QListWidget;
class QPushButton;
class QWidget;

class MainWindow;

/// Uma fila só, alimentada por qualquer origem: playlist (0), biblioteca (1) e
/// estação/rádio (2). Os itens não entram na playlist.
struct QueueEntry {
  std::string path;
  int origin = 0;
  std::string seed;
};

/// QueueController: a fila, suas origens e o painel "Na fila".
class QueueController final {
 public:
  explicit QueueController(MainWindow* window);
  ~QueueController();

  void toggleQueue(int row);

  /// Remove da fila; quando veio da rádio, grava o evento de recusa (kind=2).
  void rejectQueuedItem(std::size_t index);

  /// Bloco "Na fila": mostra/esconde e redesenha a partir de pathQueue_.
  void toggleQueuePanel();

  /// Esvazia a fila sem tocar na playlist nem na faixa em reprodução. Encerra a
  /// estação local, já que sem fila não há o que repor.
  void clearQueue();

  void refreshQueuePanel();

  /// Atualiza a linha de "tocando agora" acima da fila (representação da faixa atual,
  /// fora de pathQueue_). Chamada pelo refresh periódico e pelo refresh do painel.
  void refreshNowPlaying();

  /// Acrescenta à fila (sem tocar na playlist) e atualiza o bloco/contagem.
  void enqueuePaths(const QStringList& paths, int origin, const std::string& seed = {});

  /// Insere na posição `at` (0 = topo; fora do intervalo = fim). O arrasto usa isso para
  /// a faixa cair onde foi solta, não sempre no fim.
  void enqueuePathsAt(const QStringList& paths, int origin, int at, const std::string& seed = {});

  /// Move as linhas da fila para a posição `at` (reordenar arrastando).
  void moveQueueRows(const QList<int>& rows, int at);

  void queueSelected();

  void refreshQueue();

 private:
  friend class MainWindow;
  friend class LibraryController;
  friend class PlaylistController;

  /// Aplica a borda de foco ao bloco da fila (o QSS usa a propriedade dinâmica
  /// `focused` no QFrame que envolve a linha atual e a lista).
  void updateFocusStyle();

  MainWindow* w_ = nullptr;

  std::vector<QueueEntry> pathQueue_;

  QWidget* queuePanel_ = nullptr;

  QLabel* queueHeader_ = nullptr;

  QListWidget* queueList_ = nullptr;

  QPushButton* queueToggle_ = nullptr;

  QPushButton* queueClear_ = nullptr;

  /// Bloco que envolve a linha da faixa atual e a lista da fila.
  QFrame* queueBox_ = nullptr;

  /// Linha única de "tocando agora": representação da faixa atual, não um QueueEntry.
  QListWidget* queueCurrent_ = nullptr;

  PlaylistDelegate* queueCurrentDelegate_ = nullptr;

  QString nowPlayingPath_;
  QString nowPlayingTitle_;
  QString nowPlayingDuration_;
  bool nowPlayingShown_ = false;
  int nowPlayingTrackCount_ = 0;

  bool queuePanelUserHidden_ = false;

  /// A fila tem delegate próprio: o gutter do número precisa dos dígitos da fila, não
  /// dos da playlist — com o contador zerado, "10" saía como "0".
  PlaylistDelegate* queueDelegate_ = nullptr;

};
