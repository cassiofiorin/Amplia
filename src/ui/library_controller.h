#pragma once

// Biblioteca: raízes, varredura, estações (rádio local) e humores (item 13).

#include <cstddef>
#include <string>
#include <unordered_set>
#include <vector>

#include <QString>
#include <QStringList>

#include "wamp/radio.h"
#include "wamp/tag_cache.h"

namespace wamp::ui {
class LibraryWindow;
}

class QWidget;

class MainWindow;

/// LibraryController: a janela da Biblioteca, a varredura e as estações.
class LibraryController final {
 public:
  explicit LibraryController(MainWindow* window);
  ~LibraryController();

  void openLibrary();

  QString librarySummary(const std::vector<wamp::LibraryEntry>& rows) const;

  void refreshLibrary();

  void forgetLibraryTracks(const QStringList& paths);

  void clearLibrary();

  void saveTrackAnalysis();

  /// Marca a faixa como "não medir" no banco e conta para a pessoa o que mudou.
  void markTrackDoNotMeasure(const QString& path);

  void rescanLibrary();

  void addLibraryFolder();

  /// Registra pulo quando a faixa atual é interrompida cedo (ver D-116).
  void recordSkipIfEarly(std::size_t nextIndex);

  /// Semente composta: a faixa (tocando ou indicada) mais o centroide das últimas 5
  /// tocadas, na proporção de `radio/seedBlend`. `pool` recebe as candidatas quando vem.
  wamp::RadioMix stationMix(const QString& seedPath,
                            std::vector<wamp::RadioCandidate>* pool = nullptr);

  /// Cota por artista na estação: 3 quando já há base medida (>= 500 faixas), senão 2.
  std::size_t artistCap() const;

  /// Prévia do nó "Rádio local": as mesmas 20 faixas que a estação escolheria agora.
  std::vector<wamp::LibraryEntry> stationRows();

  /// Mistura com o ponto atual: `hasHumor`, o léxico do preset aberto e o histórico.
  wamp::RadioMix humorMix();

  /// Prévia do nó de humor: as 20 faixas que a estação escolheria agora.
  std::vector<wamp::LibraryEntry> humorRows();

  /// Humor: a estação de um ponto do plano (agitação × tom), com a mistura do histórico.
  void refreshHumorPresets();

  void onHumorPointChanged(bool dirty);

  void applyHumorStation(bool autoplay);

  void startHumorStation(bool autoplay);

  void saveHumorPreset();

  /// Núcleo do "Salvar como…": o diálogo pergunta o nome, os testes chamam direto.
  bool saveHumorPresetNamed(const QString& name);

  void removeHumorPreset(int presetId);

  /// Remove sem confirmar (a confirmação é da UI; os testes chamam direto).
  void removeHumorPresetNow(int presetId);

  /// Hook de teste (`AMPLIA_HUMOR_TEST=Nome`): imprime as escolhas de um preset de clima,
  /// com a pontuação e as leituras de agitação/tom. Serve para calibrar a tabela sem UI.
  void humorTestDump(const QString& presetName);

  /// Repõe a estação quando a fila está acabando, sempre a partir da semente original
  /// (senão a estação deriva para longe do ponto de partida).
  void maybeReplenishStation();

  /// Rádio local: escolhe 20 faixas a partir da semente (faixa tocando, senão a indicada)
  /// e enfileira no fim da playlist — nunca substitui a lista do usuário.
  void startRadioStation(const QString& seedPath, bool autoplay = true);

  void playFromLibrary(const QString& path);

 private:
  friend class MainWindow;
  friend class QueueController;
  friend class PlaylistController;
  MainWindow* w_ = nullptr;

  std::unique_ptr<wamp::ui::LibraryWindow> library_;

  std::vector<std::string> libraryRoots_;

  // Estação em andamento: guarda a semente para repor sem derivar.
  bool stationRunning_ = false;

  bool stationHumor_ = false;

  QString stationSeedPath_;

  /// Faixas já escolhidas pela estação (evita repetir enquanto há inéditas); persiste
  /// entre sessões para a rádio não recomeçar a mesma sequência ao reabrir o app.
  std::unordered_set<std::string> stationPlayed_;

  /// Humor aplicado (não o rascunho dos sliders): ponto, léxico do preset e mistura.
  wamp::HumorPoint humorPoint_;

  std::string humorGenres_;

  double humorBlend_ = 0.5;

  bool libraryReopen_ = false;

  /// 0 = a estação parte só da faixa; 100 = só do que venho ouvindo (`radio/seedBlend`).
  int seedBlend_ = 0;

};
