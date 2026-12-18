#include "main_window_common.h"

using namespace wamp::ui::detail;

LibraryController::LibraryController(MainWindow* window) : w_(window) {}

LibraryController::~LibraryController() = default;

void LibraryController::openLibrary() {
  if (!library_) {
    library_ = std::make_unique<wamp::ui::LibraryWindow>(w_);
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::addFolderRequested, w_,
            [this] { addLibraryFolder(); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::refreshRequested, w_,
            [this] { rescanLibrary(); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::playRequested, w_,
            [this](const QString& path) { playFromLibrary(path); });
    // Trocou de visão ou digitou na busca: refaz a consulta (barato, é só banco).
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::queryChanged, w_,
            [this] { refreshLibrary(); });
    // Mudou artista/álbum/gênero na barra de filtros: mesma consulta, outros WHEREs.
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::filterChanged, w_,
            [this] { refreshLibrary(); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::playSelectionRequested, w_,
            [this](const QStringList& paths) {
              if (paths.isEmpty()) return;
              w_->playlistController_->addPaths(paths);
              w_->playIndex(w_->playlistController_->list_->count() - 1);
            });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::ratingRequested, w_,
            [this](const QString& path, int rating) {
              if (w_->cache_ == nullptr) return;
              w_->cache_->setRating(path.toStdString(), rating);
              w_->cache_->flush();
              refreshLibrary();
            });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::removeRequested, w_,
            [this](const QStringList& paths) { forgetLibraryTracks(paths); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::clearRequested, w_,
            [this] { clearLibrary(); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::addToPlaylistRequested, w_,
          [this](const QStringList& paths) { w_->playlistController_->appendToPlaylist(paths); });
  QObject::connect(library_.get(), &wamp::ui::LibraryWindow::enqueueSelectionRequested, w_,
            [this](const QStringList& paths) {
              if (paths.isEmpty()) return;
              // Origem 1 = biblioteca: o bloco "Na fila" mostra de onde veio.
              w_->queueController_->enqueuePaths(paths, 1);
            });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::seedBlendChanged, w_,
            [this](int blend) {
              seedBlend_ = std::clamp(blend, 0, 100);
              refreshLibrary();
            });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::stationRequested, w_,
            [this](const QString& seed) { startRadioStation(seed, true); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::stationQueued, w_,
            [this](const QString& seed) { startRadioStation(seed, false); });
    // Item 40: o atalho do rodapé cai no mesmo diálogo do menu — um caminho só.
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::analysisRequested, w_,
            &MainWindow::openBatchAnalysis);
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::tagInfoRequested, w_,
            &MainWindow::openFileInfoFor);
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::tagRefreshRequested, w_,
            &MainWindow::refreshTags);
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::batchTagRequested, w_,
            [this](const QStringList& paths) {
              wamp::ui::BatchTagDialog dialog(w_->cache_.get(), paths, w_);
              dialog.exec();
              refreshLibrary();
            });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::humorPointChanged, w_,
            [this](bool dirty) { onHumorPointChanged(dirty); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::humorApplyRequested, w_,
            [this] { applyHumorStation(true); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::humorEnqueueRequested, w_,
            [this] { applyHumorStation(false); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::humorSaveRequested, w_,
            [this] { saveHumorPreset(); });
    QObject::connect(library_.get(), &wamp::ui::LibraryWindow::humorDeleteRequested, w_,
            [this](int presetId) { removeHumorPreset(presetId); });
  }
  if (windowPositionSupported()) {
#if defined(Q_OS_WIN)
    QSettings savedSettings(settingsFile(), QSettings::IniFormat);
    QRect savedRect = savedSettings.value(QStringLiteral("window/libraryRect")).toRect();
    const int libraryRectVersion =
        savedSettings.value(QStringLiteral("window/libraryRectVersion"), 0).toInt();
    const int savedLibraryWidth =
        savedSettings.value(QStringLiteral("window/libraryWidth"), 0).toInt();
    if (libraryRectVersion < 2 && savedRect.isValid()) {
      qreal dpr = 1.0;
      if (savedLibraryWidth > 0 && savedRect.width() > 0) {
        dpr = static_cast<qreal>(savedRect.width()) / savedLibraryWidth;
      }
      if (dpr < 1.0 || dpr > 4.0) dpr = screenDprFor(w_);
      savedRect = scaleRect(savedRect, 1.0 / dpr);
    }
    const QRect libraryRect = keepOnScreen(savedRect);
    const QByteArray saved =
        savedSettings.value(QStringLiteral("window/libraryGeometry")).toByteArray();
    if (libraryRect.isValid()) {
      wamp::ui::prepareAuxiliaryChrome(library_.get());
      library_->resize(libraryRect.size());
      applyNativeWindowRect(library_.get(), libraryRect);
    } else if (!saved.isEmpty()) {
      // Migração: prepara o chrome antes de restaurar o blob antigo, que já incluía os 30 px.
      wamp::ui::prepareAuxiliaryChrome(library_.get());
      library_->restoreGeometry(saved);
    }
#else
    const QByteArray saved =
        QSettings(settingsFile(), QSettings::IniFormat)
            .value(QStringLiteral("window/libraryGeometry"))
            .toByteArray();
    if (!saved.isEmpty()) library_->restoreGeometry(saved);
#endif
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_VIEW")) {
    library_->selectView(qEnvironmentVariableIntValue("AMPLIA_LIBRARY_VIEW"));
  }
  library_->installEventFilter(w_);  // para salvar a posição quando ela se mover
  refreshHumorPresets();
  refreshLibrary();
  if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_DYNAMICS")) library_->selectDynamics();
  if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_RADIO")) {
    library_->selectStation();
    qInfo("amplia: rádio local blend=%d", seedBlend_);
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_HUMOR")) {
    library_->selectHumor(qEnvironmentVariable("AMPLIA_LIBRARY_HUMOR"));
    qInfo("amplia: humor '%s' selecionado", qPrintable(qEnvironmentVariable("AMPLIA_LIBRARY_HUMOR")));
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_HUMOR_SLIDERS")) {
    const QStringList parts = qEnvironmentVariable("AMPLIA_HUMOR_SLIDERS").split(',');
    if (parts.size() == 4) {
      library_->setHumorDraft(parts[0].toDouble(), parts[1].toDouble(), parts[2].toDouble(),
                              parts[3].toDouble() / 100.0);
      qInfo("amplia: humor sliders '%s'", qPrintable(parts.join(',')));
    }
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_HUMOR_REVERT")) {
    library_->revertHumorDraft();
    qInfo("amplia: humor revertido");
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_HUMOR_SAVE")) {
    const QString saved = qEnvironmentVariable("AMPLIA_HUMOR_SAVE");
    qInfo("amplia: salvar humor '%s' = %d", qPrintable(saved),
          saveHumorPresetNamed(saved) ? 1 : 0);
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_HUMOR_DELETE")) {
    const int id = library_->humorPresetId();
    qInfo("amplia: remover humor id=%d", id);
    removeHumorPresetNow(id);
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_HUMOR_APPLY")) {
    // Pausado: o teste não pode soltar áudio no alto-falante do usuário.
    applyHumorStation(false);
    qInfo("amplia: humor aplicado na fila (sem tocar)");
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_HUMOR_TEST")) {
    humorTestDump(qEnvironmentVariable("AMPLIA_HUMOR_TEST"));
  }
  library_->show();
  library_->raise();
  library_->activateWindow();
  library_->focusTable();
}

