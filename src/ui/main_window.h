#pragma once

#include <chrono>

#include <QAction>
#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QTimer>
#include <QVector>
#include <QMainWindow>

#include "click_slider.h"
#include "bookmarks.h"
#include "display_panel.h"
#include "theme.h"

#include <cstddef>
#include <map>
#include <set>
#include <functional>
#include <memory>

#include <string>

#include "wamp/audio_analyzer.h"
#include "wamp/tag_cache.h"
#include "wamp/types.h"

class PlaylistDelegate;
class QAction;
class QActionGroup;
class QKeyEvent;
class QLabel;
class QListWidget;
class QPushButton;

namespace wamp::ui {
class LibraryWindow;
class RoundButton;
class UpdateChecker;
}
class QMenu;
class QSlider;
class QSplitter;
class QSystemTrayIcon;
class ThemeDialog;
class QTimer;
class QVBoxLayout;
class LibraryController;
class PlaylistController;
class QueueController;

namespace wamp::ui {
class BatchAnalysisDialog;
class CoverCache;
class DisplayPanel;
class EqualizerDialog;
class JumpDialog;
class FileInfoDialog;
class HelpDialog;
class TitleBar;
class WindowsTaskbar;
}

namespace wamp {
class MetadataScanner;
class TagCache;
class IMediaServer;
class PlayerEngine;
class Playlist;
class Scrobbler;
}

/// Transporte + editor de playlist. A skin clássica é assunto da F5; aqui interessa
/// o comportamento: fila, próxima/anterior e a playlist sobrevivendo à reprodução.
class MainWindow final : public QMainWindow {
  Q_OBJECT

 public:
  explicit MainWindow(QWidget* parent = nullptr, bool restoreSession = true);
  ~MainWindow() override;

  /// Abre e toca um arquivo. Também usado pelo argumento de linha de comando.
  void openFile(const QString& path);

  /// Lê .m3u/.pls/.b4s/.wpl e acrescenta as faixas à playlist.
  bool appendPlaylistFile(const QString& path, std::string* error);

  /// Adiciona arquivos à playlist sem tocar (demais argumentos da linha de comando).
  void addFiles(const QStringList& paths);

  /// Abre direto com o editor de playlist visível (`--playlist` na linha de comando).
  void showPlaylist(bool visible);

  /// Instalado pelo `main`: recria a janela no mesmo processo (troca de idioma). Chamado
  /// depois de `saveSettings()`, então o estado já está no disco.
  void setRestartHandler(std::function<void()> handler);

  /// Grava a INI na hora (o reinício da interface chama antes de trocar de janela).
  void saveSettingsNow();

  /// Recria a janela com o idioma da INI (o mesmo caminho do botão "Reiniciar agora").
  void restartForLanguage();

