#include "main_window_common.h"

using namespace wamp::ui::detail;

void MainWindow::applyEasyMove(bool on) {
  easyMove_ = on;
  statusBar()->showMessage(on ? tr("Arrastar de qualquer ponto ligado")
                              : tr("Arrastar de qualquer ponto desligado"), 2500);
  saveSettings();
}

void MainWindow::persistXwaylandChoice(bool value) {
  geomLog(QStringLiteral("persist: xwaylandPosition=%1").arg(value ? 1 : 0));
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("window/xwaylandPosition"), value);
  if (!value) {
    // Desligar a opção é também "esquecer o que estava guardado": deixar a geometria antiga
    // no arquivo fazia a janela voltar ao mesmo lugar assim que o XWayland fosse reativado,
    // e no modo externo dava a impressão de que a opção não tinha efeito.
    for (const char* key : {"window/geometry", "window/rect", "window/playlistGeometry",
                            "window/playlistRect", "window/libraryGeometry", "window/libraryRect",
                            "window/posX", "window/posY"}) {
      settings.remove(QLatin1String(key));
    }
    // O restart logo abaixo dispara um saveSettings(): sem esta marca ele regravaria a
    // geometria que acabamos de apagar (era o que fazia a opção parecer não funcionar).
    forgetGeometry_ = true;
  }
  settings.sync();
}

void MainWindow::restartWithPlatformChange() {
  saveSettings();
  forgetGeometry_ = false;
  // O processo atual já rodou com a plataforma antiga: só um processo novo relê a INI em
  // main() e escolhe o backend. Limpa a variável que o próprio app pôs, senão o filho
  // herda xcb e a preferência desligada não teria efeito.
  qunsetenv("QT_QPA_PLATFORM");
  // Marca a troca para a sessão nova: ela avisa na barra de status e registra a posição
  // assim que aparece, para não parecer que a opção "não pegou" na primeira tentativa.
  qputenv("AMPLIA_BACKEND_SWITCHED", "1");
  geomLog(QStringLiteral("restart: trocando backend; pref=%1").arg(
      QSettings(settingsFile(), QSettings::IniFormat)
          .value(QStringLiteral("window/xwaylandPosition"), false)
          .toBool() ? QStringLiteral("xcb") : QStringLiteral("wayland")));

  // `execv` troca a imagem do processo: mesmo PID, mesmo sandbox do Flatpak. Um processo
  // destacado morreria junto com a instância quando ela saísse (o bwrap derruba o que
  // sobrou), e era por isso que "Reiniciar agora" parecia não reiniciar nada.
  const QByteArray program = QCoreApplication::applicationFilePath().toLocal8Bit();
  QByteArray arg0 = program;
  char* argv[] = {arg0.data(), nullptr};
  ::execv(program.constData(), argv);

  // Se o exec falhar, cai no caminho antigo (ainda melhor que ficar sem janela).
  qWarning("amplia: execv falhou (%s); tentando processo destacado", ::strerror(errno));
  QProcess::startDetached(QStringLiteral("/bin/sh"),
                          {QStringLiteral("-c"), QStringLiteral("sleep 1; exec \"$0\""),
                           QString::fromLocal8Bit(program)});
  QCoreApplication::quit();
}

void MainWindow::scheduleSettingsSave() {
  if (!settingsLoaded_) return;
  if (saveStateTimer_ == nullptr) {
    saveStateTimer_ = new QTimer(this);
    saveStateTimer_->setSingleShot(true);
    saveStateTimer_->setInterval(700);
    connect(saveStateTimer_, &QTimer::timeout, this, [this] { saveSettings(); });
  }
  saveStateTimer_->start();
}