QString LibraryController::librarySummary(const std::vector<wamp::LibraryEntry>& rows) const {
  qint64 totalMs = 0;
  qint64 totalBytes = 0;
  for (const wamp::LibraryEntry& entry : rows) {
    totalMs += entry.info.durationMs;
    totalBytes += entry.info.fileSize;
  }
  const qint64 seconds = totalMs / 1000;
  const qint64 hours = seconds / 3600;
  const qint64 minutes = (seconds % 3600) / 60;
  QString time = MainWindow::tr("%1h %2min").arg(hours).arg(minutes);
  // Coleção grande fica mais legível em dias: "49h 34min (2 dias e 1h)".
  if (hours >= 24) {
    const qint64 days = hours / 24;
    const qint64 restHours = hours % 24;
    const QString daysPart = days == 1 ? MainWindow::tr("1 dia") : MainWindow::tr("%1 dias").arg(days);
    time += restHours == 0 ? MainWindow::tr(" (%1)").arg(daysPart)
                           : MainWindow::tr(" (%1 e %2h)").arg(daysPart).arg(restHours);
  }
  // Unidade acompanha a grandeza: acima de 1 GB o número em MB perde legibilidade.
  const double megabytes = static_cast<double>(totalBytes) / (1024.0 * 1024.0);
  const bool useGigabytes = megabytes >= 1024.0;
  const double size = useGigabytes ? megabytes / 1024.0 : megabytes;
  const QString sizeText = useGigabytes
                               ? MainWindow::tr("%1 GB").arg(QLocale().toString(size, 'f', size >= 10.0 ? 0 : 1))
                               : MainWindow::tr("%1 MB").arg(QLocale().toString(size, 'f', useGigabytes ? 0 : 1));
  QString summary = MainWindow::tr("%1 faixa(s) — %2 — %3").arg(rows.size()).arg(time).arg(sizeText);
  // Durante a Avaliação rápida o número muda a cada faixa: um placeholder é mais honesto
  // que um contador que envelhece. O total real entra quando a passada para.
  if (w_->analysisRunning_) {
    summary += MainWindow::tr(" — analisando…");
    return summary;
  }
  // Progresso da análise local (BPM/tonalidade): entra no resumo, quando há o que mostrar.
  if (w_->cache_ != nullptr) {
    std::string error;
    const wamp::TagCache::AnalysisStats stats = w_->cache_->analysisStats(&error);
    if (stats.tracks > 0) {
      const qint64 analysedSeconds = stats.milliseconds / 1000;
      const QString analysedTime =
          analysedSeconds >= 3600
              ? MainWindow::tr("%1h %2min").arg(analysedSeconds / 3600).arg((analysedSeconds % 3600) / 60)
              : MainWindow::tr("%1min").arg(std::max<qint64>(1, analysedSeconds / 60));
      summary += MainWindow::tr(" — %1 analisada(s) (%2)").arg(stats.tracks).arg(analysedTime);
      // Herdada não é medição feita aqui: entra no resumo com nome próprio (F5, rodapé).
      if (stats.inherited > 0) summary += MainWindow::tr(", %1 herdada(s)").arg(stats.inherited);
    }
  }
  return summary;
}

