#pragma once

#include <vector>

#include <QStringList>
#include <QWidget>

#include "wamp/radio.h"
#include "wamp/tag_cache.h"
#include "wamp/types.h"

class QLabel;
class QLineEdit;
class QSlider;
class QToolButton;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QAction;
class QComboBox;
class QPushButton;
class QTimer;

namespace wamp::ui {

/// Janela da Biblioteca: árvore de visões à esquerda (como o ML original), tabela de
/// faixas à direita e busca no topo. Não lê arquivos nem toca nada sozinha — pede à
/// MainWindow, que é dona do banco, da fila de metadados e do player.
class LibraryWindow final : public QWidget {
  Q_OBJECT

 public:
  /// Caixa de informação da medição de BPM/tom: o que é medido, para que serve, como medir
  /// a biblioteca inteira sem som e o critério de quem fica de fora — com o botão que abre
  /// a avaliação. Pública porque o gancho de teste abre a mesma caixa.
  void showMeasurementInfo();

  explicit LibraryWindow(QWidget* parent = nullptr);

  /// Recoloca as faixas na tabela, preservando a seleção pelo caminho.
  void setRows(const std::vector<wamp::LibraryEntry>& rows);

  /// O banco acabou de contar uma execução: a célula "Tocadas" daquela linha muda na hora.
  /// Nas visões que ordenam por tocada, a tabela é reconsultada com um respiro curto.
  void notePlay(const QString& path, int playcount);
  /// Mesma ideia para "Pulos" (recusa de estação).
  void noteSkip(const QString& path, int skips);
  void setStatus(const QString& text);
  void setSummary(const QString& text);

  wamp::LibraryView view() const;
  QString filter() const;
  /// Filtros exatos escolhidos nas caixas (vazio = todos).
  QString artistFilter() const;
  QString albumFilter() const;
  QString genreFilter() const;
  /// Enche as caixas de artista/álbum/gênero preservando a escolha atual.
  /// Quantas faixas já foram medidas (BPM/tom) para a rádio acertar o alvo. `inherited` são
  /// as que vieram de arquivo compartilhado: entram na conta da rádio, mas não são medição
  /// feita aqui — a interface mostra as duas coisas separadas.
  void setAnalysisProgress(int measured, int total, int inherited = 0);
  void setAnalysisRunning(bool running);
  /// Marca a faixa que está tocando (▶ no título). Caminho vazio limpa a marca.
  void setPlayingPath(const QString& path);
  void setRowPlaying(int row, bool playing);
  /// Caminho da faixa selecionada (ou da linha atual), para o Alt+3 resolver a Biblioteca.
  QString selectedTagInfoPath() const;
  /// Dá foco à tabela de faixas (navegação por setas ao abrir a Biblioteca).
  void focusTable();

  void setFilterOptions(const std::vector<std::string>& artists,
                        const std::vector<std::string>& albums,
                        const std::vector<std::string>& genres);
  /// Seleciona uma visão pelo índice da árvore (0 = todas). Usado também pelos testes.
  void selectView(int row);

  /// Seleciona o nó "Humor" (painel dos sliders e prévia).
  void selectDynamics();
  /// Seleciona o nó "Rádio local": a tabela passa a mostrar a prévia da estação.
  void selectStation();

  /// Prévia da estação ligada? (nó "Rádio local" selecionado)
  bool stationActive() const { return stationActive_; }

  /// Lista de humores (fábrica + salvos) vai para o combo do painel, na ordem recebida.
  void setHumorPresets(const std::vector<wamp::HumorPreset>& presets);
  /// Seleciona um preset pelo nome. Usado também pelos testes.
  void selectHumor(const QString& name);
  /// Nó de um preset de humor selecionado?
  bool humorActive() const { return humorActive_; }
  /// Rascunho dos sliders (o que a prévia mostra antes de tocar).
  wamp::HumorPoint humorDraft() const;
  double humorBlendDraft() const;
  /// Move os quatro sliders (a partir do env de teste); sem bloquear sinais, de propósito:
  /// mexer neles é modificação pendente.
  void setHumorDraft(double agitation, double tone, double stability, double blend);
  /// Aviso laranja de "modificações não aplicadas".
  void setHumorPending(bool pending);
  /// Descarta o rascunho: volta os sliders ao humor escolhido no combo.
  void revertHumorDraft();
  /// Nome e id do preset selecionado (id 0 = preset de fábrica).
  QString humorPresetName() const;
  int humorPresetId() const;

  /// Mistura da semente (0 = só a faixa, 100 = só o histórico), sem reemitir o sinal.
  void setSeedBlend(int blend);
  int seedBlend() const;