void MainWindow::loadSettings() {
  // A INI pode guardar token do ListenBrainz e session key do Last.fm: garante 600 mesmo
  // para arquivos criados por versões anteriores.
  if (QFile::exists(settingsFile())) {
    QFile::setPermissions(settingsFile(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  }
  QSettings settings(settingsFile(), QSettings::IniFormat);
  bookmarks_ = wamp::ui::loadBookmarks();
  shuffle_ = settings.value(QStringLiteral("play/shuffle"), false).toBool();
  restartOnPlay_ = settings.value(QStringLiteral("play/restartOnPlay"), true).toBool();
  restartOnPlay_ = settings.value(QStringLiteral("play/restartOnPlay"), true).toBool();
  repeatMode_ = std::clamp(settings.value(QStringLiteral("play/repeatMode"),
                                          settings.value(QStringLiteral("play/repeat"), false).toBool() ? 1 : 0)
                               .toInt(),
                           0, 2);
  closeToTray_ = settings.value(QStringLiteral("window/closeToTray"), false).toBool();
  playlistController_->showPath_ = settings.value(QStringLiteral("playlist/showPath"), false).toBool();
  if (showPathAction_ != nullptr) {
    QSignalBlocker block(showPathAction_);
    showPathAction_->setChecked(playlistController_->showPath_);
  }
  shuffleLevel_ = std::clamp(settings.value(QStringLiteral("play/shuffleLevel"), 50).toInt(), 0, 100) / 100.0;
  const int volume = std::clamp(settings.value(QStringLiteral("play/volume"), 80).toInt(), 0, 100);
  remaining_ = settings.value(QStringLiteral("play/remaining"), false).toBool();
  libraryController_->libraryReopen_ = settings.value(QStringLiteral("library/reopen"), false).toBool();
  setPlaylistFontSize(settings.value(QStringLiteral("playlist/fontPx"), 11).toInt());
  if (split_ != nullptr) {
    const QStringList parts = settings.value(QStringLiteral("playlist/queueSplit")).toStringList();
    if (parts.size() == 2) {
      QList<int> sizes;
      sizes << parts.at(0).toInt() << parts.at(1).toInt();
      split_->setSizes(sizes);
    }
  }
  // Mistura da semente da Rádio local: 0 = só a faixa tocando, 100 = só o histórico.
  libraryController_->seedBlend_ = std::clamp(settings.value(QStringLiteral("radio/seedBlend"), 0).toInt(), 0, 100);

  easyMove_ = settings.value(QStringLiteral("window/easyMove"), false).toBool();
  deleteHintDismissed_ = settings.value(QStringLiteral("ui/deleteHintDismissed"), false).toBool();
  if (easyMoveAction_ != nullptr) easyMoveAction_->setChecked(easyMove_);
  if (display_ != nullptr) display_->setShowRemaining(remaining_);

  shuffleButton_->setChecked(shuffle_);
  if (shuffleAction_ != nullptr) {
    QSignalBlocker block(shuffleAction_);
    shuffleAction_->setChecked(shuffle_);
  }
  if (repeatAction_ != nullptr && repeatAction_->isChecked() != repeatActive()) {
    QSignalBlocker block(repeatAction_);
    repeatAction_->setChecked(repeatActive());
  }
  volumeSlider_->setValue(volume);
  engine_->setVolume(static_cast<float>(volume) / 100.0f);

  // Tamanho: o cliente escolhe (o compositor respeita); a posição é dele no Wayland.
  // Guardamos o tamanho TOTAL e a altura do painel e derivamos a altura compacta — assim
  // abrir/fechar a lista não inventa um vão nem encolhe a janela.
  const QSize savedSize = settings.value(QStringLiteral("window/size")).toSize();
  const int savedCompact = settings.value(QStringLiteral("window/compactHeight"), 0).toInt();
  // Retângulos salvos pela versão anterior estavam em pixels físicos do Win32; a
  // versão atual grava em pixels lógicos e marca a versão em cada chave.
  const int rectVersion = settings.value(QStringLiteral("window/rectVersion"), 0).toInt();
  int width = std::clamp(settings.value(QStringLiteral("window/width"), 460).toInt(), 400, 4000);
  // A altura compacta é a altura natural do bloco display+transporte: aceitar um valor
  // maior reabriria a janela com um vão em branco (aconteceu: 1008 salvo depois de uma
  // sessão que esticou a janela com a playlist aberta).
  int naturalCompact = std::max(kCompactFloor, sizeHint().height());
#if defined(Q_OS_WIN)
  // Antes de aparecer, o QMainWindow não soma a altura da barra de status no sizeHint;
  // sem ela o compacto fica ~21 px curto e o layout comprime o vão display↔transporte.
  const int chromeHeight = menuWidget() != nullptr ? menuWidget()->sizeHint().height() : 0;
  const int contentHeight =
      centralWidget() != nullptr && centralWidget()->layout() != nullptr
          ? centralWidget()->layout()->minimumSize().height()
          : 0;
  const int statusHeight = statusBar() != nullptr ? statusBar()->sizeHint().height() : 0;
  naturalCompact = std::max(naturalCompact, chromeHeight + contentHeight + statusHeight);
#endif
  setMinimumHeight(naturalCompact);
  // Um compactHeight salvo por uma versão sem o chrome próprio pode ser MENOR que a
  // altura natural atual (ex.: 274 antes do title bar de 30 px). Nunca aceitar menos que
  // o natural: isso espremia display/transporte e desenhava os botões errados.
  auto clampCompact = [naturalCompact](int height) {
    return std::clamp(height, naturalCompact, naturalCompact + 8);
  };
  compactHeight_ = std::clamp(
      std::max(settings.value(QStringLiteral("window/collapsedHeight"), compactHeight_).toInt(),
               compactHeight_),
      naturalCompact, naturalCompact + 8);
  if (savedCompact >= kCompactFloor) {
    // Caminho normal: a altura compacta é guardada explicitamente. Derivar do tamanho total
    // a cada abertura fazia o valor derivar com o tempo (painel e janela se realimentavam).
    compactHeight_ = clampCompact(savedCompact);
    if (savedSize.isValid() && savedSize.width() >= 400) {
      width = std::clamp(savedSize.width(), 400, 4000);
    }
  } else if (savedSize.isValid() && savedSize.width() >= 400 && savedSize.height() >= kCompactFloor) {
    // Versões anteriores: deriva do total e da altura do painel.
    width = std::clamp(savedSize.width(), 400, 4000);
    const bool panelOpen = settings.value(QStringLiteral("playlist/visible"), false).toBool();
    const int panelHeight = settings.value(QStringLiteral("window/panelHeight"), 300).toInt();
    compactHeight_ = std::clamp(savedSize.height() - (panelOpen ? std::max(160, panelHeight) : 0),
                                naturalCompact, naturalCompact + 8);
  }
  resize(width, compactHeight_);

  wamp::ScrobbleConfig scrobble;
  scrobble.lastfmEnabled = settings.value(QStringLiteral("scrobble/lastfmEnabled"), false).toBool();
  scrobble.lastfmApiKey = settings.value(QStringLiteral("scrobble/lastfmApiKey")).toString().toStdString();
  scrobble.lastfmSharedSecret =
      settings.value(QStringLiteral("scrobble/lastfmSecret")).toString().toStdString();
  scrobble.lastfmSessionKey =
      settings.value(QStringLiteral("scrobble/lastfmSession")).toString().toStdString();
  scrobble.listenbrainzEnabled =
      settings.value(QStringLiteral("scrobble/listenbrainzEnabled"), false).toBool();
  scrobble.listenbrainzToken =
      settings.value(QStringLiteral("scrobble/listenbrainzToken")).toString().toStdString();
  scrobble.announceNowPlaying =
      settings.value(QStringLiteral("scrobble/nowPlaying"), false).toBool();
  if (scrobbler_) scrobbler_->setConfig(scrobble);

  playlistController_->playlistMode_ = settings.value(QStringLiteral("playlist/mode"), QStringLiteral("integrada"))
                      .toString();
  // A chave é window/panelHeight (é o que saveSettings grava); integratedHeight é o nome
  // antigo e fica como leitura de migração.
  // Altura da lista quando o usuário estica a janela com ela aberta: lembrada entre
  // sessões, com piso no tamanho padrão (menos que isso não mostra a lista).
  playlistController_->integratedHeight_ =
      std::clamp(settings.value(QStringLiteral("window/panelHeight"), kPlaylistHeight).toInt(),
                 kPlaylistHeight, 900);
  const bool playlistVisibleSaved =
      settings.value(QStringLiteral("playlist/visible"), false).toBool();

  // Posições só fazem sentido onde a plataforma permite (ver windowPositionSupported).
#if defined(Q_OS_WIN)
  {
    QRect savedRect = settings.value(QStringLiteral("window/rect")).toRect();
    int savedX = settings.value(QStringLiteral("window/posX"), INT_MIN).toInt();
    int savedY = settings.value(QStringLiteral("window/posY"), INT_MIN).toInt();
    if (rectVersion < 2) {
      qreal dpr = 1.0;
      if (savedSize.isValid() && savedSize.width() > 0 && savedRect.width() > 0) {
        dpr = static_cast<qreal>(savedRect.width()) / savedSize.width();
      }
      if (dpr < 1.0 || dpr > 4.0) dpr = screenDprFor(this);
      savedRect = scaleRect(savedRect, 1.0 / dpr);
      if (savedX != INT_MIN) savedX = qRound(savedX / dpr);
      if (savedY != INT_MIN) savedY = qRound(savedY / dpr);
    }
    int targetHeight = compactHeight_;
    if (playlistVisibleSaved && playlistController_->playlistMode_ == QLatin1String("integrada")) {
      targetHeight = compactHeight_ + playlistController_->integratedHeight_;
    }
    geomLog(QStringLiteral("load: plataforma=%1 rect=%2,%3 %4x%5")
                .arg(QGuiApplication::platformName())
                .arg(savedRect.x())
                .arg(savedRect.y())
                .arg(savedRect.width())
                .arg(savedRect.height()));
    QRect targetRect = savedRect;
    if (!targetRect.isValid() && savedX != INT_MIN && savedY != INT_MIN) {
      targetRect = QRect(savedX, savedY, width, targetHeight);
    }
    if (windowPositionSupported() && targetRect.isValid()) {
      targetRect.setHeight(targetHeight);
      if (targetRect.width() < minimumWidth()) targetRect.setWidth(minimumWidth());
      if (targetRect.height() < minimumHeight()) targetRect.setHeight(minimumHeight());
      targetRect = keepOnScreen(targetRect);
      // Lista integrada: o novo compacto (display/transporte/status) não pode empurrar o
      // rodapé para baixo da área útil. Encolhe o painel o mínimo necessário, respeitando
      // o piso da lista, em vez de deixar a barra de status atrás da taskbar.
      if (playlistVisibleSaved && playlistController_->playlistMode_ == QLatin1String("integrada")) {
        QScreen* screen = QGuiApplication::screenAt(targetRect.center());
        if (screen == nullptr) screen = QGuiApplication::primaryScreen();
        if (screen != nullptr) {
          const QRect available = screen->availableGeometry();
          const int room = available.bottom() - targetRect.top() + 1;
          if (room >= compactHeight_ + kPlaylistHeight &&
              targetRect.height() > room) {
            playlistController_->integratedHeight_ =
                std::clamp(room - compactHeight_, kPlaylistHeight, 900);
            targetHeight = compactHeight_ + playlistController_->integratedHeight_;
            targetRect.setHeight(targetHeight);
          }
        }
      }
      // O Qt precisa conhecer o tamanho escolhido antes de mostrar a janela; caso contrário
      // `show()` reaplica o tamanho de construção e o SetWindowPos nativo só posiciona.
      resize(targetRect.size());
      applyNativeWindowRect(this, targetRect);
      width = targetRect.width();
      geomLog(QStringLiteral("load: retangulo nativo aplicado em %1,%2 %3x%4")
                  .arg(targetRect.x())
                  .arg(targetRect.y())
                  .arg(targetRect.width())
                  .arg(targetRect.height()));
    } else {
      resize(width, compactHeight_);
    }
  }
#else
  const QByteArray savedGeometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
  const bool hasSavedGeometry = windowPositionSupported() && !savedGeometry.isEmpty();
  geomLog(QStringLiteral("load: plataforma=%1 salva=%2 bytes")
              .arg(QGuiApplication::platformName())
              .arg(savedGeometry.size()));
  const int savedX = settings.value(QStringLiteral("window/posX"), INT_MIN).toInt();
  const int savedY = settings.value(QStringLiteral("window/posY"), INT_MIN).toInt();
  const bool restored = hasSavedGeometry && restoreGeometry(savedGeometry);
  if (hasSavedGeometry && !restored) {
    geomLog(QStringLiteral("load: restoreGeometry recusou o blob (plataforma %1)")
                .arg(QGuiApplication::platformName()));
  }
  if (restored) {
    if (savedX != INT_MIN && savedY != INT_MIN &&
        std::abs(x() - savedX) > 4 && qEnvironmentVariableIsSet("AMPLIA_DEBUG_GEOM")) {
      // Só registra: o `restoreGeometry` já aplica a posição, e corrigir com `move()`
      // mistura coordenadas de quadro e de cliente (deriva de um título por sessão).
      qInfo("restore: posição aplicada %d,%d (gravada %d,%d)", x(), y(), savedX, savedY);
    }
    if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_GEOM")) {
      qInfo("restore: geometria salva aplicada em %d,%d %dx%d", this->x(), this->y(),
            this->width(), this->height());
    }
    // Só a largura vem do restore; a altura compacta tem chave própria. Antes o compacto
    // era derivado da altura restaurada, então uma sessão com a lista aberta virava o
    // "tamanho do player" (1010 px) e, no XWayland, a janela era empurrada para y=0 por
    // não caber na tela — a posição "voltava para o centro" a cada abertura.
    width = this->width();
    // Fechada, a altura é o compacto — a geometria restaurada pode trazer o tamanho de uma
    // sessão com a lista aberta.
    if (!playlistVisibleSaved) {
      resize(width, compactHeight_);
    }
    // Geometria antiga pode ser mais estreita que o mínimo atual: crescer no showEvent faria
    // o gerenciador de janelas reposicionar a janela (parecia "abrir no centro"). Ajusta
    // agora, mantendo o canto superior esquerdo.
    if (this->width() < minimumWidth() || this->height() < minimumHeight()) {
      resize(std::max(this->width(), minimumWidth()), std::max(this->height(), minimumHeight()));
      geomLog(QStringLiteral("load: ajustado ao minimo %1x%2 em %3,%4")
                  .arg(this->width()).arg(this->height()).arg(x()).arg(y()));
    }
  }
#endif
  playlistController_->applyPlaylistMode();

  const int playlistW = settings.value(QStringLiteral("window/playlistWidth"), 440).toInt();
  const int playlistH = settings.value(QStringLiteral("window/playlistHeight"), 400).toInt();
  if (playlistController_->playlistWindow_ != nullptr) {
    if (windowPositionSupported()) {
#if defined(Q_OS_WIN)
      QRect savedPlaylistRect =
          settings.value(QStringLiteral("window/playlistRect")).toRect();
      const int playlistRectVersion =
          settings.value(QStringLiteral("window/playlistRectVersion"), 0).toInt();
      if (playlistRectVersion < 2 && savedPlaylistRect.isValid()) {
        qreal dpr = 1.0;
        if (playlistW > 0 && savedPlaylistRect.width() > 0) {
          dpr = static_cast<qreal>(savedPlaylistRect.width()) / playlistW;
        }
        if (dpr < 1.0 || dpr > 4.0) dpr = screenDprFor(playlistController_->playlistWindow_);
        savedPlaylistRect = scaleRect(savedPlaylistRect, 1.0 / dpr);
      }
      const QByteArray savedPlaylistGeometry =
          settings.value(QStringLiteral("window/playlistGeometry")).toByteArray();
      const QRect playlistRect = keepOnScreen(savedPlaylistRect);
      if (playlistRect.isValid()) {
        wamp::ui::prepareAuxiliaryChrome(playlistController_->playlistWindow_);
        playlistController_->playlistWindow_->resize(playlistRect.size());
        applyNativeWindowRect(playlistController_->playlistWindow_, playlistRect);
      } else if (!savedPlaylistGeometry.isEmpty()) {
        // Migração: o blob antigo já foi salvo com o chrome dos 30 px; preparar o chrome
        // antes do restore evita somar a barra de novo a cada abertura.
        wamp::ui::prepareAuxiliaryChrome(playlistController_->playlistWindow_);
        playlistController_->playlistWindow_->restoreGeometry(savedPlaylistGeometry);
      } else {
        playlistController_->playlistWindow_->resize(playlistW, playlistH);
      }
#else
      const QByteArray savedPlaylistGeometry =
          settings.value(QStringLiteral("window/playlistGeometry")).toByteArray();
      if (!savedPlaylistGeometry.isEmpty()) {
        playlistController_->playlistWindow_->restoreGeometry(savedPlaylistGeometry);
      } else {
        playlistController_->playlistWindow_->resize(playlistW, playlistH);
      }
#endif
    } else {
      playlistController_->playlistWindow_->resize(playlistW, playlistH);
    }
  }
  if (playlistVisibleSaved) {
    // Não abre aqui: o construtor roda antes de a janela principal ser mapeada, e no
    // Wayland o parentesco não seria enviado. showEvent() agenda a abertura.
    // Sincroniza o botão sem emitir toggled: o sinal chamaria setPlaylistVisible()
    // na hora e derrubaria o agendamento feito em showEvent().
    {
      const QSignalBlocker blocker(playlistButton_);
      playlistButton_->setChecked(true);
    }
    playlistController_->pendingPlaylistVisible_ = true;
  }

  // Sessão anterior: devolve a lista e a faixa atual, sem tocar (D-029). Arquivo passado
  // na linha de comando tem prioridade — nesse caso o construtor vem com restoreSession
  // desligado.
  if (restoreSession_) {
    const QStringList items = settings.value(QStringLiteral("playlist/items")).toStringList();
    if (!items.isEmpty()) {
      std::vector<std::string> paths;
      paths.reserve(static_cast<std::size_t>(items.size()));
      for (const QString& item : items) paths.push_back(item.toStdString());
      // Abertura instantânea: a lista vem da INI e as tags do cache, **sem** stat nem
      // sondagem. Tag só é atualizada ao tocar ou ao salvar no editor (D-082).
      for (const std::string& path : paths) {
        wamp::TrackInfo cached;
        cachedInfoFast(path, &cached);
      }
      playlistController_->playlist_->addAll(paths);
      playlistController_->rebuildPlaylist();

      const int current = settings.value(QStringLiteral("playlist/current"), -1).toInt();
      if (current >= 0 && current < static_cast<int>(playlistController_->playlist_->size())) {
        playlistController_->playlist_->setCurrent(static_cast<std::size_t>(current));
        openPath(QString::fromStdString(playlistController_->playlist_->at(static_cast<std::size_t>(current))),
                 false);
        playlistController_->list_->setCurrentRow(current);
        statusBar()->showMessage(
            tr("Sessão anterior: %1 faixa(s) — Play para continuar")
                .arg(playlistController_->playlist_->size()),
            8000);
      }
    }

    // Fila da sessão anterior (a estação vem junto: a semente está em cada entrada). A
    // faixa atual já voltou em pausa no bloco acima — repor a fila não toca nada, só
    // devolve o "o que vem depois". O painel abre depois, conforme `ui/queueVisible`.
    const QString queueJson = settings.value(QStringLiteral("queue/items")).toString();
    if (!queueJson.isEmpty()) {
      const QJsonDocument queueDoc = QJsonDocument::fromJson(queueJson.toUtf8());
      if (queueDoc.isArray()) {
        queueController_->pathQueue_.clear();
        for (const QJsonValue& value : queueDoc.array()) {
          const QJsonObject row = value.toObject();
          const QString path = row.value(QStringLiteral("path")).toString();
          if (path.isEmpty()) continue;
          const int origin = std::clamp(row.value(QStringLiteral("origin")).toInt(0), 0, 2);
          queueController_->pathQueue_.push_back({path.toStdString(), origin,
                                row.value(QStringLiteral("seed")).toString().toStdString()});
        }
        queueController_->refreshQueuePanel();
      }
      // Restaurar a fila sem restaurar "de onde ela vem" deixaria a estação órfã: as
      // entradas têm origem 2, mas ninguém saberia repor. O tipo e a semente vêm da INI.
      const QString kind = settings.value(QStringLiteral("station/kind")).toString();
      bool hasStationRows = false;
      for (const QueueEntry& entry : queueController_->pathQueue_) {
        if (entry.origin == 2) {
          hasStationRows = true;
          break;
        }
      }
      if (hasStationRows || !kind.isEmpty()) {
        libraryController_->stationRunning_ = true;
        libraryController_->stationHumor_ = kind == QStringLiteral("humor");
        libraryController_->stationSeedPath_ = settings.value(QStringLiteral("station/seed")).toString();
        // O que já estava na fila da estação não deve voltar logo na primeira reposição.
        libraryController_->stationPlayed_.clear();
        for (const QueueEntry& entry : queueController_->pathQueue_) {
          if (entry.origin == 2) libraryController_->stationPlayed_.insert(entry.path);
        }
        // O histórico escolhido pela estação vai além da fila: sem isto, o que já tocou
        // antes de fechar (e não está mais enfileirado) volta a ser candidato na sessão
        // seguinte, e a rádio repete a sequência depois de algumas faixas.
        const QString playedJson = settings.value(QStringLiteral("station/played")).toString();
        if (!playedJson.isEmpty()) {
          const QJsonDocument playedDoc = QJsonDocument::fromJson(playedJson.toUtf8());
          if (playedDoc.isArray()) {
            for (const QJsonValue& value : playedDoc.array()) {
              const QString path = value.toString();
              if (!path.isEmpty()) libraryController_->stationPlayed_.insert(path.toStdString());
            }
          }
        }
      }
    }
    // Faixa atual fora da playlist (rádio ou fila): não está em playlist/items nem em
    // queue/items; sem isto o Play da sessão seguinte começava pela próxima da fila. O
    // fechamento só grava playback/current se ainda faltarem 15 s ou mais para terminar.
    const QString currentPath = settings.value(QStringLiteral("playback/current")).toString();
    if (!currentPath.isEmpty() && engine_->track().path.empty() &&
        openPath(currentPath, false, false)) {
      if (libraryController_->stationRunning_) {
        libraryController_->stationPlayed_.insert(currentPath.toStdString());
      }
    }
  }
  settingsLoaded_ = true;
  // O menu da bandeja é montado antes de as preferências chegarem: sem esta passada ele
  // abre com "Aleatório"/"Repetir" desmarcados até alguém mexer na janela.
  updateTray();
  // A limpeza do cache de capas não precisa acontecer na abertura: espera a janela assentar.
  QTimer::singleShot(5000, this, [this] { pruneArtCache(); });
}

void MainWindow::saveSettings() {
  // Antes do loadSettings o estado ainda é o de fábrica: salvar aqui apagaria a sessão
  // anterior (o construtor monta a interface e mexe no painel da lista).
  if (!settingsLoaded_) return;
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("play/shuffle"), shuffle_);
  settings.setValue(QStringLiteral("play/shuffleLevel"), qRound(shuffleLevel_ * 100));
  settings.setValue(QStringLiteral("play/repeatMode"), repeatMode_);
  settings.setValue(QStringLiteral("play/restartOnPlay"), restartOnPlay_);
  if (volumeSlider_ != nullptr) settings.setValue(QStringLiteral("play/volume"), volumeSlider_->value());
  settings.setValue(QStringLiteral("play/remaining"), remaining_);
  settings.setValue(QStringLiteral("playlist/fontPx"), playlistController_->playlistFontPx_);
  settings.setValue(QStringLiteral("radio/seedBlend"), libraryController_->seedBlend_);
  settings.setValue(QStringLiteral("ui/queueVisible"),
                    queueController_->queuePanel_ != nullptr && queueController_->queuePanel_->isVisible());
  if (split_ != nullptr) {
    const QList<int> sizes = split_->sizes();
    QStringList parts;
    parts.reserve(sizes.size());
    for (int size : sizes) parts << QString::number(size);
    settings.setValue(QStringLiteral("playlist/queueSplit"), parts);
  }
  settings.setValue(QStringLiteral("window/easyMove"), easyMove_);
  settings.setValue(QStringLiteral("ui/deleteHintDismissed"), deleteHintDismissed_);
  if (playlistController_->playlistWindow_ != nullptr && playlistController_->playlistWindow_->isVisible() &&
      !playlistController_->playlistWindow_->isMinimized() && !playlistController_->playlistWindow_->isMaximized()) {
    settings.setValue(QStringLiteral("window/playlistWidth"), playlistController_->playlistWindow_->width());
    settings.setValue(QStringLiteral("window/playlistHeight"), playlistController_->playlistWindow_->height());
  }
  const bool playlistOpen = closing_ ? playlistController_->playlistOpenAtExit_ : playlistController_->playlistOpen_;
  // Maximizar não é "o tamanho que o usuário escolheu": guardar isso reabriria a janela
  // gigante sem a playlist.
  if (!playlistOpen && !isMaximized() && !isFullScreen()) {
    compactHeight_ = std::max(minimumHeight(), height());
  }
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("saveSettings: tamanho=%dx%d", width(), height());
  }
  if (!isMaximized() && !isFullScreen()) {
    // Com o painel aberto, a diferença para a altura compacta é a altura real do painel.
    if (playlistController_->playlistIntegrated() && playlistController_->playlistOpen_ && height() > compactHeight_) {
      playlistController_->integratedHeight_ = std::clamp(height() - compactHeight_, 160, 900);
    }
    // Tamanho vale em qualquer plataforma; só a posição depende do X11.
    settings.setValue(QStringLiteral("window/compactHeight"), compactHeight_);
    settings.setValue(QStringLiteral("window/size"), size());
    settings.setValue(QStringLiteral("window/panelHeight"), playlistController_->integratedHeight_);
  }
  // Biblioteca não é "tamanho da janela principal": as preferências precisam sobreviver
  // mesmo quando o app é fechado com a principal maximizada ou em tela cheia.
  settings.setValue(QStringLiteral("library/reopen"), libraryController_->libraryReopen_);
  // Sem esta chave o "lembrar estado" não tinha o que lembrar: a abertura seguinte nunca
  // encontrava a Biblioteca marcada como visível.
  settings.setValue(QStringLiteral("library/visible"),
                    libraryController_->library_ != nullptr && libraryController_->library_->isVisible());
  geomLog(QStringLiteral("saveSettings: plataforma=%1 posiçãoSuportada=%2 maximizada=%3")
              .arg(QGuiApplication::platformName())
              .arg(windowPositionSupported() ? 1 : 0)
              .arg(isMaximized() ? 1 : 0));
  if (forgetGeometry_) {
    // A opção acabou de ser desligada: nada de geometria nesta sessão.
  } else if (windowPositionSupported() && !isMaximized() && !isFullScreen() &&
             !isMinimized()) {
#if defined(Q_OS_WIN)
    const QRect nativeRect = nativeWindowRect(reinterpret_cast<HWND>(winId()));
    if (nativeRect.isValid()) {
      const QRect logicalRect = nativeToLogical(this, nativeRect);
      settings.setValue(QStringLiteral("window/rect"), logicalRect);
      settings.setValue(QStringLiteral("window/rectVersion"), 2);
      if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_GEOM")) {
        qInfo("save: gravando retangulo logico %d,%d %dx%d (nativo %d,%d %dx%d)",
              logicalRect.x(), logicalRect.y(), logicalRect.width(), logicalRect.height(),
              nativeRect.x(), nativeRect.y(), nativeRect.width(), nativeRect.height());
      }
      if (logicalRect.x() != 0 || logicalRect.y() != 0) {
        settings.setValue(QStringLiteral("window/posX"), logicalRect.x());
        settings.setValue(QStringLiteral("window/posY"), logicalRect.y());
      }
    }
