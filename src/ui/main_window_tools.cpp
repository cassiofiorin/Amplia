#include "main_window_common.h"

using namespace wamp::ui::detail;

void MainWindow::openHelp() {
  // Uma instância por vez: F1 repetido não empilha janelas iguais.
  if (helpDialog_ != nullptr) {
    helpDialog_->show();
    helpDialog_->raise();
    helpDialog_->activateWindow();
    return;
  }
  helpDialog_ = new wamp::ui::HelpDialog(this);
  helpDialog_->setAttribute(Qt::WA_DeleteOnClose);
  connect(helpDialog_, &QObject::destroyed, this, [this] { helpDialog_ = nullptr; });
  helpDialog_->show();
}

void MainWindow::openAbout() {
  wamp::ui::AboutDialog dialog(this);
  dialog.exec();
}

void MainWindow::openFeedback() {
  QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/cassiofiorin/Amplia/issues")));
}

void MainWindow::setupUpdater() {
  if (updateChecker_ != nullptr) return;
  updateChecker_ = new wamp::ui::UpdateChecker(this);
  showUpdateNotice();
  QTimer::singleShot(5000, this, [this] {
    if (updateChecker_ == nullptr) return;
    QPointer<MainWindow> self(this);
    updateChecker_->checkLatest(
        [self](const wamp::ui::ReleaseInfo& release, const QString& error) {
          if (!self || !error.isEmpty()) return;
          if (!wamp::ui::isNewerVersion(release.version, QStringLiteral(AMPLIA_VERSION))) {
            return;
          }
          self->availableUpdateVersion_ = release.version;
          self->showUpdateNotice();
        });
  });
}

void MainWindow::showUpdateNotice() {
  if (updateNotice_ == nullptr) return;
  QString version;
  QString path;
  if (wamp::ui::pendingUpdate(&version, &path)) {
    if (installUpdateAction_ != nullptr) {
      installUpdateAction_->setText(tr("Instalar a atualização baixada (%1)").arg(version));
      installUpdateAction_->setVisible(true);
    }
    const QString label = tr("Instalar atualização %1").arg(version);
        updateNotice_->setText(
            QStringLiteral("<a href=\"install\">%1</a>").arg(label.toHtmlEscaped()));
        updateNotice_->show();
        return;
      }
  if (installUpdateAction_ != nullptr) installUpdateAction_->setVisible(false);
  if (availableUpdateVersion_.isEmpty()) {
    updateNotice_->hide();
    return;
  }
  const QString label = tr("Atualização %1 disponível").arg(availableUpdateVersion_);
      updateNotice_->setText(
          QStringLiteral("<a href=\"check\">%1</a>").arg(label.toHtmlEscaped()));
      updateNotice_->show();
    }

void MainWindow::openUpdateDialog() {
  wamp::ui::UpdateDialog dialog(this);
  dialog.exec();
  if (!dialog.availableVersion().isEmpty()) {
    availableUpdateVersion_ = dialog.availableVersion();
  }
  if (dialog.installRequested()) {
    installingUpdate_ = true;
    quitting_ = true;
    close();
    return;
  }
  showUpdateNotice();
}

void MainWindow::installPendingUpdate() {
  QString version;
  QString path;
  if (!wamp::ui::pendingUpdate(&version, &path)) {
    showUpdateNotice();
    return;
  }
  QString error;
  if (!wamp::ui::confirmUpdateInstall(this, version, path, &error)) {
    if (!error.isEmpty()) {
      QMessageBox::warning(this, tr("Instalar atualização"),
                           tr("Não foi possível instalar a atualização: %1").arg(error));
    }
    return;
  }
  installingUpdate_ = true;
  quitting_ = true;
  close();
}