void LibraryController::refreshLibrary() {
  if (!library_ || !w_->cache_) return;

  // Nó "Rádio local": a tabela é a prévia da estação, não uma consulta à biblioteca.
  if (library_->stationActive()) {
    library_->setSeedBlend(seedBlend_);
    {
      std::string progressError;
      const wamp::TagCache::AnalysisStats progress = w_->cache_->analysisStats(&progressError);
      library_->setAnalysisProgress(progress.tracks, progress.totalTracks,
                                    progress.inherited);
    }
    const std::vector<wamp::LibraryEntry> rows = stationRows();
    library_->setRows(rows);
    if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_RADIO")) {
      qInfo("amplia: prévia da rádio %d faixa(s) blend=%d", static_cast<int>(rows.size()),
            seedBlend_);
    }
    library_->setSummary(
        rows.empty()
            ? MainWindow::tr("A prévia aparece quando a faixa tocando (ou a última tocada) estiver na "
                 "biblioteca.")
            : MainWindow::tr("%1 faixa(s) na estação · semente: %2% do que venho ouvindo")
                  .arg(rows.size())
                  .arg(seedBlend_));
    return;
  }

  // Nó de um humor: a tabela é a prévia do clima, com os sliders do jeito que estão agora.
  if (library_->humorActive()) {
    {
      std::string progressError;
      const wamp::TagCache::AnalysisStats progress = w_->cache_->analysisStats(&progressError);
      library_->setAnalysisProgress(progress.tracks, progress.totalTracks,
                                    progress.inherited);
    }
    const std::vector<wamp::LibraryEntry> rows = humorRows();
    library_->setRows(rows);
    if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_HUMOR")) {
      qInfo("amplia: prévia do humor %d faixa(s) '%s' ag=%.0f tom=%.0f est=%.0f mistura=%.2f",
            static_cast<int>(rows.size()), qPrintable(library_->humorPresetName()),
            humorPoint_.agitation, humorPoint_.tone, humorPoint_.stability, humorBlend_);
    }
    std::string statsError;
    const wamp::TagCache::AnalysisStats stats = w_->cache_->analysisStats(&statsError);
    library_->setSummary(
        rows.empty()
            ? MainWindow::tr("A prévia aparece quando a biblioteca tiver faixas para comparar.")
            : MainWindow::tr("%1 faixa(s) · %2 de %3 medidas · %4% clima, %5% do que venho ouvindo")
                  .arg(rows.size())
                  .arg(stats.tracks)
                  .arg(stats.totalTracks)
                  .arg(100 - static_cast<int>(humorBlend_ * 100.0 + 0.5))
                  .arg(static_cast<int>(humorBlend_ * 100.0 + 0.5)) +
            (stats.inherited > 0 ? MainWindow::tr(" · %1 herdada(s)").arg(stats.inherited) : QString()));
    return;
  }

  // Rápido de propósito: só lê o banco. Varrer pastas de rede leva segundos, então isso
  // fica no rescanLibrary(), que o usuário dispara (ou que roda ao adicionar uma pasta).
  std::string error;
  libraryRoots_ = w_->cache_->roots(&error);
  if (libraryRoots_.empty()) {
    library_->setRows({});
    library_->setSummary(MainWindow::tr("Nenhuma pasta na biblioteca. Use “Adicionar pasta…”."));
    w_->updateMetadataStatus();
    return;
  }

  // As caixas de filtro refletem o banco: recarregar aqui mantém a lista de artistas certa
  // depois de uma pasta nova ou de uma remoção.
  library_->setFilterOptions(w_->cache_->distinctValues("artist", &error),
                             w_->cache_->distinctValues("album", &error),
                             w_->cache_->distinctValues("genre", &error));

  std::vector<wamp::LibraryEntry> rows =
      w_->cache_->queryLibrary(library_->view(), library_->filter().toStdString(), 3, &error,
                           library_->artistFilter().toStdString(),
                           library_->albumFilter().toStdString(),
                           library_->genreFilter().toStdString());

  // A consulta é sobre o banco inteiro; a Biblioteca mostra só o que está sob as raízes.
  rows.erase(std::remove_if(rows.begin(), rows.end(),
                            [this](const wamp::LibraryEntry& entry) {
                              const std::string& path = entry.info.path;
                              return !std::any_of(libraryRoots_.begin(), libraryRoots_.end(),
                                                  [&path](const std::string& root) {
                                                    return path.compare(0, root.size(), root) == 0;
                                                  });
                            }),
             rows.end());

  library_->setRows(rows);
  {
    // Item 40: o atalho do rodapé depende de saber quanto falta. A conta é a mesma do
    // resumo; ela também decide se o botão aparece e zera quando a biblioteca fecha.
    std::string analysisError;
    const wamp::TagCache::AnalysisStats analysis = w_->cache_->analysisStats(&analysisError);
    library_->setAnalysisProgress(analysis.tracks, analysis.totalTracks, analysis.inherited);
  }
  library_->setSummary(librarySummary(rows));
  w_->updateMetadataStatus();
}

void LibraryController::forgetLibraryTracks(const QStringList& paths) {
  if (!library_ || w_->cache_ == nullptr || paths.isEmpty()) return;
  const int count = paths.size();
  if (!wamp::ui::confirmDestructive(
          library_.get(), MainWindow::tr("Remover da biblioteca"),
          MainWindow::tr("Tirar %n faixa(s) da biblioteca?\n\nOs arquivos continuam no disco.", nullptr, count),
          MainWindow::tr("A remoção é permanente para esta biblioteca: essas faixas não voltam na próxima "
             "varredura. Para trazê-las de novo, use “Adicionar pasta…” na pasta delas."),
          MainWindow::tr("Remover"))) {
    return;
  }
  std::vector<std::string> list;
  list.reserve(static_cast<std::size_t>(count));
  for (const QString& path : paths) list.push_back(path.toStdString());
  std::string error;
  const std::size_t removed = w_->cache_->forgetTracks(list, &error);
  w_->cache_->flush();
  refreshLibrary();
  w_->statusBar()->showMessage(
      removed == 0 ? MainWindow::tr("Nada foi removido (%1)").arg(QString::fromStdString(error))
                   : MainWindow::tr("%1 faixa(s) fora da biblioteca (os arquivos ficaram)").arg(removed),
      5000);
}

void LibraryController::clearLibrary() {
  if (!library_ || w_->cache_ == nullptr) return;
  std::string error;
  const auto rows = w_->cache_->queryLibrary(wamp::LibraryView::All, std::string(), 3, &error);
  if (!wamp::ui::confirmDestructive(
          library_.get(), MainWindow::tr("Limpar biblioteca"),
          MainWindow::tr("Apagar a biblioteca inteira (%n faixa(s))?", nullptr, static_cast<int>(rows.size())),
          MainWindow::tr("Isto é permanente: o índice, as pastas registradas e a fila de indexação serão "
             "apagados. Os arquivos de música não são tocados."),
          MainWindow::tr("Limpar"))) {
    return;
  }
  if (!w_->cache_->clearLibrary(&error)) {
    w_->statusBar()->showMessage(MainWindow::tr("Não foi possível limpar: %1").arg(QString::fromStdString(error)),
                             6000);
    return;
  }
  w_->cache_->flush();
  refreshLibrary();
  w_->statusBar()->showMessage(MainWindow::tr("Biblioteca limpa — adicione uma pasta para começar de novo"), 6000);
}