#else
    if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_GEOM")) {
      qInfo("save: gravando posição %d,%d %dx%d", this->x(), this->y(), this->width(),
            this->height());
    }
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    // Posição explícita do quadro: o `restoreGeometry` guarda um blob com a geometria da
    // tela e, no XWayland, pode aplicar um y diferente do salvo. Os números crus são
    // reaplicados depois do restore e eliminam essa deriva entre sessões.
    // Coordenadas do cliente (x()/y()), que é o que `move()` posiciona. Usar o quadro aqui
    // criava deriva de um título de janela por sessão (o cliente era movido para o y do
    // quadro e o quadro recalculado 28 px acima na abertura seguinte).
    geomLog(QStringLiteral("save: cliente=%1,%2 quadro=%3,%4 tamanho=%5x%6")
                .arg(x())
                .arg(y())
                .arg(frameGeometry().x())
                .arg(frameGeometry().y())
                .arg(width())
                .arg(height()));
    // (0,0) é o que o Qt reporta antes de o gerenciador posicionar a janela; gravar isso
    // faria a próxima sessão abrir no canto.
    if (x() != 0 || y() != 0) {
      settings.setValue(QStringLiteral("window/posX"), x());
      settings.setValue(QStringLiteral("window/posY"), y());
    }
#endif
  }
  if (windowPositionSupported()) {
#if defined(Q_OS_WIN)
    // Só grava enquanto a janela está visível e normal: o último retângulo normal salvo é
    // preservado ao maximizar ou esconder (GetWindowPlacement devolve um retângulo normal
    // antigo nessas horas, antes de o usuário mover a janela).
    if (playlistController_->playlistWindow_ != nullptr && playlistController_->playlistWindow_->property("ampliaAuxChrome").toBool() &&
        playlistController_->playlistWindow_->isVisible() && !playlistController_->playlistWindow_->isMinimized() &&
        !playlistController_->playlistWindow_->isMaximized()) {
      const QRect rect = nativeWindowRect(reinterpret_cast<HWND>(playlistController_->playlistWindow_->winId()));
      if (rect.isValid()) {
        settings.setValue(QStringLiteral("window/playlistRect"),
                          nativeToLogical(playlistController_->playlistWindow_, rect));
        settings.setValue(QStringLiteral("window/playlistRectVersion"), 2);
      }
    }
    if (libraryController_->library_ != nullptr && libraryController_->library_->property("ampliaAuxChrome").toBool() &&
        libraryController_->library_->isVisible() && !libraryController_->library_->isMinimized() && !libraryController_->library_->isMaximized()) {
      const QRect rect = nativeWindowRect(reinterpret_cast<HWND>(libraryController_->library_->winId()));
      if (rect.isValid()) {
        settings.setValue(QStringLiteral("window/libraryRect"),
                          nativeToLogical(libraryController_->library_.get(), rect));
        settings.setValue(QStringLiteral("window/libraryRectVersion"), 2);
        settings.setValue(QStringLiteral("window/libraryWidth"), libraryController_->library_->width());
        settings.setValue(QStringLiteral("window/libraryHeight"), libraryController_->library_->height());
      }
    }
#else
    if (playlistController_->playlistWindow_ != nullptr && playlistOpen) {
      settings.setValue(QStringLiteral("window/playlistGeometry"),
                        playlistController_->playlistWindow_->saveGeometry());
    }
    if (libraryController_->library_ != nullptr && libraryController_->library_->isVisible()) {
      settings.setValue(QStringLiteral("window/libraryGeometry"), libraryController_->library_->saveGeometry());
    }
#endif
  }
  // Maximizada, a largura é a da tela, não a escolhida pelo usuário. Guardá-la fazia a
  // primeira abertura seguinte nascer com uma janela larga demais.
  if (!isMaximized() && !isFullScreen()) {
    settings.setValue(QStringLiteral("window/width"), width());
  }
  settings.setValue(QStringLiteral("window/collapsedHeight"), compactHeight_);
  settings.setValue(QStringLiteral("window/closeToTray"), closeToTray_);
  settings.setValue(QStringLiteral("playlist/visible"), playlistOpen);
  settings.setValue(QStringLiteral("playlist/mode"), playlistController_->playlistMode_);
  settings.setValue(QStringLiteral("window/integratedHeight"), playlistController_->integratedHeight_);
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_CLOSE")) {
    qInfo("saveSettings: playlistOpen=%d", playlistOpen ? 1 : 0);
  }
  settings.setValue(QStringLiteral("playlist/showPath"), playlistController_->showPath_);
  // Sessão: a próxima abertura devolve a lista e a faixa atual (carregada em pausa).
  // Mas quando o app foi aberto com arquivos na linha de comando, a lista em memória começa
  // do zero: gravar isso apagaria a sessão anterior. Só grava se ela foi restaurada ou se o
  // usuário mexeu na lista durante esta execução.
  const bool savePlaylist = playlistController_->sessionRestored_ || playlistController_->playlistDirty_;
  if (savePlaylist && playlistController_->playlist_ != nullptr && !playlistController_->playlist_->empty()) {
    QStringList items;
    items.reserve(static_cast<int>(playlistController_->playlist_->size()));
    for (const std::string& path : playlistController_->playlist_->items()) items << QString::fromStdString(path);
    settings.setValue(QStringLiteral("playlist/items"), items);
    const int current = playlistController_->playlist_->hasCurrent()
                            ? static_cast<int>(playlistController_->playlist_->currentIndex())
                            : -1;
    settings.setValue(QStringLiteral("playlist/current"), current);
  } else if (savePlaylist) {
    settings.remove(QStringLiteral("playlist/items"));
    settings.remove(QStringLiteral("playlist/current"));
  }
  // Fila: o que ainda não tocou sobrevive à sessão — é ela que carrega a estação (a
  // semente vai em cada entrada). JSON numa chave só: caminho de música aceita qualquer
  // caractere, e separador textual (':', '|', tab) quebraria num nome real.
  // Mesma regra da playlist: aberto com arquivos na linha de comando, a fila em memória
  // começou vazia e gravar isso apagaria a estação da sessão anterior.
  if (playlistController_->sessionRestored_) {
    if (!queueController_->pathQueue_.empty()) {
      QJsonArray rows;
      for (const QueueEntry& entry : queueController_->pathQueue_) {
        QJsonObject row;
        row.insert(QStringLiteral("path"), QString::fromStdString(entry.path));
        row.insert(QStringLiteral("origin"), entry.origin);
        if (!entry.seed.empty()) {
          row.insert(QStringLiteral("seed"), QString::fromStdString(entry.seed));
        }
        rows.append(row);
      }
      settings.setValue(QStringLiteral("queue/items"),
                        QString::fromUtf8(QJsonDocument(rows).toJson(QJsonDocument::Compact)));
      // A estação sobrevive à sessão junto da fila: sem isto, a fila restaurada esvazia e
      // ninguém repõe — o usuário fica com a playlist tocando sem entender por quê.
      if (libraryController_->stationRunning_) {
        settings.setValue(QStringLiteral("station/kind"),
                          libraryController_->stationHumor_ ? QStringLiteral("humor") : QStringLiteral("radio"));
        settings.setValue(QStringLiteral("station/seed"), libraryController_->stationSeedPath_);
        QJsonArray played;
        for (const std::string& path : libraryController_->stationPlayed_) {
          played.append(QString::fromStdString(path));
        }
        settings.setValue(QStringLiteral("station/played"),
                          QString::fromUtf8(QJsonDocument(played).toJson(QJsonDocument::Compact)));
      } else {
        settings.remove(QStringLiteral("station/kind"));
        settings.remove(QStringLiteral("station/seed"));
        settings.remove(QStringLiteral("station/played"));
      }
    } else {
      settings.remove(QStringLiteral("queue/items"));
      settings.remove(QStringLiteral("station/kind"));
      settings.remove(QStringLiteral("station/seed"));
      settings.remove(QStringLiteral("station/played"));
    }
    // Faixa atual fora da playlist (rádio/fila): a próxima sessão a carrega em pausa, em
    // vez de começar pela próxima da fila. Perto do fim (menos de 15 s para terminar) a
    // sessão seguinte pode começar pela próxima; essa é a única exceção.
    bool saveCurrent = false;
    const wamp::TrackInfo current = engine_->track();
    if (!current.path.empty()) {
      const bool onPlaylistCurrent =
          playlistController_->playlist_ != nullptr && playlistController_->playlist_->hasCurrent() &&
          playlistController_->playlist_->at(playlistController_->playlist_->currentIndex()) == current.path;
      if (!onPlaylistCurrent) {
        const std::int64_t duration = engine_->durationMs();
        const std::int64_t remaining = duration - engine_->positionMs();
        if (duration <= 0 || remaining >= 15000) {
          settings.setValue(QStringLiteral("playback/current"),
                            QString::fromStdString(current.path));
          saveCurrent = true;
        }
      }
    }
    if (!saveCurrent) settings.remove(QStringLiteral("playback/current"));
  }
  if (scrobbler_) {
    const wamp::ScrobbleConfig scrobble = scrobbler_->config();
    settings.setValue(QStringLiteral("scrobble/lastfmEnabled"), scrobble.lastfmEnabled);
    settings.setValue(QStringLiteral("scrobble/lastfmApiKey"),
                      QString::fromStdString(scrobble.lastfmApiKey));
    settings.setValue(QStringLiteral("scrobble/lastfmSecret"),
                      QString::fromStdString(scrobble.lastfmSharedSecret));
    settings.setValue(QStringLiteral("scrobble/lastfmSession"),
                      QString::fromStdString(scrobble.lastfmSessionKey));
    settings.setValue(QStringLiteral("scrobble/listenbrainzEnabled"), scrobble.listenbrainzEnabled);
    settings.setValue(QStringLiteral("scrobble/listenbrainzToken"),
                      QString::fromStdString(scrobble.listenbrainzToken));
    settings.setValue(QStringLiteral("scrobble/nowPlaying"), scrobble.announceNowPlaying);
  }

  // A INI guarda a session key do Last.fm e o token do ListenBrainz: só o dono lê.
  settings.sync();
  QFile::setPermissions(settingsFile(),
                        QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

void MainWindow::saveSettingsNow() { saveSettings(); }

void MainWindow::restartForLanguage() {
  qInfo("amplia: recriando a interface (idioma=%s)", qPrintable(wamp::ui::languageFromSettings()));
  saveSettings();
  if (restartHandler_) restartHandler_();
}

void MainWindow::setRestartHandler(std::function<void()> handler) {
  restartHandler_ = std::move(handler);
}