void MainWindow::openFileInfo() {
  QWidget* focus = QApplication::focusWidget();
  if (wamp::ui::LibraryWindow* library = libraryController_->library_.get();
      library != nullptr && (library->isActiveWindow() ||
                             (focus != nullptr && library->isAncestorOf(focus)))) {
    const QString path = library->selectedTagInfoPath();
    if (!path.isEmpty()) {
      openFileInfoFor(path);
      return;
    }
  }
  if (queueController_->queueList_ != nullptr) {
    QListWidget* queue = queueController_->queueList_;
    const bool queueFocused =
        focus == queue || focus == queue->viewport() || queue->hasFocus();
    const int row = queue->currentRow();
    if (queueFocused && row >= 0 &&
        static_cast<std::size_t>(row) < queueController_->pathQueue_.size()) {
      openFileInfoFor(QString::fromStdString(
          queueController_->pathQueue_[static_cast<std::size_t>(row)].path));
      return;
    }
  }
  if (queueController_->queueCurrent_ != nullptr) {
    QListWidget* current = queueController_->queueCurrent_;
    const bool currentFocused =
        focus == current || focus == current->viewport() || current->hasFocus();
    const wamp::TrackInfo track = engine_->track();
    if (currentFocused && !track.path.empty()) {
      openFileInfoFor(QString::fromStdString(track.path));
      return;
    }
  }
  if (playlistController_->playlist_->empty()) {
    statusBar()->showMessage(tr("Nada para mostrar: a playlist está vazia"), 3000);
    return;
  }
  std::size_t index = playlistController_->playlist_->hasCurrent() ? playlistController_->playlist_->currentIndex() : 0;
  if (QListWidgetItem* item = playlistController_->list_->currentItem(); item != nullptr && playlistController_->list_->currentRow() >= 0) {
    index = static_cast<std::size_t>(playlistController_->list_->currentRow());
  }
  openFileInfoAt(playlistController_->playlist_->items(), index);
}

void MainWindow::openFileInfoFor(const QString& path) {
  if (path.isEmpty()) return;
  const std::string native = path.toStdString();
  // Faixa que já está na playlist abre com << e >> andando por ela; faixa só da Biblioteca
  // abre sozinha, sem inventar uma playlist.
  std::vector<std::string> items = playlistController_->playlist_->items();
  std::size_t index = wamp::Playlist::kNone;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (items[i] == native) {
      index = i;
      break;
    }
  }
  if (index == wamp::Playlist::kNone) {
    items.assign(1, native);
    index = 0;
  }
  openFileInfoAt(std::move(items), index);
}

void MainWindow::openFileInfoAt(std::vector<std::string> items, std::size_t index) {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  const bool safeSave = settings.value(QStringLiteral("fileinfo/safeSave"), true).toBool();

  wamp::ui::FileInfoDialog dialog(items, index, safeSave, this);
  // Análise local: as linhas "da tag" vêm do arquivo; as "percebido" vêm do banco e ficam
  // em "—" enquanto a faixa não tocou o bastante. A janela troca de faixa com << e >>, e a
  // cada troca o preenchimento é refeito — por isso o sinal e a chamada inicial.
  auto fillAnalysis = [this, &dialog](const QString& path) {
    const std::string native = path.toStdString();
    wamp::TrackInfo info;
    bool haveInfo = false;
    if (const auto found = metadata_.find(native); found != metadata_.end()) {
      info = found->second;
      haveInfo = true;
    } else if (cache_ != nullptr) {
      // Faixa que ainda não passou por aqui nesta sessão (<< e >> não abrem a faixa): o
      // banco guarda as tags lidas na indexação.
      haveInfo = cache_->lookupFast(native, &info);
    }
    dialog.setTagAnalysis(haveInfo && info.bpmTag > 0,
                          static_cast<int>(std::lround(info.bpmTag)),
                          haveInfo && info.keyPcTag >= 0, info.keyPcTag, info.keyMajorTag);

    wamp::TagCache::AnalysisInfo analysis;
    if (cache_ != nullptr && cache_->analysisInfo(native, &analysis)) {
      dialog.setAnalysis(analysis.analyzed, static_cast<int>(std::lround(analysis.bpm)),
                         analysis.keyPc, analysis.keyMajor, analysis.confidence,
                         analysis.seconds, analysis.offsetMs,
                         QString::fromStdString(analysis.note));
      // Já marcada: o botão some, senão vira um clique que não muda nada.
      dialog.setDoNotMeasureEnabled(analysis.state != 3);
    } else {
      dialog.setAnalysis(false, 0, -1, 0, 0);
      dialog.setDoNotMeasureEnabled(true);
    }
  };
  connect(&dialog, &wamp::ui::FileInfoDialog::trackChanged, this, fillAnalysis);
  connect(&dialog, &wamp::ui::FileInfoDialog::doNotMeasureRequested, this,
          [this, &dialog, fillAnalysis](const QString& path) {
            libraryController_->markTrackDoNotMeasure(path);
            // O estado novo (3) esconde o botão e mostra o motivo registrado.
            fillAnalysis(path);
            Q_UNUSED(dialog);
          });
  fillAnalysis(QString::fromStdString(items.at(index)));
  connect(&dialog, &wamp::ui::FileInfoDialog::fileSaved, this, &MainWindow::onFileSaved);
  dialog.exec();
  settings.setValue(QStringLiteral("fileinfo/safeSave"), dialog.safeSaveEnabled());
}