void LibraryController::saveTrackAnalysis() {
  if (w_->cache_ == nullptr || w_->engine_ == nullptr) return;
  const wamp::TrackInfo info = w_->engine_->track();
  if (info.path.empty()) return;
  if (info.path == w_->analysedPath_) return;  // já gravado nesta passagem
  // Uma tentativa por reprodução: o laço roda a cada 5 s, e contar a cada volta queimaria
  // as duas tentativas em dez segundos.
  if (info.path == w_->attemptedPath_) return;
  const wamp::TrackAnalysis analysis = w_->engine_->trackAnalysis();
  // Amostra inteira (12 s) antes de gravar: meia faixa dá BPM errado. O que mudou é a
  // frequência da pergunta, não o tamanho da prova.
  if (!analysis.valid || analysis.seconds < 12.0) return;

  // Regra do item 36: contagem de tempo não é prova de que ali há música. Uma faixa que
  // começa com 40 s de diálogo entregava um BPM qualquer com confiança baixa e ficava
  // "analisada" para sempre. Agora grava quando o resultado parece música E a confiança
  // chega ao piso; se chegar à meta, grava na hora, sem esperar as outras janelas.
  QSettings settings(settingsFile(), QSettings::IniFormat);
  const int attempts =
      std::clamp(settings.value(QStringLiteral("analysis/attempts"), 3).toInt(), 1, 6);
  const int floorConfidence =
      std::clamp(settings.value(QStringLiteral("analysis/minConfidence"), 40).toInt(), 0, 100);
  const int stopConfidence =
      std::clamp(settings.value(QStringLiteral("analysis/stopConfidence"), 60).toInt(), 0, 100);
  const int windows = static_cast<int>(analysis.seconds / 12.0);
  const bool looksMusical = analysis.bpm >= 40.0f && analysis.bpm <= 300.0f &&
                            analysis.keyPitchClass >= 0;
  const int confidence = static_cast<int>(analysis.confidence);
  if (qEnvironmentVariableIsSet("AMPLIA_ANALYSIS_LOG")) {
    qInfo("amplia: análise %s janelas=%d bpm=%.1f conf=%d", qPrintable(QString::fromStdString(info.path)),
          windows, analysis.bpm, confidence);
  }
  // Critério único da avaliação (D-164): a tentativa conta igual no lote e ao tocar. Faixa
  // que já falhou duas vezes, ou que foi marcada "não medir" (estado 3), não é sondada de
  // novo pela reprodução — o trabalho dela é outro.
  wamp::TagCache::AnalysisInfo known;
  if (w_->cache_->analysisInfo(info.path, &known)) {
    if (known.state == 3 || known.attempts >= 2) {
      w_->attemptedPath_ = info.path;
      return;
    }
    // Já medida: uma leitura ruim agora não desfaz uma medição boa. Medir de novo só faz
    // sentido com "re-medir" explícito, e é isso que o lote oferece.
    if (known.analyzed != 0) {
      w_->analysedPath_ = info.path;
      return;
    }
  }
  if (!looksMusical || confidence < floorConfidence) {
    // Fica pendente, mas com o motivo e a tentativa contados: é isso que faz a faixa de
    // introdução falada aparecer em "Faixas não medidas" em vez de ser sondada para sempre.
    const char* reason =
        analysis.bpm <= 0.0f || analysis.bpm < 40.0f || analysis.bpm > 300.0f
            ? "sem batida"
            : (analysis.keyPitchClass < 0 ? "sem tom" : "confiança baixa");
    w_->cache_->noteAnalysisFailure(info.path, reason);
    w_->cache_->flush();
    w_->attemptedPath_ = info.path;
    if (windows >= attempts) {
      qInfo("amplia: análise descartada (%s) janelas=%d bpm=%.1f conf=%d",
            qPrintable(QString::fromStdString(info.path)), windows, analysis.bpm, confidence);
    }
    return;
  }
  if (confidence < stopConfidence && windows < attempts) return;

  w_->cache_->saveAnalysis(info.path, analysis.bpm, analysis.keyPitchClass, analysis.keyMajor,
                       confidence, analysis.seconds);
  w_->cache_->flush();
  w_->analysedPath_ = info.path;
  refreshLibrary();
}

void LibraryController::markTrackDoNotMeasure(const QString& path) {
  if (w_->cache_ == nullptr || path.isEmpty()) return;
  std::string error;
  if (w_->cache_->markDoNotMeasure(path.toStdString(), &error)) {
    w_->statusBar()->showMessage(MainWindow::tr("Faixa marcada como não medir"), 4000);
    refreshLibrary();
  } else {
    w_->statusBar()->showMessage(MainWindow::tr("Não foi possível marcar a faixa: %1")
                                 .arg(QString::fromStdString(error)), 5000);
  }
}

void LibraryController::rescanLibrary() {
  // A lista de raízes pode estar vazia por nunca se ter aberto a Biblioteca nesta sessão:
  // reler do banco aqui evita varrer "nada" e achar que a pasta está vazia.
  if (w_->cache_ != nullptr) {
    std::string error;
    const std::vector<std::string> roots = w_->cache_->roots(&error);
    if (error.empty()) libraryRoots_ = roots;
  }
  // A varredura não depende da janela estar aberta: ela só atualiza a interface se
  // estiver (o índice é do banco).
  if (w_->cache_ == nullptr || w_->scanner_ == nullptr) return;

  w_->statusBar()->showMessage(MainWindow::tr("Procurando arquivos nas pastas da biblioteca…"));
  QApplication::setOverrideCursor(Qt::WaitCursor);

  std::string error;
  // A varredura é incremental: cada arquivo leva tamanho e mtime, e só entra na fila o que
  // é novo ou mudou no disco desde a última leitura (D-129).
  std::vector<wamp::TrackStamp> stamps;
  // Removidas pelo usuário: não voltam na varredura (D-108).
  const auto ignoredPaths = w_->cache_->ignoredPaths(&error);
  const std::set<std::string> ignored(ignoredPaths.begin(), ignoredPaths.end());
  for (const auto& root : w_->cache_->roots(&error)) {
    int folders = 0;
    int skipped = 0;
    const QStringList files = expandAudioPaths({QString::fromStdString(root)}, &folders, &skipped);
    for (const QString& file : files) {
      const std::string path = file.toStdString();
      if (ignored.count(path) > 0) continue;
      const QFileInfo info(file);
      stamps.push_back({path, static_cast<std::int64_t>(info.size()),
                        static_cast<std::int64_t>(info.lastModified().toMSecsSinceEpoch())});
    }
  }
  const std::vector<std::string> stale = w_->cache_->staleFiles(stamps, &error);

  QApplication::restoreOverrideCursor();
  w_->statusBar()->clearMessage();

  if (!stale.empty()) {
    // Grava a fila antes de começar: se o app morrer no meio, a próxima execução retoma.
    w_->cache_->queueScan(stale);
    w_->metadataTotal_ += stale.size();
    w_->scanner_->enqueueAll(stale);
    w_->statusBar()->showMessage(
        MainWindow::tr("%1 faixa(s) nova(s) ou alterada(s) na biblioteca").arg(stale.size()), 6000);
  }
  refreshLibrary();
}