 signals:
  /// Mudou a visão ou o texto de busca: a MainWindow refaz a consulta.
  void queryChanged();
  /// Um dos filtros exatos mudou (a busca de texto já usa queryChanged).
  void filterChanged();
  void addFolderRequested();
  void refreshRequested();
  void playRequested(const QString& path);
  void playSelectionRequested(const QStringList& paths);
  void enqueueSelectionRequested(const QStringList& paths);
  /// Acrescentar à playlist (ao fim, sem tocar).
  void addToPlaylistRequested(const QStringList& paths);
  /// "Tocar estação local": a rádio usa a faixa tocando (ou a selecionada) como semente.
  void stationRequested(const QString& seedPath);
  /// "Avaliar BPM e tom" no rodapé: mede a biblioteca sem som, pelo mesmo caminho do menu.
  void analysisRequested();
  // Enfileirar no nó da estação: enche a fila a partir da semente, sem tocar nada.
  void stationQueued(const QString& seedPath);
  /// "Ver tag (Alt+3)": abre a janela de tags da faixa escolhida.
  void tagInfoRequested(const QString& path);
  /// "Atualizar tag": relê as tags do arquivo e atualiza a biblioteca e a playlist.
  void tagRefreshRequested(const QStringList& paths);
  /// Autotag em lote para as faixas escolhidas (o diálogo do lote cuida do limite de 250).
  void batchTagRequested(const QStringList& paths);
  /// O slider da semente mudou: a MainWindow guarda e refaz a prévia.
  void seedBlendChanged(int blend);
  /// Sliders do humor mudaram (ou outro preset foi escolhido): a MainWindow refaz a prévia.
  /// `dirty` = veio de um slider, então há modificação não aplicada.
  void humorPointChanged(bool dirty);
  /// "Tocar" com um preset de humor aberto: monta a estação com o rascunho atual.
  void humorApplyRequested();
  /// "Enfileirar" com um preset aberto: mesma estação, sem tocar.
  void humorEnqueueRequested();
  void humorSaveRequested();
  void humorDeleteRequested(int presetId);
  /// Clique na coluna de nota: 0 limpa, 1–5 grava.
  void ratingRequested(const QString& path, int rating);
  /// Delete na tabela: a MainWindow confirma em três camadas e tira da biblioteca.
  void removeRequested(const QStringList& paths);
  /// "Limpar biblioteca…": confirmação em três camadas e apaga tudo.
  void clearRequested();

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;
  void showCoverTip(const QPoint& globalPos, const QString& file) const;

 private:
  /// Menu do clique direito na tabela (tocar, enfileirar, estação, copiar, abrir pasta,
  /// remover). Declarado privado: só o próprio `customContextMenuRequested` o chama.
  void showContextMenu(const QPoint& position);
  void updateButtons();
  QStringList selectedPaths() const;
  void updateHumorValues();
  void applyHumorDraftFromPreset();

  QTreeWidget* tree_ = nullptr;
  QTableWidget* table_ = nullptr;
  QString playingPath_;
  QTreeWidgetItem* dynamicsItem_ = nullptr;
  /// Última visão escolhida de fato (o título não conta).
  QTreeWidgetItem* lastViewItem_ = nullptr;
  /// Avisa a MainWindow que a visão por tocada precisa ser reconsultada (debounce curto,
  /// para não refazer a consulta de milhares de linhas a cada execução contada).
  QTimer* playViewTimer_ = nullptr;
  class CoverCache* covers_ = nullptr;
  QString tipKey_;
  QPoint tipPos_;
  void schedulePlayViewRefresh();
  void touchLiveRow(int column, const QString& path, int value);
  QTreeWidgetItem* stationItem_ = nullptr;
  QWidget* stationPanel_ = nullptr;
  QLabel* stationHint_ = nullptr;
  bool analysisRunning_ = false;
  QLabel* stationProgress_ = nullptr;
  /// O "i" ao lado do texto do progresso: o número fica curto e a explicação mora aqui.
  QToolButton* stationInfoButton_ = nullptr;  ///< link "Como a medição funciona"
  QToolButton* stationRulesToggle_ = nullptr;
  QLabel* stationRulesText_ = nullptr;
  QSlider* blendSlider_ = nullptr;
  QWidget* humorPanel_ = nullptr;
  QLabel* humorTitle_ = nullptr;
  QComboBox* humorBox_ = nullptr;
  QLabel* humorPending_ = nullptr;
  QLabel* humorProgress_ = nullptr;
  QToolButton* humorInfoButton_ = nullptr;
  QToolButton* humorRulesToggle_ = nullptr;
  QLabel* humorRulesText_ = nullptr;
  QSlider* agitationSlider_ = nullptr;
  QSlider* toneSlider_ = nullptr;
  QSlider* stabilitySlider_ = nullptr;
  QSlider* humorBlendSlider_ = nullptr;
  QLabel* agitationValue_ = nullptr;
  QLabel* toneValue_ = nullptr;
  QLabel* stabilityValue_ = nullptr;
  QLabel* humorBlendValue_ = nullptr;
  QPushButton* humorSaveButton_ = nullptr;
  QPushButton* humorRemoveButton_ = nullptr;
  QPushButton* humorRevertButton_ = nullptr;
  std::vector<wamp::HumorPreset> humorPresets_;
  QWidget* searchBar_ = nullptr;
  QWidget* filterBar_ = nullptr;
  QComboBox* artistBox_ = nullptr;
  QComboBox* albumBox_ = nullptr;
  QComboBox* genreBox_ = nullptr;
  bool stationActive_ = false;
  bool humorActive_ = false;
  QLineEdit* search_ = nullptr;
  QLabel* summary_ = nullptr;
  QLabel* status_ = nullptr;
  /// Só aparece com a biblioteca medida pela metade: quando tudo já está medido, ele
  /// deixaria de ter o que fazer e só ocuparia espaço no rodapé.
  QPushButton* analysisButton_ = nullptr;
  bool analysisIncomplete_ = false;
  QPushButton* playButton_ = nullptr;
  QPushButton* queueButton_ = nullptr;
  QPushButton* addButton_ = nullptr;
  QPushButton* stationButton_ = nullptr;
  QAction* removeAction_ = nullptr;
};

}  // namespace wamp::ui