void MainWindow::onFileSaved(const QString& path) {
  const std::string native = path.toStdString();
  wamp::TrackInfo info;
  std::string error;
  if (!wamp::probeTrack(native, &info, &error)) {
    statusBar()->showMessage(tr("Tags salvas, mas a releitura falhou"), 4000);
    return;
  }
  metadata_[native] = info;
  if (cache_) {
    cache_->store(info);
    // Carimba o estado em que o app deixou o arquivo: a fila do autotag pula esta faixa
    // enquanto o disco estiver igual (D-153).
    cache_->markTagFixed(native, wamp::fileMtimeMs(native));
  }

  const bool current = playlistController_->playlist_->hasCurrent() && playlistController_->playlist_->at(playlistController_->playlist_->currentIndex()) == native;
  for (int row = 0; row < playlistController_->list_->count(); ++row) {
    QListWidgetItem* item = playlistController_->list_->item(row);
    if (item->data(Qt::UserRole).toString() != path) continue;
    item->setText(rowLabel(native, current));
  }
  if (current) {
    updateWindowTitle();
  }
  updateTray();
  statusBar()->showMessage(tr("Tags salvas"), 3000);
}

void MainWindow::openEqualizer() {
  if (!eqDialog_) {
    eqDialog_ = std::make_unique<wamp::ui::EqualizerDialog>(
        engine_->equalizerEnabled(), engine_->equalizerBands(), engine_->equalizerPreamp(), this);
    // A curva carregada pode ter vindo de um preset salvo: mantém o nome para o
    // "Salvar curva" sugerir o mesmo, em vez de "Personalizado".
    {
      QSettings settings(settingsFile(), QSettings::IniFormat);
      const QString name = settings.value(QStringLiteral("eq/name")).toString();
      if (!name.isEmpty()) eqDialog_->setPresetName(name);
    }
    eqSaveTimer_ = new QTimer(this);
    eqSaveTimer_->setSingleShot(true);
    eqSaveTimer_->setInterval(500);
    connect(eqSaveTimer_, &QTimer::timeout, this, &MainWindow::saveEqualizer);
    connect(eqDialog_.get(), &wamp::ui::EqualizerDialog::changed, this,
            &MainWindow::applyEqualizer);
  }
  // Janela auxiliar: sem entrada na barra de tarefas e sem escurecer o pai.
  eqDialog_->setWindowFlag(Qt::Tool, true);
  eqDialog_->show();
  // Mesmo motivo da playlist: no Wayland é o transient parent que tira a janela da
  // barra de tarefas, e ele só pode ser declarado com as duas janelas já criadas.
  if (eqDialog_->windowHandle() != nullptr && windowHandle() != nullptr) {
    eqDialog_->windowHandle()->setTransientParent(windowHandle());
  }
  eqDialog_->raise();
  eqDialog_->activateWindow();
}

void MainWindow::exportSharedAnalyses() {
  if (cache_ == nullptr) return;
  // Escopo: a biblioteca inteira, ou o artista que estiver filtrado na Biblioteca. O filtro é
  // o que o usuário já vê na tela — pedir para digitar de novo o mesmo nome seria hostil.
  QString artist;
  if (libraryController_->library_ != nullptr && !libraryController_->library_->artistFilter().isEmpty()) {
    const auto answer = QMessageBox::question(
        this, tr("Exportar análises"),
        tr("Exportar só as faixas de %1, ou a biblioteca inteira?").arg(libraryController_->library_->artistFilter()),
        tr("Só este artista"), tr("Biblioteca inteira"), QString(), 1);
    if (answer == 0) artist = libraryController_->library_->artistFilter();
  }
  std::string error;
  const std::vector<wamp::ShareRow> rows = cache_->shareExport(artist.toStdString(), &error);
  if (!error.empty()) {
    QMessageBox::warning(this, tr("Exportar análises"), QString::fromStdString(error));
    return;
  }
  if (rows.empty()) {
    QMessageBox::information(this, tr("Exportar análises"),
                             tr("Nada para exportar: nenhuma faixa desta biblioteca foi medida "
                                "aqui ainda. A medição acontece ao tocar, ou por Opções ▸ "
                                "Avaliar BPM e tom da biblioteca…"));
    return;
  }
  const QString scope = artist.isEmpty() ? tr("biblioteca") : artist;
  const QString suggested = QFileDialog::getSaveFileName(
      this, tr("Exportar análises"),
      QString::fromStdString(wamp::shareFileName(QDate::currentDate().toString(QStringLiteral("yyyyMMdd")).toStdString(),
                                                 scope.toStdString())),
      tr("Arquivo de análises (*.tsv)"));
  if (suggested.isEmpty()) return;
  QString writeError;
  if (!wamp::ui::writeShareFile(suggested, rows, &writeError)) {
    QMessageBox::warning(this, tr("Exportar análises"), writeError);
    return;
  }
  statusBar()->showMessage(
      tr("%1 medição(ões) exportada(s) para %2").arg(rows.size()).arg(suggested), 8000);
}