void LibraryController::addLibraryFolder() {
  QWidget* const dialogParent = library_ ? static_cast<QWidget*>(library_.get()) : w_;
  const QString dir = QFileDialog::getExistingDirectory(
      dialogParent, MainWindow::tr("Pasta para adicionar à biblioteca"));
  if (dir.isEmpty() || !w_->cache_) return;

  std::string error;
  if (!w_->cache_->addRoot(dir.toStdString(), &error)) {
    w_->statusBar()->showMessage(MainWindow::tr("Não foi possível salvar a pasta: %1")
                                 .arg(QString::fromStdString(error)),
                             6000);
    return;
  }

  int folders = 0;
  int ignored = 0;
  const QStringList files = expandAudioPaths({dir}, &folders, &ignored);

  // rescanLibrary já compara tamanho/mtime de todas as raízes: a pasta nova entra junto
  // com o que tiver mudado nas antigas, e uma faixa intocada não é reaberta.
  rescanLibrary();
  w_->statusBar()->showMessage(MainWindow::tr("%1 faixa(s) na biblioteca").arg(files.size()), 6000);
}

void LibraryController::recordSkipIfEarly(std::size_t nextIndex) {
  if (w_->cache_ == nullptr || w_->playlistController_->playlist_ == nullptr || w_->engine_ == nullptr) return;
  const std::size_t current = w_->playlistController_->playlist_->currentIndex();
  const std::vector<std::string>& items = w_->playlistController_->playlist_->items();
  if (current >= items.size() || current == nextIndex) return;
  // Só conta pulo se a faixa começou e foi interrompida cedo: parar, terminar ou pular
  // de uma faixa que já estava no fim não são recusa.
  const std::int64_t position = w_->engine_->positionMs();
  const bool playing = w_->engine_->state() == wamp::PlaybackState::Playing ||
                       w_->engine_->state() == wamp::PlaybackState::Paused;
  if (!playing || position <= 0 || position >= 30000) return;

  const std::string& path = items.at(current);
  wamp::RadioContext context;
  wamp::TrackInfo info;
  if (w_->cache_->lookupFast(path, &info)) {
    context.genre = info.genre;
    context.artist = info.artist;
  }
  float bpm = 0.0f;
  int keyPc = -1;
  int keyMajor = 0;
  bool analysed = false;
  if (w_->cache_->analysisFor(path, &bpm, &keyPc, &keyMajor, &analysed) && analysed) {
    context.bpmBucket = wamp::radioBpmBucket(bpm);
    context.keyCamelot = wamp::radioCamelot(keyPc, keyMajor);
  } else if (info.bpmTag > 0.0f) {
    context.bpmBucket = wamp::radioBpmBucket(info.bpmTag);
    context.keyCamelot = wamp::radioCamelot(info.keyPcTag, info.keyMajorTag);
  }
  w_->cache_->recordRadioEvent(path, 0, context);
  if (library_) {
    const int skips = w_->cache_->skipsFor(path);
    if (skips > 0) library_->noteSkip(QString::fromStdString(path), skips);
  }
}

wamp::RadioMix LibraryController::stationMix(const QString& seedPath,
                                      std::vector<wamp::RadioCandidate>* pool) {
  wamp::RadioMix mix;
  if (w_->cache_ == nullptr) return mix;
  std::string error;
  std::vector<wamp::RadioSeed> recent = w_->cache_->recentPlays(5, &error);

  // Semente: a faixa tocando manda; sem reprodução, usa a que veio da Biblioteca; sem
  // nenhuma das duas, a última que tocou — a estação nunca fica sem ponto de partida.
  QString seed = seedPath;
  if (seed.isEmpty() && w_->playlistController_->playlist_ != nullptr && !w_->playlistController_->playlist_->items().empty()) {
    const std::size_t index = w_->playlistController_->playlist_->currentIndex();
    if (index < w_->playlistController_->playlist_->items().size()) {
      seed = QString::fromStdString(w_->playlistController_->playlist_->items().at(index));
    }
  }
  if (seed.isEmpty() && !recent.empty()) seed = QString::fromStdString(recent.front().path);
  if (seed.isEmpty()) return mix;

  std::vector<wamp::RadioCandidate> candidates = w_->cache_->radioPool(&error);
  const std::string seedUtf8 = seed.toStdString();
  for (const wamp::RadioCandidate& candidate : candidates) {
    if (candidate.path != seedUtf8) continue;
    mix.track.path = candidate.path;
    mix.track.artist = candidate.artist;
    mix.track.album = candidate.album;
    mix.track.genre = candidate.genre;
    mix.track.year = candidate.year;
    mix.track.bpm = candidate.bpm;
    mix.track.keyPc = candidate.keyPc;
    mix.track.keyMajor = candidate.keyMajor;
    break;
  }
  if (pool != nullptr) *pool = std::move(candidates);
  if (mix.track.path.empty()) return mix;

  // O "clima de agora" não inclui a própria faixa: a estação já parte dela.
  recent.erase(std::remove_if(recent.begin(), recent.end(),
                              [&seedUtf8](const wamp::RadioSeed& item) {
                                return item.path == seedUtf8;
                              }),
               recent.end());
  mix.history = wamp::radioHistorySeed(recent);
  mix.blend = std::clamp(seedBlend_, 0, 100) / 100.0;
  return mix;
}

std::size_t LibraryController::artistCap() const {
  if (w_->cache_ == nullptr) return 2;
  std::string error;
  const wamp::TagCache::AnalysisStats stats = w_->cache_->analysisStats(&error);
  // Com pouca coisa medida, repetir artista é o que garante a estação soar coerente; com
  // base grande, dá para abrir espaço sem perder o fio.
  return stats.tracks >= 500 ? 3 : 2;
}

std::vector<wamp::LibraryEntry> LibraryController::stationRows() {
  std::vector<wamp::LibraryEntry> rows;
  if (w_->cache_ == nullptr) return rows;
  std::vector<wamp::RadioCandidate> pool;
  const wamp::RadioMix mix = stationMix(QString(), &pool);
  if (mix.track.path.empty()) return rows;
  // A prévia é longa de propósito: dá para ler como a biblioteca se conecta. A fila da
  // estação continua nascendo em blocos, no Tocar.
  const std::vector<std::string> picked = wamp::radioPick(mix, pool, kPreviewRows, 7, artistCap());
  rows.reserve(picked.size());
  for (const std::string& path : picked) {
    wamp::LibraryEntry entry;
    // O pool traz o que a rádio pontua; título e duração vêm do cache de tags.
    if (!w_->cache_->lookupFast(path, &entry.info)) continue;
    entry.info.path = path;
    for (const wamp::RadioCandidate& candidate : pool) {
      if (candidate.path != path) continue;
      entry.rating = candidate.rating;
      entry.playcount = candidate.plays;
      entry.skips = candidate.skips;
      entry.reason = wamp::radioReason(mix, candidate);
      break;
    }
    rows.push_back(std::move(entry));
  }
  return rows;
}