 protected:
  void dragEnterEvent(QDragEnterEvent* event) override;
  // Sem aceitar o movimento, o Qt mantém o sinal de "proibido" mesmo com o enter aceito.
  void dragMoveEvent(QDragMoveEvent* event) override;
  void dropEvent(QDropEvent* event) override;
  void closeEvent(QCloseEvent* event) override;
  /// Borda de redimensionamento da janela frameless (WM_NCHITTEST no Windows).
  bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
  void resizeEvent(QResizeEvent* event) override;
  void moveEvent(QMoveEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;
  /// Agenda a abertura da playlist pedida pela INI (idempotente).
  void schedulePendingPlaylistOpen();
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  friend class QueueController;
  friend class LibraryController;
  friend class PlaylistController;
  void buildUi();
  void buildMenus();
  void wireShortcuts();

  void openFileDialog();
  void addFilesDialog();
  /// Jump to File (tecla ","): busca na playlist com o que já se sabe das faixas.
  void openJumpToFile();
  /// Marcadores (bookmarks): adiciona o ponto atual, gerencia a lista e salta para um ponto.
  void addBookmark();
  void openBookmarks();
  void bookmarkSelectedPlaylistItems();
  void jumpToBookmark(const QString& path, std::int64_t positionMs);
  /// Ir para o tempo (Ctrl+J) e saltos percentuais (1..9, 0).
  void jumpToTime();
  void jumpToPercent(int percent);
  void jumpPlay(const QString& path);
  void jumpQueue(const QString& path);
  /// File Info (Alt+3): abre as tags da faixa atual/selecionada.
  void openFileInfo();
  /// Mesma janela, para um caminho qualquer (menu da Biblioteca e da fila).
  void openFileInfoFor(const QString& path);
  /// Implementação única: a janela navega por `items` a partir de `index`.
  void openFileInfoAt(std::vector<std::string> items, std::size_t index);
  /// "Atualizar tag": relê as tags do arquivo e atualiza biblioteca, playlist e o painel.
  void refreshTags(const QStringList& paths);
  /// Ajuda (F1): janela com o texto do idioma ativo.
  void openHelp();
  /// "Sobre o Amplia…": versão, data do build e créditos de tradução.
  void openAbout();
  /// "Enviar opinião": abre as issues do projeto no navegador do sistema.
  void openFeedback();
  /// "Verificar atualizações…": consulta a última release e oferece o download.
  void openUpdateDialog();
  /// Consulta silenciosa de abertura e aviso discreto no rodapé.
  void setupUpdater();
  void showUpdateNotice();
  /// "Instalar a atualização baixada (X.Y.Z)" do menu Ajuda.
  void installPendingUpdate();
  void onFileSaved(const QString& path);
  /// Ordenar exige metadados de todos: se a fila ainda está lendo, avisa e não mexe.
  bool metadataReady();
  // autoplay=false carrega a faixa e deixa em pausa (usado ao organizar a lista).
  // addToPlaylist = false para o que vem da fila/estação: tocar não é convite para a
  // playlist do usuário crescer sozinha (D-160).
  bool openPath(const QString& path, bool autoplay = true, bool addToPlaylist = true);
  void togglePlayPause();
  // Play no estado Idle sem faixa carregada: começa pela fila ou pela playlist.
  void startPlayback();
  void startPlaybackFromIdle();

  /// Explica por que o arquivo não toca; só em abertura explícita de um arquivo.
  void warnUnsupportedPath(const QString& path);
  void playIndex(std::size_t index);
  void playNext();
  void playPrevious();
  /// Próxima faixa respeitando fila, sorteio e fim de lista.
  std::size_t nextTrackIndex();
  /// Decide a próxima faixa uma vez por troca e entrega ao engine (gapless).
  void updateNextUp();

  /// Dormir: encerra no fim da faixa que estiver tocando quando o prazo chegar (0 = cancelar).
  void setSleepTimer(int minutes);
  void sleepDeadlineReached();
  void refreshSleepLabel();
  /// Transição gapless já audível: acompanha a playlist sem recarregar nada.
  void applyGaplessTrackChange(const QString& path);
  void toggleShuffle();
  /// Repetir a lista inteira (o mesmo botão do agente do Winamp).
  void toggleRepeat();
  void toggleMute();
  void toggleTimeMode();
  void setPlaylistFontSize(int px);
  void jumpTracks(int delta);
  void toggleAlwaysOnTop();
  void toggleStopAfter();
  void openLocation();
  void focusPlaylist();
  void focusEqualizer();
  void cycleWindows();
  void applyEasyMove(bool on);
  void setRepeatMode(int mode);
  /// Ícone na bandeja: o "agente" — fecha para lá e continua tocando.
  void buildTray();
  void updateTray();
  Q_INVOKABLE void openPreferences();
  void openUnmeasured();
  /// F5 — dataset compartilhado: exportar as medições feitas aqui (`analyzed = 1`) e importar
  /// as de outro, que entram como prior com 70% da confiança e nunca sobrescrevem a local.
  void exportSharedAnalyses();
  void importSharedAnalyses();
  void undoSharedAnalyses();
  Q_INVOKABLE void openBatchAnalysis();
  /// Janela do equalizador (Alt+G): a mudança vale na hora, o áudio não para.
  void openEqualizer();
  void applyEqualizer();
  void updateVisual();
  void applyVisualSettings();
  void calibrateVisual(class PreferencesDialog* dialog);
  void applyReplayGain(const wamp::TrackInfo& track);
  void setReplayGainMode(int mode);
  void loadEqualizer();
  void saveEqualizer();
  void showListMenu(const QPoint& globalPos);
  void loadSettings();
  void applyThemeFromSettings();
  void setTheme(const QString& id);
  void openThemeDialog();
  /// Cores inválidas (padrão) caem nas salvas em QSettings: assim o chamador antigo, que só
  /// mexe nas quatro bases, continua funcionando.
  void applyCustomTheme(const QColor& background, const QColor& accent, const QColor& secondary,
                        const QColor& buttons, int contrastPercent,
                        const QColor& levelLow = QColor(), const QColor& levelMid = QColor(),
                        const QColor& levelHigh = QColor(), const QColor& levelPeak = QColor(),
                        bool levelColors = true);
  void saveCustomTheme(const QColor& background, const QColor& accent,
                       const QColor& secondary, const QColor& buttons, int contrastPercent,
                       const QColor& levelLow = QColor(), const QColor& levelMid = QColor(),
                       const QColor& levelHigh = QColor(), const QColor& levelPeak = QColor(),
                       bool levelColors = true);
  void syncThemeChecks();
  void refreshThemeDialog();
  void applyThemeById(const QString& id);
  void saveThemeSample();
  void importThemes();
  void exportThemes();
  void saveCurrentThemeAs();
  QColor customBackground() const;
  QColor customAccent() const;
  QColor customSecondary() const;
  QColor customButtons() const;
  int customContrast() const;
  /// Cores dos níveis (0 verde … 3 vermelho), salvas junto com o "Personalizado".
  QColor customLevel(int index) const;
  bool customLevelColorsEnabled() const;
  void beginScrobble(const wamp::TrackInfo& track);
  void finishScrobble();
  void onPlaybackTick();
  /// Título da janela = faixa tocando (o painel do KDE mostra o título da janela).
  void updateWindowTitle();
  /// Capa embutida → arquivo em ~/.cache para o `mpris:artUrl` do applet.
  void updateArtwork(const wamp::TrackInfo& track);
  /// Põe no display a capa do álbum da faixa atual (nula enquanto o cache carrega).
  void refreshPanelArt();
  /// Apaga do cache de capas o que ninguém abriu em 30 dias (uma passada por execução,
  /// fora da thread da interface). A capa da faixa atual nunca é apagada.
  void pruneArtCache();
  void saveSettings();
  void onTrackEnded();
  /// Arquivos soltos na janela ou na lista: adiciona, ou toca se a lista está vazia.
  void handleDroppedPaths(const QStringList& paths);

  void onMetadata(const std::string& path, const wamp::TrackInfo& info, bool ok);
  /// Contador fixo da fila de metadados na barra de status.
  void updateMetadataStatus();
  /// Grava o estado 700 ms depois do último movimento/redimensionamento. Sem isso, um
  /// fechamento pela bandeja, um kill ou uma queda voltam com a janela no lugar antigo.
  void scheduleSettingsSave();
  /// Reinício de verdade (novo processo): a plataforma só pode ser trocada antes do
  /// QApplication, então reconstruir a janela no mesmo processo não mudaria nada.
  void restartWithPlatformChange();
  void persistXwaylandChoice(bool value);
  void armPlaycount(const std::string& path);
  void resumePendingScan();

  QSplitter* split_ = nullptr;  ///< divide a lista e a fila; a altura fica com o usuário

  QString rowLabel(const std::string& path, bool current) const;
  QString durationText(const std::string& path) const;
  void startReading();
  /// Metadados do cache em disco, se o arquivo não mudou desde a última leitura.
  bool cachedInfo(const std::string& path, wamp::TrackInfo* info);
  bool cachedInfoFast(const std::string& path, wamp::TrackInfo* info);
  /// Só as faixas que o cache não tem — são essas que a fila precisa ler.
  std::vector<std::string> missesFor(const std::vector<std::string>& paths);
  void setMissing(const std::string& path, bool missing);

  void showError(const QString& message);
  /// Aviso único de Delete sem foco na playlist/fila; o checkbox fica na INI.
  void showDeleteHint();

  void refresh();

  std::unique_ptr<wamp::PlayerEngine> engine_;
  // Controladores extraídos do MainWindow (item 13): fila, biblioteca e playlist.
  std::unique_ptr<QueueController> queueController_;
  std::unique_ptr<LibraryController> libraryController_;
  std::unique_ptr<PlaylistController> playlistController_;
  std::unique_ptr<wamp::MetadataScanner> scanner_;
  std::unique_ptr<wamp::ui::EqualizerDialog> eqDialog_;
  QTimer* saveStateTimer_ = nullptr;
  QTimer* playcountTimer_ = nullptr;
  std::string playcountPath_;
  std::string analysedPath_;  ///< último caminho com BPM/tonalidade gravados
  std::string attemptedPath_;  ///< última faixa cuja leitura falhou nesta reprodução
  QTimer* eqSaveTimer_ = nullptr;
  QTimer* visualTimer_ = nullptr;
  bool visualEnabled_ = true;
  int visualFps_ = 15;
  wamp::AudioAnalyzer::Frame lastVisual_{};  ///< último quadro bom, para congelar/desvanecer
  bool haveVisual_ = false;
  double visualCostP95Ms_ = 0.0;
  double visualCpuPercent_ = 0.0;
  std::chrono::steady_clock::time_point visualLast_{};
  std::unique_ptr<wamp::TagCache> cache_;
  /// MPRIS2: nome no barramento de sessão para o controle de mídia do sistema.
  std::unique_ptr<wamp::IMediaServer> mpris_;
  std::unique_ptr<wamp::Scrobbler> scrobbler_;

  /// Arquivo local da capa da faixa atual ("" = sem capa).
  std::string artPath_;
  /// Capa por álbum: a mesma que a lista usa, servida do disco em `<Cache>/covers`.
  wamp::ui::CoverCache* covers_ = nullptr;

  /// Faixa que o engine vai emendar quando a atual acabar ("" = nenhuma).
  std::string nextUpPath_;
  bool nextUpFromQueue_ = false;

  /// Tags já lidas, por caminho: `rebuildPlaylist()` desenha a lista sem esperar a fila.
  std::map<std::string, wamp::TrackInfo> metadata_;
  /// Caminhos que não abriram ao tocar: linha ganha o aviso e é pulada.
  std::set<std::string> missingFiles_;
  std::size_t metadataTotal_ = 0;
  class QLabel* queueLabel_ = nullptr;
  class QLabel* versionLabel_ = nullptr;
  class QLabel* updateNotice_ = nullptr;
  QAction* checkUpdatesAction_ = nullptr;
  QAction* installUpdateAction_ = nullptr;
  wamp::ui::UpdateChecker* updateChecker_ = nullptr;
  QString availableUpdateVersion_;
  bool installingUpdate_ = false;

  wamp::ui::DisplayPanel* display_ = nullptr;
  /// Botões de mídia na miniatura da barra de tarefas do Windows.
  std::unique_ptr<wamp::ui::WindowsTaskbar> taskbar_;
  /// Rolagem do título na taskbar (só Windows): base, deslocamento e divisão do tempo.
  QString marqueeBase_;
  int marqueeOffset_ = 0;
  int marqueeTick_ = 0;
  /// Chrome próprio: no Windows a janela é frameless e esta barra ocupa o lugar do título.
  wamp::ui::TitleBar* titleBar_ = nullptr;
  wamp::ui::RoundButton* playButton_ = nullptr;
  wamp::ui::RoundButton* pauseButton_ = nullptr;
  wamp::ui::RoundButton* stopButton_ = nullptr;
  wamp::ui::RoundButton* prevButton_ = nullptr;
  wamp::ui::RoundButton* nextButton_ = nullptr;
  wamp::ui::RoundButton* mlButton_ = nullptr;
  wamp::ui::RoundButton* playlistButton_ = nullptr;
  wamp::ui::RoundButton* eqButton_ = nullptr;
  wamp::ui::RoundButton* shuffleButton_ = nullptr;
  wamp::ui::RoundButton* repeatButton_ = nullptr;
  wamp::ui::RoundButton* muteButton_ = nullptr;
  int lastVolume_ = 80;
  /// Play com a faixa andando volta ao início (comportamento do original).
  bool restartOnPlay_ = true;
  QAction* shuffleAction_ = nullptr;
  QAction* showPathAction_ = nullptr;
  QAction* actNewPlaylist_ = nullptr;
  QAction* actOpenPlaylist_ = nullptr;
  QAction* actAddFiles_ = nullptr;
  QAction* actAddFolder_ = nullptr;
  QAction* actLibrary_ = nullptr;
  QAction* actSavePlaylist_ = nullptr;
  wamp::ui::JumpDialog* jumpDialog_ = nullptr;
  wamp::ui::HelpDialog* helpDialog_ = nullptr;
  /// Marcadores persistentes (INI): caminho, título e posição em ms.
  QVector<wamp::ui::Bookmark> bookmarks_;
  wamp::ui::ClickSlider* volumeSlider_ = nullptr;
  class QVBoxLayout* mainLayout_ = nullptr;

  /// O editor vive em janela própria (como no Winamp): a principal não muda de tamanho.
  QTimer* timer_ = nullptr;
  bool remaining_ = false;
  bool restoreSession_ = true;
  bool stopAfterCurrent_ = false;
  bool easyMove_ = false;
  bool deleteHintDismissed_ = false;
  qint64 metadataBatchStartMs_ = 0;  ///< início do lote atual (para o ETA)
  qint64 metadataLastMs_ = 0;
  qint64 metadataLastDone_ = 0;
  double metadataRate_ = 0.0;        ///< faixas por segundo (média móvel)  ///< reabrir a Biblioteca ao iniciar (D-112)
  QAction* stopAfterAction_ = nullptr;
  QAction* easyMoveAction_ = nullptr;
  /// 0 = desligado, 1 = por faixa, 2 = por álbum.
  int replayGainMode_ = 0;
  bool settingsLoaded_ = false;
  // Verdadeiro entre "desligar a posição" e o restart: o save que o restart dispara não
  // pode regravar a geometria que a opção acabou de apagar.
  bool forgetGeometry_ = false;
  // Durante o fechamento a auxiliar já foi escondida, mas o estado que vale é o de antes.
  bool closing_ = false;
  wamp::TrackInfo scrobbleTrack_;
  qint64 scrobbleStartUnix_ = 0;
  std::int64_t scrobblePlayedMs_ = 0;
  std::int64_t scrobbleLastPos_ = 0;
  bool scrobbleSent_ = false;
  /// Altura da janela com a playlist fechada (medida uma vez, no layout compacto).
  int compactHeight_ = 178;
  bool scrobbleAnnounced_ = false;
  std::unique_ptr<QSystemTrayIcon> tray_;
  std::unique_ptr<QMenu> trayMenu_;
  QActionGroup* themeGroup_ = nullptr;
  QAction* customThemeAction_ = nullptr;
  QVector<wamp::ui::Theme> savedThemes_;
  ThemeDialog* themeDialog_ = nullptr;
  wamp::ui::BatchAnalysisDialog* analysisDialog_ = nullptr;
  bool analysisRunning_ = false;
  wamp::ui::Theme themeBeforeEditor_;
  QAction* repeatAction_ = nullptr;
  QAction* visualAction_ = nullptr;
  QAction* trayPlayAction_ = nullptr;
  QAction* trayNextAction_ = nullptr;
  QAction* trayPrevAction_ = nullptr;
  QAction* trayShuffleAction_ = nullptr;
  QAction* trayRepeatAction_ = nullptr;
  QAction* trayShowAction_ = nullptr;
  // 0 = desligado, 1 = repetir a lista, 2 = repetir a faixa.
  int repeatMode_ = 0;
  bool repeatActive() const { return repeatMode_ != 0; }
  /// Fechar a janela esconde para a bandeja em vez de encerrar.
  bool closeToTray_ = false;
  /// "Sair" do menu da bandeja: deixa o closeEvent encerrar de verdade.
  bool quitting_ = false;
  std::function<void()> restartHandler_;
  bool trayNoticeShown_ = false;
  bool shuffle_ = false;
  /// Nível do sorteio, 0..1 (o "morph rate" do Winamp).
  double shuffleLevel_ = 0.5;

  // Dormir (QoL 24): o prazo é absoluto; o aviso é dado no fim da faixa, não no meio dela.
  QDateTime sleepDeadline_;
  QTimer* sleepTimer_ = nullptr;
  QTimer* sleepTick_ = nullptr;
  bool sleepStopPending_ = false;
  QAction* sleepAction_ = nullptr;
};