void MainWindow::importSharedAnalyses() {
  if (cache_ == nullptr) return;
  const QString chosen = QFileDialog::getOpenFileName(
      this, tr("Importar análises"), QString(), tr("Arquivo de análises (*.tsv)"));
  if (chosen.isEmpty()) return;
  std::vector<wamp::ShareRow> rows;
  int broken = 0;
  QString readError;
  if (!wamp::ui::readShareFile(chosen, &rows, &broken, &readError)) {
    QMessageBox::warning(this, tr("Importar análises"), readError);
    return;
  }
  if (rows.empty()) {
    QMessageBox::information(this, tr("Importar análises"),
                             tr("Nenhuma linha de dados neste arquivo."));
    return;
  }
  // A pré-visualização é o consentimento: nada é gravado antes de o usuário ver o que o
  // arquivo faria — quantas obras seriam herdadas, quais já estão medidas e quais não existem.
  const wamp::SharePreview preview = cache_->sharePreview(rows);
  if (!wamp::ui::SharePreviewDialog::confirm(QFileInfo(chosen).fileName(), preview, this)) {
    return;
  }
  const auto report = cache_->shareImport(rows, QFileInfo(chosen).fileName().toStdString(),
                                          nullptr);
  libraryController_->refreshLibrary();
  QMessageBox::information(
      this, tr("Importar análises"),
      tr("%1 herdada(s), %2 já medidas aqui, %3 linha(s) inválida(s), %4 obra(s) não "
         "encontrada(s) nesta biblioteca.")
          .arg(report.inherited)
          .arg(report.alreadyMeasured)
          .arg(report.invalid + broken)
          .arg(report.unmatched));
}