wamp::RadioMix LibraryController::humorMix() {
  wamp::RadioMix mix;
  if (w_->cache_ == nullptr) return mix;
  std::string error;
  mix.hasHumor = true;
  mix.humor = humorPoint_;
  mix.genres = humorGenres_;
  mix.blend = std::clamp(humorBlend_, 0.0, 1.0);
  // O outro lado da mistura é o histórico — o mesmo centroide das últimas 5 da Rádio local.
  mix.history = wamp::radioHistorySeed(w_->cache_->recentPlays(5, &error));
  return mix;
}

std::vector<wamp::LibraryEntry> LibraryController::humorRows() {
  std::vector<wamp::LibraryEntry> rows;
  if (w_->cache_ == nullptr) return rows;
  std::string error;
  std::vector<wamp::RadioCandidate> pool = w_->cache_->radioPool(&error);
  if (pool.empty()) return rows;
  const wamp::RadioMix mix = humorMix();
  const std::vector<std::string> picked = wamp::radioPick(mix, pool, kPreviewRows, 7, artistCap());
  rows.reserve(picked.size());
  for (const std::string& path : picked) {
    wamp::LibraryEntry entry;
    if (!w_->cache_->lookupFast(path, &entry.info)) continue;
    entry.info.path = path;
    for (const wamp::RadioCandidate& candidate : pool) {
      if (candidate.path != path) continue;
      entry.rating = candidate.rating;
      entry.playcount = candidate.plays;
      entry.skips = candidate.skips;
      entry.reason = wamp::radioReason(mix, candidate);
      break;
    }
    rows.push_back(std::move(entry));
  }
  return rows;
}

void LibraryController::refreshHumorPresets() {
  if (w_->cache_ == nullptr || library_ == nullptr) return;
  std::string error;
  std::vector<wamp::HumorPreset> presets = wamp::factoryHumorPresets();
  for (const wamp::HumorPreset& saved : w_->cache_->humorPresets(&error)) presets.push_back(saved);
  library_->setHumorPresets(presets);
}

void LibraryController::onHumorPointChanged(bool dirty) {
  if (library_ == nullptr) return;
  // O rascunho manda na prévia; o léxico vem do preset aberto (mover o ponto não troca gênero).
  humorPoint_ = library_->humorDraft();
  humorBlend_ = library_->humorBlendDraft();
  const QString name = library_->humorPresetName();
  humorGenres_.clear();
  if (w_->cache_ != nullptr && !name.isEmpty()) {
    std::string error;
    std::vector<wamp::HumorPreset> presets = wamp::factoryHumorPresets();
    for (const wamp::HumorPreset& saved : w_->cache_->humorPresets(&error)) presets.push_back(saved);
    for (const wamp::HumorPreset& preset : presets) {
      if (QString::fromStdString(preset.name) != name) continue;
      humorGenres_ = preset.genres;
      break;
    }
  }
  library_->setHumorPending(dirty);
  refreshLibrary();
}

void LibraryController::applyHumorStation(bool autoplay) {
  if (w_->cache_ == nullptr || library_ == nullptr) return;
  humorPoint_ = library_->humorDraft();
  humorBlend_ = library_->humorBlendDraft();
  library_->setHumorPending(false);
  startHumorStation(autoplay);
}

void LibraryController::startHumorStation(bool autoplay) {
  if (w_->cache_ == nullptr) return;
  std::string error;
  std::vector<wamp::RadioCandidate> pool = w_->cache_->radioPool(&error);
  if (pool.empty()) {
    w_->statusBar()->showMessage(MainWindow::tr("Biblioteca vazia: nada para sugerir ainda"), 4000);
    return;
  }
  const std::vector<std::string> picked = wamp::radioPick(humorMix(), pool, 20, 7, artistCap());
  if (picked.empty()) {
    w_->statusBar()->showMessage(MainWindow::tr("Nenhuma faixa parecida o bastante para a estação"), 4000);
    return;
  }
  stationPlayed_.clear();
  stationPlayed_.insert(picked.begin(), picked.end());
  // Fila própria, origem 2 (estação). Tocando, a primeira escolha abre em pausa? Não: abrir
  // com o player agora, que é o que "Tocar" promete. Enfileirando, nada toca.
  const std::size_t first = autoplay ? 1 : 0;
  stationRunning_ = true;
  stationHumor_ = true;
  stationSeedPath_.clear();
  w_->queueController_->pathQueue_.clear();
  for (std::size_t i = first; i < picked.size(); ++i) {
    w_->queueController_->pathQueue_.push_back({picked[i], 2, std::string()});
  }
  // A estação alimenta a fila, e a fila é onde o usuário vê o que vem — abrir o painel é
  // parte de começar a estação. `setVisible(true)` sozinho não bastava: o refresh seguinte
  // reaplicava a preferência salva e fechava a caixa no mesmo instante.
  w_->queueController_->queuePanelUserHidden_ = false;
  w_->queueController_->refreshQueuePanel();
  if (autoplay) {
    w_->openPath(QString::fromStdString(picked.front()), true, false);
    // openPath mexe na playlist e repinta; reabrir aqui garante o painel depois disso.
    w_->queueController_->queuePanelUserHidden_ = false;
    w_->queueController_->refreshQueuePanel();
  }
  const QString preset = library_ != nullptr ? library_->humorPresetName() : QString();
  w_->scheduleSettingsSave();
  w_->statusBar()->showMessage(MainWindow::tr("Estação de humor: %1 faixa(s) · %2")
                               .arg(picked.size())
                               .arg(preset.isEmpty() ? MainWindow::tr("humor") : preset),
                           4000);
}

void LibraryController::saveHumorPreset() {
  if (w_->cache_ == nullptr || library_ == nullptr) return;
  const QString current = library_->humorPresetName();
  const QString suggestion =
      current.isEmpty() ? MainWindow::tr("Meu humor") : MainWindow::tr("%1 (variação)").arg(current);
  bool ok = false;
  const QString name = QInputDialog::getText(library_.get(), MainWindow::tr("Salvar humor"),
                                             MainWindow::tr("Nome do humor:"), QLineEdit::Normal, suggestion,
                                             &ok)
                           .trimmed();
  if (!ok || name.isEmpty()) return;
  saveHumorPresetNamed(name);
}

bool LibraryController::saveHumorPresetNamed(const QString& name) {
  if (w_->cache_ == nullptr || library_ == nullptr || name.trimmed().isEmpty()) return false;
  wamp::HumorPreset preset;
  preset.factory = false;
  preset.name = name.toStdString();
  preset.point = library_->humorDraft();
  preset.blend = library_->humorBlendDraft();
  preset.genres = humorGenres_;
  std::string error;
  const int id = w_->cache_->addHumorPreset(preset, &error);
  // Writes vivem numa transação: sem commit, o preset sumiria se o app fechasse à força.
  w_->cache_->flush();
  if (id <= 0) {
    w_->statusBar()->showMessage(MainWindow::tr("Não deu para salvar: %1").arg(QString::fromStdString(error)),
                             6000);
    return false;
  }
  refreshHumorPresets();
  library_->selectHumor(name);
  w_->statusBar()->showMessage(MainWindow::tr("Humor “%1” salvo").arg(name), 4000);
  return true;
}