void MainWindow::undoSharedAnalyses() {
  if (cache_ == nullptr) return;
  wamp::TagCache::ShareImportRecord record;
  std::string error;
  if (!cache_->latestShareImport(&record, &error)) {
    QMessageBox::information(this, tr("Desfazer importação"),
                             tr("Não há importação de análises para desfazer."));
    return;
  }
  const QString when =
      QDateTime::fromSecsSinceEpoch(static_cast<qint64>(record.created)).toString(
          QStringLiteral("dd/MM/yyyy 'às' HH:mm"));
  const auto answer = QMessageBox::question(
      this, tr("Desfazer importação"),
      tr("Desfazer a importação de «%1», de %2 (%3 obra(s) herdadas)?\n\n"
         "As faixas que já foram medidas aqui depois da importação não são tocadas.")
          .arg(QString::fromStdString(record.file), when)
          .arg(record.inherited),
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  if (answer != QMessageBox::Yes) return;
  const auto report = cache_->undoShareImport(record.id, nullptr);
  libraryController_->refreshLibrary();
  QMessageBox::information(
      this, tr("Desfazer importação"),
      tr("%1 faixa(s) voltaram ao estado anterior, %2 já tinham medição daqui e ficaram como "
         "estão, %3 não estão mais na biblioteca.")
          .arg(report.restored)
          .arg(report.keptMeasured)
          .arg(report.missing));
}

void MainWindow::openUnmeasured() {
  wamp::ui::UnmeasuredDialog dialog(cache_.get(), this);
  dialog.exec();
  libraryController_->refreshLibrary();
}

void MainWindow::openBatchAnalysis() {
  // Não modal e única: a passada pode durar minutos e a janela continua utilizável.
  if (analysisDialog_ != nullptr) {
    analysisDialog_->raise();
    analysisDialog_->activateWindow();
    return;
  }
  auto* dialog = new wamp::ui::BatchAnalysisDialog(cache_.get(), this);
  dialog->setModal(false);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  analysisDialog_ = dialog;
  connect(dialog, &QObject::destroyed, this, [this] { analysisDialog_ = nullptr; });
  // Enquanto roda, a Biblioteca mostra "analisando…"; ao parar, ela é atualizada uma vez.
  connect(dialog, &wamp::ui::BatchAnalysisDialog::started, this, [this] {
    analysisRunning_ = true;
    if (libraryController_->library_ != nullptr) libraryController_->library_->setAnalysisRunning(true);
    libraryController_->refreshLibrary();
  });
  connect(dialog, &wamp::ui::BatchAnalysisDialog::finished, this, [this](int, int, int) {
    analysisRunning_ = false;
    if (libraryController_->library_ != nullptr) libraryController_->library_->setAnalysisRunning(false);
    libraryController_->refreshLibrary();
  });
  dialog->show();
}

void MainWindow::openPreferences() {
  const wamp::ScrobbleConfig scrobble =
      scrobbler_ ? scrobbler_->config() : wamp::ScrobbleConfig{};
  const bool xwaylandOn =
      QSettings(settingsFile(), QSettings::IniFormat)
          .value(QStringLiteral("window/xwaylandPosition"), false)
          .toBool();
  PreferencesDialog dialog(shuffle_, qRound(shuffleLevel_ * 100), closeToTray_, restartOnPlay_,
                           visualEnabled_, visualFps_, visualCostP95Ms_, visualCpuPercent_,
                           playlistController_->playlistMode_, xwaylandOn, libraryController_->libraryReopen_, scrobble,
                           wamp::ui::languageFromSettings(), this);
  connect(&dialog, &PreferencesDialog::calibrateRequested, this,
          [this, &dialog] { calibrateVisual(&dialog); });
  const int dialogResult = dialog.exec();
  geomLog(QStringLiteral("prefs: result=%1 xwaylandBox=%2 inicial=%3")
              .arg(dialogResult)
              .arg(dialog.xwaylandPosition() ? 1 : 0)
              .arg(xwaylandOn ? 1 : 0));
  if (dialogResult != QDialog::Accepted) return;

  // A escolha de posição é gravada antes de qualquer outro aviso: o bloco do idioma pode
  // reiniciar o app e sair da função, e era assim que a troca de posição se perdia.
  const bool xwaylandChanged = dialog.xwaylandPosition() != xwaylandOn;
  libraryController_->libraryReopen_ = dialog.libraryReopen();
  if (xwaylandChanged) persistXwaylandChoice(dialog.xwaylandPosition());

  // Idioma só vale na próxima abertura: widgets já criados não são retraduzidos.
  {
    QSettings settings(settingsFile(), QSettings::IniFormat);
    const QString chosen = dialog.language();
    // Sem a chave gravada o idioma efetivo é "sistema": comparar com a string crua fazia
    // o aviso de idioma aparecer para quem nunca mexeu nele — e quem reiniciava por ele
    // perdia a troca de posição que vinha logo abaixo (o `return` pulava o resto).
    const QString stored = settings.value(QStringLiteral("general/language")).toString().trimmed();
    const QString current = stored.isEmpty() ? QStringLiteral("sistema") : stored;
    if (chosen != current) {
      settings.setValue(QStringLiteral("general/language"), chosen);
      settings.sync();
      QMessageBox box(this);
      box.setIcon(QMessageBox::Question);
      box.setWindowTitle(tr("Idioma alterado"));
      box.setText(tr("O novo idioma é aplicado ao recriar a interface."));
      box.setInformativeText(tr("Reiniciar agora interrompe a reprodução e reabre com a "
                                "playlist atual."));
      auto* now = box.addButton(tr("Reiniciar agora"), QMessageBox::AcceptRole);
      box.addButton(tr("Na próxima"), QMessageBox::RejectRole);
      box.setDefaultButton(now);
      box.exec();
      if (box.clickedButton() == now) {
        saveSettings();
        if (restartHandler_) {
          restartHandler_();
          return;  // a janela atual será destruída; não tocar em membros daqui pra frente
        }
        statusBar()->showMessage(
            tr("Idioma salvo — vale na próxima abertura do Amplia"), 6000);
      }
    }
  }

  if (dialog.playlistMode() != playlistController_->playlistMode_) playlistController_->setPlaylistMode(dialog.playlistMode());

  if (xwaylandChanged) {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Posição das janelas"));
    box.setText(dialog.xwaylandPosition()
                    ? tr("Salvar posição exige reiniciar com XWayland.")
                    : tr("Voltar ao Wayland nativo exige reiniciar."));
    box.setInformativeText(dialog.xwaylandPosition()
                               ? tr("A playlist e a Biblioteca voltam onde estavam. Reiniciar "
                                    "interrompe a reprodução.")
                               : tr("As janelas passam a abrir onde o compositor decidir. "
                                    "Reiniciar interrompe a reprodução."));
    auto* now = box.addButton(tr("Reiniciar agora"), QMessageBox::AcceptRole);
    box.addButton(tr("Na próxima"), QMessageBox::RejectRole);
    box.setDefaultButton(now);
    box.exec();
    if (box.clickedButton() == now) {
      restartWithPlatformChange();
      return;  // o processo será encerrado
    }
    statusBar()->showMessage(tr("Posição das janelas: vale na próxima abertura"), 6000);
  }

  visualEnabled_ = dialog.visualEnabled();
  visualFps_ = dialog.visualFps();
  visualCostP95Ms_ = dialog.visualCostP95Ms();
  visualCpuPercent_ = dialog.visualCpuPercent();
  applyVisualSettings();
  saveSettings();

  if (scrobbler_) {
    scrobbler_->setConfig(dialog.scrobbleConfig());
    const int pending = scrobbler_->pendingCount();
    if (pending > 0) {
      statusBar()->showMessage(tr("%1 scrobble(s) na fila").arg(pending), 5000);
    }
  }

  closeToTray_ = dialog.closeToTray();
  shuffle_ = dialog.shuffleEnabled();
  shuffleLevel_ = dialog.shuffleLevel() / 100.0;
  playlistController_->playlist_->resetShuffle();
  updateNextUp();
  shuffleButton_->setChecked(shuffle_);
  if (shuffleAction_ != nullptr) {
    QSignalBlocker block(shuffleAction_);
    shuffleAction_->setChecked(shuffle_);
  }
  saveSettings();
  statusBar()->showMessage(
      shuffle_ ? tr("Sorteio ligado (%1%)").arg(dialog.shuffleLevel())
               : tr("Sorteio desligado"),
      3000);
}

void MainWindow::showListMenu(const QPoint& globalPos) {
  QListWidgetItem* item = playlistController_->list_->currentItem();
  if (item == nullptr) return;
  const int row = playlistController_->list_->row(item);

  QMenu menu(this);
  QAction* play = menu.addAction(tr("Reproduzir"));
  const std::string rowPath = playlistController_->playlist_->at(static_cast<std::size_t>(row));
  const bool queued = std::any_of(queueController_->pathQueue_.begin(), queueController_->pathQueue_.end(),
                                  [&rowPath](const QueueEntry& entry) { return entry.path == rowPath; });
  QAction* queue = menu.addAction(queued ? tr("Tirar da fila")
                                         : tr("Enfileirar (Alt+clique esquerdo)"));
  menu.addSeparator();
  // Mesmo texto do menu da fila e da Biblioteca, para cair na mesma tradução.
  QAction* tagInfo = menu.addAction(tr("Ver tag (Alt+3)"));
  QAction* bookmark = menu.addAction(tr("Marcar seleção"));
  QAction* remove = menu.addAction(tr("Remover da playlist"));
  QAction* dedupe = menu.addAction(tr("Remover faixas repetidas"));

  QAction* chosen = menu.exec(globalPos);
  if (chosen == nullptr) return;
  if (chosen == play) {
    playIndex(row);
  } else if (chosen == queue) {
    queueController_->toggleQueue(row);
  } else if (chosen == tagInfo) {
    const auto& items = playlistController_->playlist_->items();
    if (static_cast<std::size_t>(row) < items.size()) {
      openFileInfoFor(QString::fromStdString(items[static_cast<std::size_t>(row)]));
    }
  } else if (chosen == bookmark) {
    bookmarkSelectedPlaylistItems();
  } else if (chosen == remove) {
    playlistController_->playlist_->removeAt(static_cast<std::size_t>(row));
    playlistController_->playlistDirty_ = true;
    playlistController_->rebuildPlaylist();
    updateNextUp();
  } else if (chosen == dedupe) {
    playlistController_->removeDuplicatePlaylistRows();
  }
}