void LibraryController::removeHumorPreset(int presetId) {
  if (w_->cache_ == nullptr || library_ == nullptr || presetId <= 0) return;
  const auto answer = QMessageBox::question(library_.get(), MainWindow::tr("Remover humor"),
                                            MainWindow::tr("Remover este humor salvo? As faixas não mudam."),
                                            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  if (answer != QMessageBox::Yes) return;
  removeHumorPresetNow(presetId);
}

void LibraryController::removeHumorPresetNow(int presetId) {
  if (w_->cache_ == nullptr || library_ == nullptr || presetId <= 0) return;
  std::string error;
  const bool removed = w_->cache_->removeHumorPreset(presetId, &error);
  w_->cache_->flush();
  if (!removed) {
    w_->statusBar()->showMessage(MainWindow::tr("Não deu para remover: %1").arg(QString::fromStdString(error)),
                             6000);
    return;
  }
  refreshHumorPresets();
  refreshLibrary();
}

void LibraryController::humorTestDump(const QString& presetName) {
  if (w_->cache_ == nullptr) return;
  std::string error;
  std::vector<wamp::HumorPreset> presets = wamp::factoryHumorPresets();
  for (const wamp::HumorPreset& saved : w_->cache_->humorPresets(&error)) presets.push_back(saved);

  const QString wanted = presetName.trimmed().toLower();
  const wamp::HumorPreset* chosen = nullptr;
  for (const wamp::HumorPreset& preset : presets) {
    if (QString::fromStdString(preset.name).toLower() == wanted) {
      chosen = &preset;
      break;
    }
  }
  if (chosen == nullptr) {
    qInfo("amplia: humor '%s' não existe", qPrintable(presetName));
    return;
  }

  std::vector<wamp::RadioCandidate> pool = w_->cache_->radioPool(&error);
  const std::vector<wamp::RadioSeed> recent = w_->cache_->recentPlays(5, &error);
  wamp::RadioMix mix;
  mix.hasHumor = true;
  mix.humor = chosen->point;
  mix.genres = chosen->genres;
  mix.blend = std::clamp(chosen->blend, 0.0, 1.0);
  mix.history = wamp::radioHistorySeed(recent);

  int measured = 0;
  for (const wamp::RadioCandidate& candidate : pool) {
    if (candidate.bpm > 0.0) ++measured;
  }
  const std::vector<std::string> picked = wamp::radioPick(mix, pool, 10, 7, artistCap());
  qInfo("amplia: humor '%s' agitação=%.0f tom=%.0f estabilidade=%.0f mistura=%.2f",
        qPrintable(QString::fromStdString(chosen->name)), chosen->point.agitation,
        chosen->point.tone, chosen->point.stability, mix.blend);
  qInfo("amplia: léxico='%s' · pool %d faixas, %d com BPM medido/tag",
        chosen->genres.c_str(), static_cast<int>(pool.size()), measured);
  for (const std::string& path : picked) {
    for (const wamp::RadioCandidate& candidate : pool) {
      if (candidate.path != path) continue;
      const wamp::HumorReading reading =
          wamp::radioHumorReading(candidate.bpm, candidate.keyPc, candidate.keyMajor);
      qInfo("  %.3f  ag=%.0f tom=%.0f  %s | %s | %s", wamp::radioScore(mix, candidate),
            reading.agitation, reading.tone, candidate.artist.c_str(),
            candidate.album.c_str(), candidate.genre.c_str());
      break;
    }
  }
  if (!AMPLIA_TEST_HOOK("AMPLIA_HUMOR_WRITE")) return;

  // Ida e volta da persistência sem UI: gravar, recusar nome repetido, renomear, listar e
  // remover. Só roda com o hook explícito e sempre apaga o que criou.
  wamp::HumorPreset sample = *chosen;
  sample.name = "Teste automático";
  sample.factory = false;
  sample.point.agitation = 42.0;
  sample.point.tone = 43.0;
  sample.point.stability = 44.0;
  sample.blend = 0.25;
  sample.genres = "rock, jazz";
  error.clear();
  const int id = w_->cache_->addHumorPreset(sample, &error);
  qInfo("amplia: gravar preset id=%d erro='%s'", id, error.c_str());
  if (id <= 0) return;
  const int repeated = w_->cache_->addHumorPreset(sample, &error);
  qInfo("amplia: nome repetido devolveu id=%d erro='%s'", repeated, error.c_str());
  const bool renamed = w_->cache_->renameHumorPreset(id, "Teste automático 2", &error);
  qInfo("amplia: renomear=%d", renamed ? 1 : 0);
  for (const wamp::HumorPreset& saved : w_->cache_->humorPresets(&error)) {
    qInfo("  salvo id=%d nome='%s' ag=%.0f tom=%.0f est=%.0f mistura=%.2f fábrica=%d generos='%s'",
          saved.id, saved.name.c_str(), saved.point.agitation, saved.point.tone,
          saved.point.stability, saved.blend, saved.factory ? 1 : 0, saved.genres.c_str());
  }
  qInfo("amplia: remover=%d", w_->cache_->removeHumorPreset(id, &error) ? 1 : 0);
  qInfo("amplia: restam %d preset(s) salvos",
        static_cast<int>(w_->cache_->humorPresets(&error).size()));
}

void LibraryController::maybeReplenishStation() {
  if (!stationRunning_ || w_->cache_ == nullptr) return;
  // Só repõe quando está acabando: encher de novo a cada faixa faria a fila crescer sem fim.
  constexpr std::size_t kLowWater = 5;
  if (w_->queueController_->pathQueue_.size() >= kLowWater) return;

  std::vector<wamp::RadioCandidate> pool;
  wamp::RadioMix mix;
  if (stationHumor_) {
    std::string error;
    pool = w_->cache_->radioPool(&error);
    mix = humorMix();
  } else {
    mix = stationMix(stationSeedPath_, &pool);
  }
  if (mix.track.path.empty() || pool.empty()) return;

  // O que já está na fila (ou tocando) não volta: a reposição é continuação, não repetição.
  std::vector<std::string> known;
  known.reserve(w_->queueController_->pathQueue_.size() + 1);
  for (const QueueEntry& entry : w_->queueController_->pathQueue_) known.push_back(entry.path);
  const wamp::TrackInfo playing = w_->engine_->track();
  if (!playing.path.empty()) known.push_back(playing.path);

  auto isKnown = [&known](const std::string& path) {
    return std::find(known.begin(), known.end(), path) != known.end();
  };
  auto collectFresh = [&](bool skipPlayed) {
    std::vector<wamp::RadioCandidate> fresh;
    fresh.reserve(pool.size());
    for (const wamp::RadioCandidate& candidate : pool) {
      if (isKnown(candidate.path)) continue;
      if (skipPlayed && stationPlayed_.count(candidate.path) != 0) continue;
      fresh.push_back(candidate);
    }
    return fresh;
  };

  std::vector<wamp::RadioCandidate> fresh = collectFresh(true);
  std::vector<std::string> picked = wamp::radioPick(mix, fresh, 20, 7, artistCap());
  bool reusedPlayed = false;
  if (picked.empty()) {
    // O pool inédito da sessão acabou (ou nenhuma inédita passou no corte de pontuação):
    // só então a repetição é liberada, e ainda assim fica de fora o que está na fila ou
    // tocando agora.
    fresh = collectFresh(false);
    if (fresh.empty()) return;
    picked = wamp::radioPick(mix, fresh, 20, 7, artistCap());
    reusedPlayed = true;
  }
  if (picked.empty()) return;
  if (reusedPlayed) stationPlayed_.clear();
  for (const std::string& path : picked) {
    stationPlayed_.insert(path);
    w_->queueController_->pathQueue_.push_back({path, 2, mix.track.path});
  }
  w_->scheduleSettingsSave();
  w_->queueController_->refreshQueuePanel();
  w_->statusBar()->showMessage(MainWindow::tr("Estação reposta: %1 faixa(s) a caminho").arg(picked.size()), 3000);
}

void LibraryController::startRadioStation(const QString& seedPath, bool autoplay) {
  if (w_->cache_ == nullptr) return;
  std::vector<wamp::RadioCandidate> pool;
  const wamp::RadioMix mix = stationMix(seedPath, &pool);
  if (mix.track.path.empty()) {
    w_->statusBar()->showMessage(MainWindow::tr("A faixa escolhida não está na biblioteca"), 4000);
    return;
  }
  if (pool.empty()) {
    w_->statusBar()->showMessage(MainWindow::tr("Biblioteca vazia: nada para sugerir ainda"), 4000);
    return;
  }

  const std::vector<std::string> picked = wamp::radioPick(mix, pool, 20, 7, artistCap());
  if (picked.empty()) {
    w_->statusBar()->showMessage(MainWindow::tr("Nenhuma faixa parecida o bastante para a estação"), 4000);
    return;
  }
  stationPlayed_.clear();
  stationPlayed_.insert(picked.begin(), picked.end());
  // Fila própria: as sugestões não entram na playlist do usuário.
  stationRunning_ = true;
  stationHumor_ = false;
  stationSeedPath_ = seedPath;
  w_->queueController_->pathQueue_.clear();
  // Tocando, a primeira escolha abre no player; enfileirando, ela fica na fila como as
  // outras. Em nenhum dos casos ela entra na playlist do usuário.
  const std::size_t first = autoplay ? 1 : 0;
  for (std::size_t i = first; i < picked.size(); ++i) {
    w_->queueController_->pathQueue_.push_back({picked[i], 2, mix.track.path});
  }
  // Mesma regra da estação de humor: começar a estação abre a fila, porque é ali que as
  // próximas faixas aparecem sem depender da Biblioteca estar aberta.
  w_->queueController_->queuePanelUserHidden_ = false;
  w_->queueController_->refreshQueuePanel();
  if (autoplay) {
    // openPath com addToPlaylist = false: a estação não engorda a playlist do usuário.
    w_->openPath(QString::fromStdString(picked.front()), true, false);
    w_->queueController_->queuePanelUserHidden_ = false;
    w_->queueController_->refreshQueuePanel();
  }
  w_->scheduleSettingsSave();
  w_->statusBar()->showMessage(autoplay ? MainWindow::tr("Estação local: %1 faixa(s) a partir de “%2”")
                                          .arg(picked.size())
                                          .arg(MainWindow::tr("Mix pessoal"))
                                    : MainWindow::tr("Estação local na fila: %1 faixa(s) a partir de “%2”")
                                          .arg(picked.size())
                                          .arg(MainWindow::tr("Mix pessoal")),
                           4000);
}

void LibraryController::playFromLibrary(const QString& path) {
  if (path.isEmpty()) return;
  // Escolher na Biblioteca é sair da estação: a fila pode continuar valendo, mas o aviso
  // "a estação repõe" deixaria de ser verdade.
  stationRunning_ = false;
  stationPlayed_.clear();
  w_->scheduleSettingsSave();
  w_->playlistController_->addPaths({path});
  w_->playIndex(w_->playlistController_->list_->count() - 1);
  w_->playlistController_->setPlaylistVisible(true);
}
