#include "main_window_common.h"

using namespace wamp::ui::detail;

MainWindow::MainWindow(QWidget* parent, bool restoreSession)
    : QMainWindow(parent),
      engine_(std::make_unique<wamp::PlayerEngine>()),
      queueController_(std::make_unique<QueueController>(this)),
      libraryController_(std::make_unique<LibraryController>(this)),
      playlistController_(std::make_unique<PlaylistController>(this)) {
  restoreSession_ = restoreSession;
  playlistController_->sessionRestored_ = restoreSession;
  applyThemeFromSettings();
  setWindowTitle(QStringLiteral("Amplia"));
#if defined(Q_OS_WIN)
  // O chrome é desenhado pelo app (title_bar.cpp): sem a moldura do sistema, o
  // título/controles acompanham o tema como o resto da janela.
  setWindowFlag(Qt::FramelessWindowHint, true);
#endif
  setAcceptDrops(true);
  // Delete só atua dentro da playlist/fila; o MainWindow::keyPressEvent mostra o
  // aviso quando a tecla chega sem foco nessas duas áreas (o atalho do menu foi
  // retirado para não interceptar a tecla antes do filtro da fila).
  buildUi();
  buildMenus();
#if defined(Q_OS_WIN)
  // Título próprio acima da barra de menus: os dois viram o "menu widget" da janela,
  // para o chrome ficar na ordem certa (título em cima, menus embaixo).
  {
    auto* chrome = new QWidget(this);
    auto* chromeLayout = new QVBoxLayout(chrome);
    chromeLayout->setContentsMargins(0, 0, 0, 0);
    chromeLayout->setSpacing(0);
    titleBar_ = new wamp::ui::TitleBar(chrome);
    chromeLayout->addWidget(titleBar_);
    chromeLayout->addWidget(menuBar());
    setMenuWidget(chrome);
  }
#endif
  wireShortcuts();
  resize(460, 236);
  taskbar_ = std::make_unique<wamp::ui::WindowsTaskbar>();

  // Callbacks do engine chegam da thread de controle: tudo é reenviado para a thread
  // da interface antes de tocar em widgets.
  // MPRIS2: o player aparece para o controle de mídia do sistema (e para o playerctl).
#if defined(Q_OS_WIN)
  void* nativeWindow = reinterpret_cast<void*>(winId());
#else
  void* nativeWindow = nullptr;  // MPRIS não precisa de handle de janela
#endif
  mpris_ = wamp::makeMediaServer(
      wamp::MediaHooks{
          .state = [this] { return engine_->state(); },
          .positionMs = [this] { return engine_->positionMs(); },
          .track = [this] { return engine_->track(); },
          .artPath = [this] { return artPath_; },
          .hasNext =
              [this] {
                if (!queueController_->pathQueue_.empty()) return true;
                if (!playlistController_->playlist_ || playlistController_->playlist_->empty()) return false;
                if (!playlistController_->playlist_->hasCurrent()) return true;
                return shuffle_ || !playlistController_->playlist_->isLast(playlistController_->playlist_->currentIndex());
              },
          .hasPrevious =
              [this] { return playlistController_->playlist_ && playlistController_->playlist_->hasCurrent() && playlistController_->playlist_->currentIndex() > 0; },
          .play =
              [this] {
                startPlayback();
                refresh();
              },
          .pause =
              [this] {
                engine_->pause();
                refresh();
              },
          .playPause = [this] { togglePlayPause(); },
          .stop =
              [this] {
                engine_->stop();
                refresh();
              },
          .next = [this] { playNext(); },
          .previous = [this] { playPrevious(); },
          .seekTo =
              [this](std::int64_t ms) {
                engine_->seek(ms);
                refresh();
              },
          .openPath = [this](const std::string& path) { return openPath(QString::fromStdString(path)); },
          .shuffle = [this] { return shuffle_; },
          .setShuffle = [this](bool on) {
            if (on != shuffle_) toggleShuffle();
          },
          .repeat = [this] { return repeatActive(); },
          .setRepeat = [this](bool on) { setRepeatMode(on ? 1 : 0); },
          .repeatMode = [this] { return repeatMode_; },
          .setRepeatMode = [this](int mode) { setRepeatMode(mode); },
          .volume = [this] { return static_cast<double>(engine_->volume()); },
          .setVolume =
              [this](double value) {
                engine_->setVolume(static_cast<float>(value));
                if (volumeSlider_ != nullptr) {
                  volumeSlider_->setValue(static_cast<int>(value * 100.0 + 0.5));
                }
                refresh();
              },
          .raise = [this] {
            raise();
            activateWindow();
          },
          // "Sair" do MPRIS é sair de verdade, não esconder para a bandeja.
          .quit = [this] {
            quitting_ = true;
            close();
          },
      },
      nativeWindow);
  if (!mpris_->start()) {
    qWarning("amplia: MPRIS2 não entrou no barramento; o controle de mídia não vai aparecer");
  }

  // Scrobbling: fila própria em disco, envio assíncrono. As chaves vêm da INI
  // (Preferências ▸ Scrobbling); sem chave, nada é enviado.
  scrobbler_ = std::make_unique<wamp::Scrobbler>(this);
  connect(scrobbler_.get(), &wamp::Scrobbler::statusMessage, this, [this](const QString& text) {
    statusBar()->showMessage(text, 8000);
  });

  engine_->setCallbacks({
      [this] { QMetaObject::invokeMethod(this, [this] { onTrackEnded(); }, Qt::QueuedConnection); },
      [this](const std::string& message) {
        const QString text = QString::fromStdString(message);
        QMetaObject::invokeMethod(
            this, [this, text] { showError(text); }, Qt::QueuedConnection);
      },
      [this](const wamp::TrackInfo& info) {
        const QString path = QString::fromStdString(info.path);
        QMetaObject::invokeMethod(
            this, [this, path] { applyGaplessTrackChange(path); }, Qt::QueuedConnection);
      },
  });

  // Fila de leitura de metadados: uma thread própria, uma faixa por vez. O resultado
  // volta por invokeMethod porque o callback chega da thread de leitura.
  scanner_ = std::make_unique<wamp::MetadataScanner>();
  // Cache de tags em SQLite: abrir a playlist não precisa reler arquivo por arquivo.
  const QString dataDir = wamp::paths::dataDir();
  QDir().mkpath(dataDir);
  cache_ = std::make_unique<wamp::TagCache>(
      (dataDir + QStringLiteral("/library.db")).toStdString());
  std::string cacheError;
  if (!cache_->open(&cacheError)) {
    qWarning("amplia: cache de tags indisponível: %s", cacheError.c_str());
    cache_.reset();
    // O caso que importa é o banco de uma versão mais nova: sem aviso a biblioteca
    // apareceria vazia e pareceria perda de dados. A janela ainda não existe na tela,
    // então o aviso sai depois que ela sobe.
    if (!cacheError.empty()) {
      const QString message = QString::fromStdString(cacheError);
      QTimer::singleShot(400, this, [this, message] {
        QMessageBox::warning(this, tr("Biblioteca"), message);
      });
    }
  }

  scanner_->setCallback([this](const std::string& path, const wamp::TrackInfo& info, bool ok) {
    QMetaObject::invokeMethod(
        this, [this, path, info, ok] { onMetadata(path, info, ok); }, Qt::QueuedConnection);
  });

  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &MainWindow::refresh);
  timer_->start(200);

  // O "agente": ícone na bandeja com os comandos do agente do Winamp.
  buildTray();

  // Altura compacta medida com a playlist fechada: é ela que a janela retoma ao fechar,
  // e também o piso da janela — o painel de sete segmentos não pode ser esmagado. O
  // mínimo do layout só existe depois de ativá-lo, então o piso vem de kCompactFloor.
  layout()->activate();
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_LAYOUT")) {
    qInfo("hint janela=%dx%d display=%dx%d minimo=%dx%d",
          sizeHint().width(), sizeHint().height(), display_->sizeHint().width(),
          display_->sizeHint().height(), minimumSizeHint().width(), minimumSizeHint().height());
    for (int i = 0; i < layout()->count(); ++i) {
      QLayoutItem* item = layout()->itemAt(i);
      qInfo("  item %d: hint=%dx%d", i, item->sizeHint().width(), item->sizeHint().height());
    }
  }
  compactHeight_ = std::max(kCompactFloor, sizeHint().height());
  // O player é de largura fixa: display (453) + coluna (46) + margens. Abaixo disso os
  // widgets passam a se sobrepor, então o mínimo acompanha o tamanho natural do bloco.
  const int naturalWidth = std::max(480, sizeHint().width());
  setMinimumSize(naturalWidth, compactHeight_);

  // Quem acabou de trocar de backend precisa de uma confirmação visível — sem isso a
  // primeira abertura em XWayland (centrada, porque ainda não existe posição gravada)
  // parece que a opção não funcionou.
  // Duas leituras: logo após o mapeamento e dois segundos depois. Se a segunda diferir, o
  // gerenciador de janelas moveu a janela por conta própria (é o que faz parecer "centro").
  QTimer::singleShot(0, this, [this] {
    geomLog(QStringLiteral("pos: após mostrar %1,%2 (plataforma %3)")
                .arg(x()).arg(y()).arg(QGuiApplication::platformName()));
  });
  QTimer::singleShot(2000, this, [this] {
    geomLog(QStringLiteral("pos: após 2s %1,%2 tamanho %3x%4")
                .arg(x()).arg(y()).arg(width()).arg(height()));
  });
  geomLog(QStringLiteral("abrir: plataforma=%1 pref=%2")
              .arg(QGuiApplication::platformName())
              .arg(QSettings(settingsFile(), QSettings::IniFormat)
                       .value(QStringLiteral("window/xwaylandPosition"), false)
                       .toBool()
                       ? 1
                       : 0));
  if (AMPLIA_TEST_HOOK("AMPLIA_BACKEND_SWITCHED")) {
    const bool xcb = QGuiApplication::platformName().contains(QStringLiteral("xcb"));
    qInfo("amplia: backend trocado para %s", xcb ? "xcb" : QGuiApplication::platformName().toUtf8().constData());
    QTimer::singleShot(600, this, [this, xcb] {
      statusBar()->showMessage(xcb ? tr("Posição das janelas ativa — arraste o player para o lugar")
                                   : tr("Modo Wayland: a posição é decidida pelo sistema"),
                               6000);
      // Grava já a posição de abertura: a partir daqui ela é a referência da sessão.
      if (xcb) QTimer::singleShot(1500, this, [this] { scheduleSettingsSave(); });
    });
    qunsetenv("AMPLIA_BACKEND_SWITCHED");
  }
  loadSettings();
  schedulePendingPlaylistOpen();
  loadEqualizer();
  // Fila de indexação que sobrou da sessão anterior (fechou no meio, kill, queda).
  resumePendingScan();

  // Depuração: simula o usuário esticando a janela (o KWin não permite redimensionar
  // por script no Wayland sem interação).
  // Depuração: troca o modo da playlist em tempo de execução (a sessão de teste não
  // consegue clicar no combo de Preferências).
  // Escapes de teste do backend. Depois do `execv` o ambiente é herdado, então eles
  // precisam ser idempotentes: se o valor já é o desejado, não reinicia de novo.
  auto restartWithValue = [this](bool value) {
    QSettings settings(settingsFile(), QSettings::IniFormat);
    const bool current = settings.value(QStringLiteral("window/xwaylandPosition"), false).toBool();
    if (current == value) return;
    settings.setValue(QStringLiteral("window/xwaylandPosition"), value);
    settings.sync();
    restartWithPlatformChange();
  };
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_XWAYLAND_DIALOG")) {
    const bool value = qEnvironmentVariableIntValue("AMPLIA_TEST_XWAYLAND_DIALOG") != 0;
    // O ambiente é herdado pelo execv: sem tirar a variável (e sem comparar com o estado
    // atual) a sessão nova repetiria o pedido para sempre.
    const bool current =
        QSettings(settingsFile(), QSettings::IniFormat)
            .value(QStringLiteral("window/xwaylandPosition"), false)
            .toBool();
    if (current != value) {
      QTimer::singleShot(1500, this, [this, value] {
        qunsetenv("AMPLIA_TEST_XWAYLAND_DIALOG");
        persistXwaylandChoice(value);
        restartWithPlatformChange();
      });
    }
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_XWAYLAND_ON")) {
    QTimer::singleShot(1500, this, [restartWithValue] { restartWithValue(true); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_XWAYLAND_OFF")) {
    QTimer::singleShot(1500, this, [restartWithValue] { restartWithValue(false); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_MODE")) {
    const QString mode = qEnvironmentVariable("AMPLIA_TEST_MODE");
    QTimer::singleShot(1500, this, [this, mode] {
      playlistController_->setPlaylistMode(mode);
      QTimer::singleShot(600, this, [this] {
        qInfo("teste modo=%s externa_visivel=%d painel_na_externa=%d pai_do_painel=%s painel_visivel=%d",
              qPrintable(playlistController_->playlistMode_),
              playlistController_->playlistWindow_ != nullptr && playlistController_->playlistWindow_->isVisible() ? 1 : 0,
              playlistController_->playlistPanel_ != nullptr && playlistController_->playlistPanel_->parentWidget() == playlistController_->playlistWindow_ ? 1 : 0,
              playlistController_->playlistPanel_ ? playlistController_->playlistPanel_->parentWidget()->metaObject()->className() : "-",
              playlistController_->playlistPanel_ && playlistController_->playlistPanel_->isVisible() ? 1 : 0);
      });
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_RESIZE")) {
    QTimer::singleShot(1200, this, [this] {
      resize(width(), compactHeight_ + qEnvironmentVariableIntValue("AMPLIA_TEST_RESIZE"));
    });
  }

  // Depuração: fecha pelo caminho normal (passa pelo closeEvent), para testar a bandeja.
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_HIDE")) {
    QTimer::singleShot(1500, this, [this] { close(); });
  }

  // Escape de depuração: salva a própria janela em PNG (sem capturar a tela do usuário).
  if (AMPLIA_TEST_HOOK("AMPLIA_GRAB")) {
    const QString target = qEnvironmentVariable("AMPLIA_GRAB");
    // Atraso ajustável: útil para pegar a interface em estados transitórios (fila de
    // metadados, abertura da playlist). Padrão 2,5 s.
    const int grabDelay = AMPLIA_TEST_HOOK("AMPLIA_GRAB_DELAY_MS")
                              ? qEnvironmentVariableIntValue("AMPLIA_GRAB_DELAY_MS")
                              : 2500;
    QTimer::singleShot(grabDelay, this, [this, target] {
      grab().save(target);
      qInfo("amplia: janela %dx%d compacta=%d display=%dx%d", width(), height(), compactHeight_,
            display_ ? display_->width() : -1, display_ ? display_->height() : -1);
      qInfo("amplia: janela salva em %s", qPrintable(target));
    });
  }

  // Escape de depuração: salva a janela auxiliar da playlist (sem capturar a tela).
  // Depuração: abrir a Biblioteca e fotografá-la, para testar sem teclado (a sessão de
  // teste não injeta atalhos).
  // A análise local é "preguiçosa": só roda para o que toca. A amostra continua 12 s, mas
  // a primeira olhada é aos 5 s — em faixa curta, esperar 20 s perdia a chance de gravar.
  auto* analysisTimer = new QTimer(this);
  analysisTimer->setInterval(5000);
  connect(analysisTimer, &QTimer::timeout, this, [this] { libraryController_->saveTrackAnalysis(); });
  analysisTimer->start();

  if (libraryController_->libraryReopen_) {
    QSettings settings(wamp::ui::settingsFileForTests(), QSettings::IniFormat);
    if (settings.value(QStringLiteral("library/visible"), false).toBool()) {
      QTimer::singleShot(300, this, [this] { libraryController_->openLibrary(); });
    }
  }
  if (QSettings(settingsFile(), QSettings::IniFormat)
          .value(QStringLiteral("ui/queueVisible"), false)
          .toBool() &&
      queueController_->queuePanel_ != nullptr) {
    queueController_->queuePanelUserHidden_ = false;
    queueController_->queuePanel_->setVisible(true);
    queueController_->refreshQueuePanel();
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_QUEUE")) {
    QTimer::singleShot(1200, this, [this] {
      QStringList paths;
      for (int i = 0; i < std::min(3, playlistController_->list_->count()); ++i) {
        if (QListWidgetItem* item = playlistController_->list_->item(i)) {
          paths.append(item->data(Qt::UserRole).toString());
        }
      }
      queueController_->enqueuePaths(paths, 0);
      qInfo("amplia: teste fila com %zu item(s)", queueController_->pathQueue_.size());
      if (queueController_->queuePanel_ != nullptr) queueController_->queuePanel_->setVisible(true);
      queueController_->refreshQueuePanel();
    });
  }
  // Gancho de teste: abre o lote do autotag com os áudios de uma pasta, sem passar pela
  // Biblioteca (que mexeria na configuração do usuário).
  if (AMPLIA_TEST_HOOK("AMPLIA_BATCH_TAGS")) {
    const QString folder = qEnvironmentVariable("AMPLIA_BATCH_TAGS");
    QTimer::singleShot(600, this, [this, folder] {
      QStringList paths;
      QDirIterator it(folder, QDir::Files);
      while (it.hasNext()) {
        const QString file = it.next();
        const QString suffix = QFileInfo(file).suffix().toLower();
        if (suffix == QStringLiteral("mp3") || suffix == QStringLiteral("flac") ||
            suffix == QStringLiteral("m4a")) {
          paths.append(file);
        }
      }
      wamp::ui::BatchTagDialog dialog(cache_.get(), paths, this);
      if (AMPLIA_TEST_HOOK("AMPLIA_BATCH_AUTOSTART")) {
        QTimer::singleShot(200, &dialog, &wamp::ui::BatchTagDialog::start);
      }
      dialog.exec();
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_UNDO")) {
    QTimer::singleShot(2500, this, [this] {
      if (cache_ == nullptr) return;
      const int restored = wamp::ui::BatchReviewDialog::undoLastBatch(cache_.get(), this, false);
      qInfo("amplia: desfeitas %d faixa(s)", restored);
      QTimer::singleShot(500, this, [this] {
        if (libraryController_->library_ != nullptr) libraryController_->refreshLibrary();
      });
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_REVIEW")) {
    QTimer::singleShot(2500, this, [this] {
      if (cache_ == nullptr) return;
      qInfo("amplia: revisão com %d item(s)", cache_->reviewCount());
      wamp::ui::BatchReviewDialog dialog(cache_.get(), this);
      dialog.exec();
    });
  }
  // Ganchos de teste do QoL: menu/popup não recebe clique sintético, então o estado é posto
  // por variável de ambiente para a captura.
  if (AMPLIA_TEST_HOOK("AMPLIA_SLEEP_MINUTES")) {
    const int minutes = qEnvironmentVariableIntValue("AMPLIA_SLEEP_MINUTES");
    QTimer::singleShot(600, this, [this, minutes] { setSleepTimer(minutes); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_PREFERENCES")) {
    QTimer::singleShot(600, this, [this] { openPreferences(); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_LIBRARY")) {
    QTimer::singleShot(0, this, [this] { libraryController_->openLibrary(); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_RESCAN")) {
    QTimer::singleShot(200, this, [this] { libraryController_->rescanLibrary(); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_GRAB_LIBRARY")) {
    const QString target = qEnvironmentVariable("AMPLIA_GRAB_LIBRARY");
    const int libraryDelay = AMPLIA_TEST_HOOK("AMPLIA_GRAB_DELAY_MS")
                                 ? qEnvironmentVariableIntValue("AMPLIA_GRAB_DELAY_MS")
                                 : 4000;
    QTimer::singleShot(libraryDelay, this, [this, target] {
      if (!libraryController_->library_) return;
      libraryController_->library_->grab().save(target);
      qInfo("amplia: biblioteca %dx%d visivel=%d", libraryController_->library_->width(), libraryController_->library_->height(),
            libraryController_->library_->isVisible() ? 1 : 0);
    });
  }

  if (AMPLIA_TEST_HOOK("AMPLIA_GRAB_PLAYLIST")) {
    const QString target = qEnvironmentVariable("AMPLIA_GRAB_PLAYLIST");
    QTimer::singleShot(3000, this, [this, target] {
      if (playlistController_->playlistIntegrated()) {
        if (playlistController_->playlistPanel_ == nullptr) return;
        playlistController_->playlistPanel_->grab().save(target);
        qInfo("amplia: playlist integrada %dx%d visivel=%d", playlistController_->playlistPanel_->width(),
              playlistController_->playlistPanel_->height(), playlistController_->playlistPanel_->isVisible() ? 1 : 0);
        return;
      }
      if (playlistController_->playlistWindow_ == nullptr) return;
      playlistController_->playlistWindow_->grab().save(target);
      qInfo("amplia: playlist %dx%d visivel=%d", playlistController_->playlistWindow_->width(),
            playlistController_->playlistWindow_->height(), playlistController_->playlistWindow_->isVisible() ? 1 : 0);
    });
  }

  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_EQUALIZER")) {
    QTimer::singleShot(400, this, &MainWindow::openEqualizer);
  }

  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_FILEINFO")) {
    QTimer::singleShot(400, this, &MainWindow::openFileInfo);
  }

  // Ajuda e Sobre também abrem sozinhos: são janelas que só o clique alcança.
  if (AMPLIA_TEST_HOOK("AMPLIA_START_STATION")) {
    // Teste sem ponteiro (o XWayland congela o mouse em algumas sessões): abre a estação
    // do mesmo jeito que o botão do nó abre.
    QTimer::singleShot(1500, this, [this] { libraryController_->startRadioStation(QString()); });
  }
  // F5 sem ponteiro: exportar/importar o arquivo do dataset pelo mesmo caminho do menu.
  if (AMPLIA_TEST_HOOK("AMPLIA_EXPORT_SHARE")) {
    const QString target = qEnvironmentVariable("AMPLIA_EXPORT_SHARE");
    QTimer::singleShot(1200, this, [this, target] {
      if (cache_ == nullptr) return;
      const std::vector<wamp::ShareRow> rows = cache_->shareExport(std::string(), nullptr);
      QString error;
      if (!wamp::ui::writeShareFile(target, rows, &error)) {
        qInfo("amplia: exportação falhou: %s", qPrintable(error));
        return;
      }
      qInfo("amplia: exportadas %d linha(s) para %s", static_cast<int>(rows.size()),
            qPrintable(target));
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_IMPORT_SHARE")) {
    const QString source = qEnvironmentVariable("AMPLIA_IMPORT_SHARE");
    QTimer::singleShot(1400, this, [this, source] {
      if (cache_ == nullptr) return;
      std::vector<wamp::ShareRow> rows;
      int broken = 0;
      QString error;
      if (!wamp::ui::readShareFile(source, &rows, &broken, &error)) {
        qInfo("amplia: importação falhou: %s", qPrintable(error));
        return;
      }
      const auto report =
          cache_->shareImport(rows, QFileInfo(source).fileName().toStdString(), nullptr);
      qInfo("amplia: %d herdada(s), %d já medidas, %d inválida(s), %d não encontrada(s), %d ilegível(is) (arquivo com %d linha(s))",
            report.inherited, report.alreadyMeasured, report.invalid, report.unmatched, broken,
            static_cast<int>(rows.size()));
      libraryController_->refreshLibrary();
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_UNDO_SHARE")) {
    QTimer::singleShot(2600, this, [this] {
      if (cache_ == nullptr) return;
      wamp::TagCache::ShareImportRecord record;
      if (!cache_->latestShareImport(&record, nullptr)) {
        qInfo("amplia: desfazer sem importação registrada");
        return;
      }
      const auto report = cache_->undoShareImport(record.id, nullptr);
      qInfo("amplia: desfazer %d/%d restaurada(s), %d já medidas, %d ausente(s) (arquivo %s)",
            report.restored, record.inherited, report.keptMeasured, report.missing,
            record.file.c_str());
      libraryController_->refreshLibrary();
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_SHARE_PREVIEW")) {
    // Só abre a pré-visualização, sem importar: é o gancho de captura do diálogo.
    QTimer::singleShot(1600, this, [this] {
      if (cache_ == nullptr) return;
      const QString source = qEnvironmentVariable("AMPLIA_OPEN_SHARE_PREVIEW");
      std::vector<wamp::ShareRow> rows;
      int broken = 0;
      QString error;
      if (!wamp::ui::readShareFile(source, &rows, &broken, &error)) {
        qInfo("amplia: pré-visualização falhou: %s", qPrintable(error));
        return;
      }
      auto* dialog =
          new wamp::ui::SharePreviewDialog(QFileInfo(source).fileName(),
                                           cache_->sharePreview(rows), this);
      dialog->setModal(false);
      dialog->setAttribute(Qt::WA_DeleteOnClose);
      dialog->show();
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_HELP")) {
    QTimer::singleShot(400, this, &MainWindow::openHelp);
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_ABOUT")) {
    QTimer::singleShot(400, this, &MainWindow::openAbout);
  }
  // Aparência é não modal e também só abre por menu: o gancho confere o editor em captura.
  if (AMPLIA_TEST_HOOK("AMPLIA_MARK_UNMEASURED")) {
    // Gancho de teste: marca a faixa como "não medir" pelo mesmo caminho do Alt+3.
    const QString path = qEnvironmentVariable("AMPLIA_MARK_UNMEASURED");
    QTimer::singleShot(1200, this, [this, path] {
      libraryController_->markTrackDoNotMeasure(path);
      qInfo("amplia: marcada como não medir %s", qPrintable(path));
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_THEME")) {
    QTimer::singleShot(700, this, &MainWindow::openThemeDialog);
  }
  // Avaliação rápida: abre a janela e, com AMPLIA_BATCH_ANALYSIS=1, já começa.
  if (AMPLIA_TEST_HOOK("AMPLIA_MEASUREMENT_INFO")) {
    // Gancho de teste: abre a caixa "Como a medição funciona" sem mouse.
    QTimer::singleShot(2000, this, [this] {
      if (libraryController_->library_ != nullptr) libraryController_->library_->showMeasurementInfo();
    });
  }
  // Ganchos de teste do que não se consegue clicar por automação neste ambiente (o KWin
  // descarta os botões do dispositivo virtual do ydotool): entregam o **mesmo** evento pelo
  // filtro da janela, então exercitam o caminho real do Alt+clique e do arrasto do divisor.
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_ALTCLICK")) {
    const int row = qEnvironmentVariableIntValue("AMPLIA_TEST_ALTCLICK");
    QTimer::singleShot(1500, this, [this, row] {
      if (playlistController_->list_ == nullptr || row < 0 || row >= playlistController_->list_->count()) return;
      QListWidgetItem* item = playlistController_->list_->item(row);
      playlistController_->list_->scrollToItem(item);
      for (int pass = 0; pass < 2; ++pass) {
        const QPoint pos = playlistController_->list_->visualItemRect(item).center();
        QMouseEvent press(QEvent::MouseButtonPress, pos, playlistController_->list_->viewport()->mapToGlobal(pos),
                          Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
        QApplication::sendEvent(playlistController_->list_->viewport(), &press);
        qInfo("amplia: alt+clique de teste %d/2 na linha %d — fila agora com %d",
              pass + 1, row, static_cast<int>(queueController_->pathQueue_.size()));
      }
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_QUEUE_ALTCLICK")) {
    QTimer::singleShot(1700, this, [this] {
      if (queueController_->queueList_ == nullptr || queueController_->queueList_->count() == 0) {
        qInfo("amplia: fila vazia — nada a tirar");
        return;
      }
      const int before = static_cast<int>(queueController_->pathQueue_.size());
      QListWidgetItem* item = queueController_->queueList_->item(0);
      const QPoint pos = queueController_->queueList_->visualItemRect(item).center();
      QMouseEvent press(QEvent::MouseButtonPress, pos, queueController_->queueList_->viewport()->mapToGlobal(pos),
                        Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
      QApplication::sendEvent(queueController_->queueList_->viewport(), &press);
      qInfo("amplia: alt+clique na fila — %d -> %d", before, static_cast<int>(queueController_->pathQueue_.size()));
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_SPLIT")) {
    QTimer::singleShot(1900, this, [this] {
      if (split_ == nullptr || split_->count() < 2) return;
      QSplitterHandle* handle = split_->handle(1);
      if (handle == nullptr) return;
      const QPoint start = handle->rect().center();
      const QPoint moved = start - QPoint(0, 120);  // puxa para cima: a fila cresce
      QMouseEvent press(QEvent::MouseButtonPress, start, handle->mapToGlobal(start),
                        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(handle, &press);
      QMouseEvent move(QEvent::MouseMove, moved, handle->mapToGlobal(moved),
                       Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(handle, &move);
      QMouseEvent release(QEvent::MouseButtonRelease, moved, handle->mapToGlobal(moved),
                          Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(handle, &release);
      const QList<int> sizes = split_->sizes();
      qInfo("amplia: divisor movido 120 px — playlist %d, fila %d",
            sizes.value(0), sizes.value(1));
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_ANALYSIS")) {
    QTimer::singleShot(900, this, &MainWindow::openBatchAnalysis);
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_BATCH_ANALYSIS")) {
    QTimer::singleShot(1200, this, [this] {
      openBatchAnalysis();
      if (analysisDialog_ == nullptr) return;
      QTimer::singleShot(300, analysisDialog_, [dialog = analysisDialog_] {
        dialog->start();
      });
    });
  }

  // Escape de depuração: abre o Jump to File sozinho (usado para conferir o desenho).
  if (AMPLIA_TEST_HOOK("AMPLIA_CALIBRATE")) {
    QTimer::singleShot(1500, this, [this] { calibrateVisual(nullptr); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_OPEN_JUMP")) {
    QTimer::singleShot(400, this, &MainWindow::openJumpToFile);
  }
  // Camada A da F5: o mapa de teclas do original, sem inventar combinações.
  const auto shortcut = [this](const QKeySequence& keys, auto handler) {
    auto* action = new QAction(this);
    action->setShortcut(keys);
    action->setShortcutContext(Qt::WindowShortcut);
    connect(action, &QAction::triggered, this, handler);
    addAction(action);
  };
  shortcut(QKeySequence(Qt::Key_Right), [this] {
    engine_->seek(std::min(engine_->durationMs(), engine_->positionMs() + 5000));
  });
  shortcut(QKeySequence(Qt::Key_Left), [this] {
    engine_->seek(std::max<std::int64_t>(0, engine_->positionMs() - 5000));
  });
  shortcut(QKeySequence(Qt::Key_Up), [this] {
    volumeSlider_->setValue(std::min(100, volumeSlider_->value() + 2));
  });
  shortcut(QKeySequence(Qt::Key_Down), [this] {
    volumeSlider_->setValue(std::max(0, volumeSlider_->value() - 2));
  });
  shortcut(QKeySequence(QStringLiteral("Ctrl+T")), [this] { toggleTimeMode(); });
  shortcut(QKeySequence(Qt::Key_M), [this] { toggleMute(); });
  // Pular dez faixas: Num. 1 / Num. 3 como no original; Ctrl+setas para teclados sem teclado numérico.
  shortcut(QKeySequence(Qt::Key_1 | Qt::KeypadModifier), [this] { jumpTracks(-10); });
  shortcut(QKeySequence(Qt::Key_3 | Qt::KeypadModifier), [this] { jumpTracks(10); });
  shortcut(QKeySequence(QStringLiteral("Ctrl+Left")), [this] { jumpTracks(-10); });
  shortcut(QKeySequence(QStringLiteral("Ctrl+Right")), [this] { jumpTracks(10); });
  // Tamanho do texto da playlist. Além de Ctrl+Shift+= / -, aceitamos o "=" e o "-" sem
  // Shift e o teclado numérico (KeypadPlus/KeypadMinus), que o Qt entrega como teclas
  // próprias — era o caso do "+" do numérico que não respondia.
  const auto biggerFont = [this] {
    setPlaylistFontSize(playlistController_->playlistFontPx_ + 1);
    saveSettings();
  };
  const auto smallerFont = [this] {
    setPlaylistFontSize(playlistController_->playlistFontPx_ - 1);
    saveSettings();
  };
  shortcut(QKeySequence(QStringLiteral("Ctrl+Shift+=")), biggerFont);
  shortcut(QKeySequence(QStringLiteral("Ctrl+=")), biggerFont);
  shortcut(QKeySequence(QStringLiteral("Ctrl+Num++")), biggerFont);
  shortcut(QKeySequence(QStringLiteral("Ctrl+Shift+-")), smallerFont);
  shortcut(QKeySequence(QStringLiteral("Ctrl+-")), smallerFont);
  shortcut(QKeySequence(QStringLiteral("Ctrl+Num+-")), smallerFont);
  shortcut(QKeySequence(QStringLiteral("Ctrl+Shift+0")), [this] {
    setPlaylistFontSize(11);
    saveSettings();
  });

  // Camada C: janelas. Alt+W/E/G focam (mostrando, quando preciso); Ctrl+Tab alterna.
  shortcut(QKeySequence(QStringLiteral("Alt+W")), [this] {
    show();
    raise();
    activateWindow();
  });
  shortcut(QKeySequence(QStringLiteral("Alt+E")), [this] { focusPlaylist(); });
  shortcut(QKeySequence(QStringLiteral("Ctrl+Tab")), [this] { cycleWindows(); });

  // Contador da fila de metadados e versão ficam fixos na barra: a mensagem passageira
  // (showMessage) some sozinha e não serve para acompanhar um lote grande.
  queueLabel_ = new QLabel(this);
  queueLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  queueLabel_->setObjectName(QStringLiteral("queueLabel"));
  queueLabel_->hide();
  statusBar()->setSizeGripEnabled(false);
  queueLabel_->setContentsMargins(4, 0, 8, 0);
  statusBar()->addWidget(queueLabel_, 1);

  versionLabel_ = new QLabel(this);
  versionLabel_->setObjectName(QStringLiteral("versionLabel"));
  versionLabel_->setToolTip(tr("Versão desta compilação do Amplia"));
  // Só os dois dados: o nome do app já está na janela, na bandeja e no menu.
  // O canal entra colado (0.9.0-rc2) e o hash entre parênteses, para a mensagem ficar curta.
  const QString version = QStringLiteral(AMPLIA_RELEASE).isEmpty()
                              ? QStringLiteral(AMPLIA_VERSION)
                              : QStringLiteral(AMPLIA_VERSION "-" AMPLIA_RELEASE);
  versionLabel_->setText(QStringLiteral("%1 (%2)").arg(version, QStringLiteral(AMPLIA_GIT)));
  versionLabel_->setContentsMargins(8, 0, 6, 0);
  updateNotice_ = new QLabel(this);
  updateNotice_->setObjectName(QStringLiteral("updateNotice"));
  updateNotice_->setTextFormat(Qt::RichText);
  updateNotice_->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
  updateNotice_->setContentsMargins(0, 0, 6, 0);
  updateNotice_->hide();
  connect(updateNotice_, &QLabel::linkActivated, this, [this] {
    QString version;
    QString path;
    if (wamp::ui::pendingUpdate(&version, &path)) {
      installPendingUpdate();
    } else {
      openUpdateDialog();
    }
  });
  statusBar()->addPermanentWidget(updateNotice_);
  statusBar()->addPermanentWidget(versionLabel_);

  statusBar()->showMessage(tr("Arraste arquivos para a playlist ou use Arquivo ▸ Abrir"));
  refresh();
  setupUpdater();
}

MainWindow::~MainWindow() {
  // Fecha a fila antes dos widgets: a thread de leitura é juntada aqui.
  if (scanner_) {
    scanner_->setCallback(nullptr);
    scanner_->clearPending();
  }
}

void MainWindow::buildUi() {
  auto* central = new QWidget(this);
  auto* layout = new QVBoxLayout(central);
  layout->setContentsMargins(10, 8, 10, 8);
  layout->setSpacing(8);
  mainLayout_ = layout;

  // O display ocupa o lugar do título e da barra de posição: relógio, informações do
  // arquivo, faixa e a própria barra (que agora é o controle de posição).
  display_ = new wamp::ui::DisplayPanel(central);
  // A capa do painel sai do mesmo cache por álbum que a lista usa. A extração roda em
  // thread separada; quando termina, `loaded` pede o desenho de novo.
  covers_ = new wamp::ui::CoverCache(this);
  connect(covers_, &wamp::ui::CoverCache::loaded, this, [this] { refreshPanelArt(); });
  // Altura fixa: o painel tem geometria desenhada à mão e não pode ser comprimido pela
  // lista da playlist quando ela abre.
  display_->setFixedHeight(display_->sizeHint().height());
  visualLast_ = std::chrono::steady_clock::now();
  visualTimer_ = new QTimer(this);
  visualTimer_->setInterval(1000 / std::max(1, visualFps_));
  connect(visualTimer_, &QTimer::timeout, this, &MainWindow::updateVisual);
  visualTimer_->start();

  connect(display_, &wamp::ui::DisplayPanel::seekRequested, this, [this](qint64 ms) {
    engine_->seek(ms);
    refresh();
  });
  connect(display_, &wamp::ui::DisplayPanel::equalizerClicked, this, [this] {
    engine_->setEqualizerEnabled(!engine_->equalizerEnabled());
    saveEqualizer();
    refresh();
  });
  connect(display_, &wamp::ui::DisplayPanel::repeatClicked, this, &MainWindow::toggleRepeat);
  connect(display_, &wamp::ui::DisplayPanel::shuffleClicked, this, &MainWindow::toggleShuffle);
  connect(display_, &wamp::ui::DisplayPanel::timeClicked, this, &MainWindow::toggleTimeMode);

  // Sem stretch no display: com o display elástico, esticar a janela abria um vão em
  // branco em cima e embaixo dele; o espaço extra tem que ir para a playlist.
  display_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

  auto roundButton = [central](wamp::ui::RoundButton::GlyphPainter glyph, int size) {
    auto* button = new wamp::ui::RoundButton(central);
    button->setGlyph(std::move(glyph));
    button->setFixedSize(size, size);
    return button;
  };

  // A coluna vive dentro de um QWidget: um layout solto com stretch empurraria a linha
  // inteira e abriria espaço em volta do display. Ela desce pela faixa do transporte (como
  // no original), então quem manda na altura é o bloco display+transporte, não o display.
  auto* sideWidget = new QWidget(central);
  sideWidget->setFixedWidth(28);
  auto* sideButtons = new QVBoxLayout(sideWidget);
  // Cinco botões de 28 px: 5*28 + 4*3 = 152 px, cabendo nos 154 px do display.
  sideButtons->setSpacing(3);
  sideButtons->setContentsMargins(0, 0, 0, 0);

  shuffleButton_ = roundButton(wamp::ui::paintShuffle, 28);
  shuffleButton_->setCheckable(true);
  shuffleButton_->setToolTip(tr("Sorteio (S) — nível em Preferências"));
  connect(shuffleButton_, &QPushButton::clicked, this, &MainWindow::toggleShuffle);
  sideButtons->addWidget(shuffleButton_);

  repeatButton_ = roundButton(
      [](QPainter& painter, const QRectF& box, const QColor& color) {
        wamp::ui::paintRepeat(painter, box, color, false);
      },
      28);
  repeatButton_->setCheckable(true);
  repeatButton_->setToolTip(tr("Repetição desligada (R)"));
  connect(repeatButton_, &QPushButton::clicked, this, &MainWindow::toggleRepeat);
  sideButtons->addWidget(repeatButton_);

  // ML fica entre os modos e o PL: em cima os modos de reprodução, embaixo as janelas.
  mlButton_ = roundButton(nullptr, 28);
  mlButton_->setText(QStringLiteral("ML"));
  mlButton_->setFixedSize(28, 28);
  mlButton_->setCursor(Qt::PointingHandCursor);
  mlButton_->setToolTip(tr("Biblioteca (Alt+L)"));
  connect(mlButton_, &QPushButton::clicked, this, [this] {
    if (libraryController_->library_ != nullptr && libraryController_->library_->isVisible()) {
      libraryController_->library_->hide();
      return;
    }
    libraryController_->openLibrary();
  });
  sideButtons->addWidget(mlButton_);

  playlistButton_ = roundButton(nullptr, 28);
  playlistButton_->setText(QStringLiteral("PL"));
  playlistButton_->setCheckable(true);
  playlistButton_->setFixedSize(28, 28);
  playlistButton_->setCursor(Qt::PointingHandCursor);
  playlistButton_->setToolTip(tr("Mostrar / ocultar a playlist"));
  connect(playlistButton_, &QPushButton::toggled, this, [this](bool visible) { playlistController_->setPlaylistVisible(visible); });
  sideButtons->addWidget(playlistButton_);

  // Equalizador: o aceso é "ligado", o clique abre a janela — são dois estados, como no
  // original. Desligar pelo botão fecha a janela.
  eqButton_ = roundButton(
      [](QPainter& painter, const QRectF& box, const QColor& color) {
        painter.setPen(QPen(color, 1.6));
        const double xs[3] = {0.28, 0.50, 0.72};
        const double knobs[3] = {0.36, 0.66, 0.46};
        for (int i = 0; i < 3; ++i) {
          const double x = box.left() + box.width() * xs[i];
          painter.drawLine(QPointF(x, box.top() + box.height() * 0.08),
                           QPointF(x, box.top() + box.height() * 0.92));
          const double y = box.top() + box.height() * knobs[i];
          painter.setBrush(color);
          painter.drawRect(QRectF(x - 2.2, y - 1.1, 4.4, 2.2));
          painter.setBrush(Qt::NoBrush);
        }
      },
      28);
  eqButton_->setCheckable(true);
  eqButton_->setToolTip(tr("Equalizador (Alt+G) — acende quando o equalizador está ligado"));
  // Este botão **abre a janela** e mostra o estado; quem liga e desliga o equalizador é o
  // LED "EQ" do display, embaixo do relógio. Antes, entrar na janela pelo botão desligava a
  // equalização sem o usuário pedir — e o som mudava.
  connect(eqButton_, &QPushButton::clicked, this, [this] {
    if (eqDialog_ != nullptr && eqDialog_->isVisible()) {
      eqDialog_->close();
    } else {
      openEqualizer();
    }
    refresh();  // o aceso é do equalizador, não de quem abriu a janela
  });
  sideButtons->addWidget(eqButton_);

  // Transporte circular, mute e volume — os botões redondos deixam mais largura para a
  // barra de volume do que os retangulares de antes.
  auto* row = new QHBoxLayout();
  row->setSpacing(6);
  row->setContentsMargins(0, 0, 0, 0);

  prevButton_ = roundButton(wamp::ui::paintPrevious, 30);
  prevButton_->setToolTip(tr("Faixa anterior (Z)"));
  connect(prevButton_, &QPushButton::clicked, this, &MainWindow::playPrevious);
  row->addWidget(prevButton_);

  playButton_ = roundButton(wamp::ui::paintPlay, 30);
  playButton_->setCheckable(true);
  playButton_->setToolTip(tr("Reproduzir (espaço, X) — tocando, recomeça a faixa"));
  connect(playButton_, &QPushButton::clicked, this, [this] {
    // Com a faixa andando, o play funciona como "do início" — atalho do original.
    if (restartOnPlay_ && engine_->state() == wamp::PlaybackState::Playing) {
      engine_->seek(0);
    } else {
      startPlayback();
    }
    refresh();
  });
  row->addWidget(playButton_);

  pauseButton_ = roundButton(wamp::ui::paintPause, 30);
  pauseButton_->setCheckable(true);
  pauseButton_->setToolTip(tr("Pausar (espaço, C)"));
  connect(pauseButton_, &QPushButton::clicked, this, [this] {
    engine_->pause();
    refresh();
  });
  row->addWidget(pauseButton_);

  stopButton_ = roundButton(wamp::ui::paintStop, 30);
  stopButton_->setToolTip(tr("Parar (V)"));
  connect(stopButton_, &QPushButton::clicked, this, [this] {
    finishScrobble();
    scrobbleStartUnix_ = 0;  // próxima reprodução começa uma sessão nova
    engine_->stop();
    refresh();
  });
  row->addWidget(stopButton_);

  nextButton_ = roundButton(wamp::ui::paintNext, 30);
  nextButton_->setToolTip(tr("Próxima faixa (B)"));
  connect(nextButton_, &QPushButton::clicked, this, &MainWindow::playNext);
  row->addWidget(nextButton_);

  muteButton_ = roundButton(
      [](QPainter& painter, const QRectF& box, const QColor& color) {
        wamp::ui::paintVolume(painter, box, color, false);
      },
      30);
  muteButton_->setCheckable(true);
  muteButton_->setToolTip(tr("Silenciar / restaurar volume"));
  connect(muteButton_, &QPushButton::clicked, this, [this] { toggleMute(); });
  row->addWidget(muteButton_);

  volumeSlider_ = new wamp::ui::ClickSlider(Qt::Horizontal, central);
  volumeSlider_->setRange(0, 100);
  volumeSlider_->setValue(80);
  volumeSlider_->setMinimumWidth(120);
  volumeSlider_->setToolTip(QStringLiteral("Volume"));
  connect(volumeSlider_, &QSlider::valueChanged, this, [this](int value) {
    if (value > 0) lastVolume_ = value;
    engine_->setVolume(static_cast<float>(value) / 100.0f);
    if (muteButton_ != nullptr) {
      const bool muted = value == 0;
      muteButton_->setGlyph([muted](QPainter& painter, const QRectF& box, const QColor& color) {
        wamp::ui::paintVolume(painter, box, color, muted);
      });
      muteButton_->setChecked(value == 0);
    }
  });
  row->addWidget(volumeSlider_, 1);

  // A coluna de estado fica ao lado do display e centralizada nele (é o que agrada o
  // olho); o transporte ocupa a largura inteira logo abaixo.
  auto* displayRow = new QHBoxLayout();
  displayRow->setSpacing(6);
  displayRow->addWidget(display_, 1);
  displayRow->addWidget(sideWidget, 0, Qt::AlignVCenter);
  layout->addLayout(displayRow, 0);
  // O transporte termina na coluna do contador de tempo total, não na borda da janela:
  // antes a barra de volume atravessava a faixa da direita e ficava mais larga que o
  // display. A margem é a coluna de estado + o respiro + a margem interna do contador.
  auto* transportRow = new QHBoxLayout();
  transportRow->setContentsMargins(0, 0, 0, 0);
  transportRow->setSpacing(0);
  transportRow->addLayout(row, 1);
  transportRow->addSpacing(sideWidget->minimumWidth() + displayRow->spacing() +
                           wamp::ui::DisplayPanel::kTimeInset);
  layout->addLayout(transportRow, 0);

  // Editor de playlist em janela auxiliar: Qt::Tool com pai não entra na barra de tarefas
  // nem no Alt+Tab, e o compositor a mantém junto da principal. Assim o botão PL não
  // redimensiona a janela do player (era o que fazia a janela inteira se mexer).
  // Qt::Dialog (e não Qt::Tool) de propósito: no Wayland é o tipo "diálogo" que faz o Qt
  // enviar o xdg_toplevel.set_parent — o KWin então trata a janela como dependente e a
  // tira da barra de tarefas. Com Qt::Tool o parentesco nunca chegava ao compositor.
  playlistController_->playlistWindow_ = new QWidget(this, Qt::Tool);
  playlistController_->playlistWindow_->setWindowTitle(QStringLiteral("Playlist"));
  playlistController_->playlistWindow_->resize(440, 400);
  // No Wayland o papel "tool" sozinho não basta para o KWin tirar a janela da barra de
  // tarefas: o que marca a subordinação é o xdg_toplevel.set_parent, que o Qt só envia se
  // a janela-mãe já tiver handle quando esta é criada. Por isso o handle da playlist é
  // criado tarde, em setPlaylistVisible() — nunca aqui, durante o construtor.
  auto* windowLayout = new QVBoxLayout(playlistController_->playlistWindow_);
  windowLayout->setContentsMargins(8, 8, 8, 8);
  windowLayout->setSpacing(0);

  playlistController_->playlistPanel_ = new QWidget();
  // Sem altura fixa: quem absorve o espaço quando a janela é esticada é a lista. O
  // tamanho é controlado pelo resize (compacto + kPlaylistHeight) e pela altura
  // compacta limitada ao bloco natural. Altura fixa aqui virava vão em branco.
  playlistController_->playlistPanel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

  {
    // Teclas do Playlist Editor: Espaço mostra a faixa que está tocando; Ctrl+A
    // seleciona tudo. Ficam presas ao painel, não à janela: assim seguem a lista quando
    // ela muda de dono (integrada ↔ janela própria) e só valem com o foco dentro da lista.
    auto* showPlaying = new QAction(playlistController_->playlistPanel_);
    // Sem atalho no QAction: as teclas são tratadas no eventFilter da lista
    // (ShortcutOverride), senão brigam com os atalhos da janela principal.
    showPlaying->setText(tr("Ir para a faixa tocando"));
    connect(showPlaying, &QAction::triggered, this, [this] {
      if (playlistController_->list_ == nullptr || !playlistController_->playlist_->hasCurrent()) return;
      const int row = static_cast<int>(playlistController_->playlist_->currentIndex());
      if (QListWidgetItem* item = playlistController_->list_->item(row)) playlistController_->list_->scrollToItem(item);
    });
    playlistController_->playlistPanel_->addAction(showPlaying);

    auto* selectAll = new QAction(playlistController_->playlistPanel_);
    selectAll->setText(tr("Selecionar tudo"));
    connect(selectAll, &QAction::triggered, this, [this] {
      if (playlistController_->list_ == nullptr) return;
      playlistController_->list_->selectAll();
    });
    playlistController_->playlistPanel_->addAction(selectAll);
  }
  auto* panelLayout = new QVBoxLayout(playlistController_->playlistPanel_);
  panelLayout->setContentsMargins(0, 0, 0, 0);
  panelLayout->setSpacing(4);

  // Arrastar de qualquer ponto: quando ligado, um clique no painel do display ou no
  // fundo da janela inicia o movimento de sistema (no Wayland, startSystemMove é o
  // único caminho — o cliente não escolhe posição sozinho).
  display_->installEventFilter(this);
  central->installEventFilter(this);

  playlistController_->list_ = new PlaylistWidget(playlistController_->playlistPanel_);
  playlistController_->list_->setObjectName(QStringLiteral("playlistList"));
  setPlaylistFontSize(playlistController_->playlistFontPx_);
  playlistController_->delegate_ = new PlaylistDelegate(playlistController_->list_);
  playlistController_->list_->setItemDelegate(playlistController_->delegate_);
  playlistController_->list_->setUniformItemSizes(true);
  playlistController_->list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  playlistController_->list_->setAcceptDrops(true);  // o drop é tratado pelo eventFilter da viewport
  playlistController_->list_->viewport()->setAcceptDrops(true);
  // Arrastar linhas: reordenar dentro da lista e mandar faixas para a fila. O modo
  // DragDrop (em vez de NoDragDrop) é o que troca o cursor de "proibido" pelo de mover.
  playlistController_->list_->setDragEnabled(true);
  playlistController_->list_->setDragDropMode(QAbstractItemView::DragDrop);
  playlistController_->list_->setDefaultDropAction(Qt::MoveAction);
  playlistController_->list_->setDropIndicatorShown(true);
  // Alt+clique esquerdo enfileira (como o JTFE do Winamp); clique direito abre o menu.
  playlistController_->list_->viewport()->installEventFilter(this);
  // Enter toca a selecionada, Delete remove — atalhos da lista do Winamp.
  playlistController_->list_->installEventFilter(this);
  connect(playlistController_->list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
    playIndex(static_cast<std::size_t>(playlistController_->list_->row(item)));
  });
  // A altura da lista e a da fila são do usuário: um divisor vertical entre as duas, com
  // cinco faixas visíveis de cada lado como piso. Antes a fila tinha altura fixa (96 px) e
  // só nove das dezenove linhas apareciam.
  split_ = new QSplitter(Qt::Vertical, playlistController_->playlistPanel_);
  split_->setChildrenCollapsible(false);
  split_->setHandleWidth(6);
  split_->addWidget(playlistController_->list_);
  split_->setStretchFactor(0, 1);
  split_->setStretchFactor(1, 0);
  panelLayout->addWidget(split_, 1);

  // Fila própria: fica abaixo da lista, escondida quando vazia. É a única lista de "o que
  // toca depois" — as marcas numéricas antigas na playlist foram aposentadas (D-117).
  queueController_->queuePanel_ = new QWidget(playlistController_->playlistPanel_);
  auto* queueLayout = new QVBoxLayout(queueController_->queuePanel_);
  queueLayout->setContentsMargins(0, 4, 0, 0);
  queueLayout->setSpacing(2);
  queueController_->queueHeader_ = new QLabel(tr("Na fila (0)"), queueController_->queuePanel_);
  queueController_->queueHeader_->setObjectName(QStringLiteral("queueHeader"));
  queueController_->queueHeader_->setStyleSheet(QStringLiteral("color: %1;").arg(wamp::ui::activeTheme().windowText.name()));
  queueLayout->addWidget(queueController_->queueHeader_);

  // A linha da faixa atual fica no mesmo bloco visual da fila, mas fora dela: não entra
  // em pathQueue_, não conta no cabeçalho e não é tocada/limpa/reordenada com a fila.
  const int rowHeight = std::max(18, playlistController_->list_->fontMetrics().height() + 8);
  const int currentRowHeight = std::max(18, playlistController_->list_->fontMetrics().height() + 6);
  queueController_->queueBox_ = new QFrame(queueController_->queuePanel_);
  queueController_->queueBox_->setObjectName(QStringLiteral("queueBox"));
  queueController_->queueBox_->setProperty("focused", false);
  auto* queueBoxLayout = new QVBoxLayout(queueController_->queueBox_);
  queueBoxLayout->setContentsMargins(0, 0, 0, 0);
  queueBoxLayout->setSpacing(0);

  queueController_->queueCurrent_ = new QListWidget(queueController_->queueBox_);
  queueController_->queueCurrent_->setObjectName(QStringLiteral("queueCurrent"));
  queueController_->queueCurrent_->setSelectionMode(QAbstractItemView::NoSelection);
  queueController_->queueCurrent_->setFocusPolicy(Qt::ClickFocus);
  queueController_->queueCurrent_->setFrameShape(QFrame::NoFrame);
  queueController_->queueCurrent_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  queueController_->queueCurrent_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  queueController_->queueCurrent_->setDragEnabled(false);
  queueController_->queueCurrent_->setAcceptDrops(false);
  queueController_->queueCurrent_->viewport()->setAcceptDrops(false);
  queueController_->queueCurrent_->setDropIndicatorShown(false);
  queueController_->queueCurrent_->setDragDropMode(QAbstractItemView::NoDragDrop);
  queueController_->queueCurrent_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  queueController_->queueCurrent_->setContextMenuPolicy(Qt::PreventContextMenu);
  queueController_->queueCurrent_->setFont(playlistController_->list_->font());
  queueController_->queueCurrent_->setFixedHeight(currentRowHeight);
  auto* currentRow = new QListWidgetItem(queueController_->queueCurrent_);
  currentRow->setFlags(Qt::ItemIsEnabled);
  currentRow->setData(kNowPlayingRole, 1);
  queueController_->queueCurrent_->setCurrentRow(0);
  queueController_->queueCurrentDelegate_ = new PlaylistDelegate(queueController_->queueCurrent_);
  queueController_->queueCurrentDelegate_->setTrackCount(1);
  queueController_->queueCurrent_->setItemDelegate(queueController_->queueCurrentDelegate_);
  queueController_->queueCurrent_->installEventFilter(this);
  queueController_->queueCurrent_->viewport()->installEventFilter(this);
  queueController_->queueCurrent_->hide();
  queueBoxLayout->addWidget(queueController_->queueCurrent_);

  queueController_->queueList_ = new QueueWidget(queueController_->queueBox_);
  queueController_->queueList_->setObjectName(QStringLiteral("queueList"));
  queueController_->queueList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  queueController_->queueList_->setSelectionMode(QAbstractItemView::SingleSelection);
  // Sem teto: a altura quem decide é o divisor. O piso de cinco linhas garante que dá para
  // ler e rolar a fila sem arrastar nada primeiro.
  queueController_->queueList_->setMinimumHeight(rowHeight * 5);
  playlistController_->list_->setMinimumHeight(rowHeight * 5);
  queueController_->queueList_->setDragEnabled(true);
  queueController_->queueList_->setAcceptDrops(true);
  queueController_->queueList_->viewport()->setAcceptDrops(true);
  queueController_->queueList_->setDragDropMode(QAbstractItemView::DragDrop);
  queueController_->queueList_->setDefaultDropAction(Qt::MoveAction);
  queueController_->queueList_->setDropIndicatorShown(true);
  // Mesmo desenho da lista de cima: fonte e cor do texto vêm do tema, sem cor própria.
  queueController_->queueList_->setFont(playlistController_->list_->font());
  queueController_->queueDelegate_ = new PlaylistDelegate(queueController_->queueList_);
  queueController_->queueList_->setItemDelegate(queueController_->queueDelegate_);
  queueController_->queueList_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(queueController_->queueList_, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
    const QModelIndex index = queueController_->queueList_->indexAt(pos);
    if (!index.isValid()) return;
    QMenu menu(queueController_->queueList_);
    QAction* tagInfo = menu.addAction(tr("Ver tag (Alt+3)"));
    QAction* tagRefresh = menu.addAction(tr("Atualizar tag"));
    menu.addSeparator();
    QAction* remove = menu.addAction(tr("Remover da fila"));
    QAction* chosen = menu.exec(queueController_->queueList_->viewport()->mapToGlobal(pos));
    if (chosen == nullptr) return;
    const std::size_t row = static_cast<std::size_t>(index.row());
    const QString path =
        row < queueController_->pathQueue_.size() ? QString::fromStdString(queueController_->pathQueue_[row].path) : QString();
    if (chosen == tagInfo) {
      openFileInfoFor(path);
    } else if (chosen == tagRefresh) {
      refreshTags({path});
    } else if (chosen == remove) {
      queueController_->rejectQueuedItem(row);
    }
  });
  queueController_->queueList_->installEventFilter(this);
  // O drop chega na **viewport** da lista (o QAbstractScrollArea engole o evento), então ela
  // precisa do filtro também — sem isso o arrasto caía na playlist, que é o pai.
  queueController_->queueList_->viewport()->installEventFilter(this);
  // A fila também recebe arrasto: soltar aqui enfileira com origem "BIBLIOTECA".
  queueController_->queueList_->setAcceptDrops(true);
  queueController_->queueList_->viewport()->setAcceptDrops(true);
  queueBoxLayout->addWidget(queueController_->queueList_);
  queueLayout->addWidget(queueController_->queueBox_);
  queueController_->queuePanel_->hide();
  queueController_->queuePanelUserHidden_ = true;
  split_->addWidget(queueController_->queuePanel_);
  queueController_->queuePanel_->setMinimumHeight(rowHeight * 6 + queueController_->queueHeader_->sizeHint().height() + 16);
  connect(split_, &QSplitter::splitterMoved, this, [this] { scheduleSettingsSave(); });
  connect(qApp, &QApplication::focusChanged, this, [this] {
    if (queueController_ != nullptr) queueController_->updateFocusStyle();
  });

  // Ações com atalho vivem num lugar só: dois QAction com o mesmo atalho fariam o Qt
  // reclamar de atalho ambíguo. Topo e rodapé apontam para as mesmas instâncias.
  actNewPlaylist_ = new QAction(tr("Nova playlist"), this);
  actNewPlaylist_->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
  connect(actNewPlaylist_, &QAction::triggered, this, [this] { playlistController_->newPlaylist(); });

  actOpenPlaylist_ = new QAction(tr("Abrir playlist\u2026"), this);
  actOpenPlaylist_->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
  connect(actOpenPlaylist_, &QAction::triggered, this, [this] { playlistController_->loadPlaylistDialog(); });

  actAddFiles_ = new QAction(tr("Adicionar arquivo(s)\u2026"), this);
  actAddFiles_->setShortcut(QKeySequence(QStringLiteral("L")));
  connect(actAddFiles_, &QAction::triggered, this, &MainWindow::addFilesDialog);

  actAddFolder_ = new QAction(tr("Adicionar pasta\u2026"), this);
  actAddFolder_->setShortcut(QKeySequence(QStringLiteral("Shift+L")));
  connect(actAddFolder_, &QAction::triggered, this, [this] { playlistController_->addFolderDialog(); });

  actSavePlaylist_ = new QAction(tr("Salvar playlist\u2026"), this);
  actSavePlaylist_->setShortcut(QKeySequence(QStringLiteral("Ctrl+S")));
  connect(actSavePlaylist_, &QAction::triggered, this, [this] { playlistController_->savePlaylistDialog(); });

  auto* panelButtons = new QHBoxLayout();
  panelButtons->setSpacing(4);

  // Três menus no rodapé, como o Playlist Editor do Winamp: Arquivo, Playlist e Ordenar.
  // As ações são as mesmas do menu do topo (mesmos atalhos), criadas uma vez só.
  auto* fileButton = new QPushButton(tr("Arquivo \u25be"), playlistController_->playlistPanel_);
  auto* footerFileMenu = new QMenu(fileButton);
  footerFileMenu->addAction(actNewPlaylist_);
  footerFileMenu->addAction(actOpenPlaylist_);
  footerFileMenu->addSeparator();
  footerFileMenu->addAction(actAddFiles_);
  footerFileMenu->addAction(actAddFolder_);
  footerFileMenu->addSeparator();
  footerFileMenu->addAction(actSavePlaylist_);
  fileButton->setMenu(footerFileMenu);
  panelButtons->addWidget(fileButton);

  auto* listButton = new QPushButton(tr("Playlist \u25be"), playlistController_->playlistPanel_);
  auto* listMenu = new QMenu(listButton);
  // Atalhos da lista: ficam presos à própria lista (WidgetWithChildrenShortcut), não à
  // janela. Assim a tecla da playlist só vale com a lista focada — a fila e a Biblioteca
  // não caem mais na playlist (itens 49/55 do BACKLOG).
  const auto listShortcut = [this](QMenu* menu, const QString& text, const QKeySequence& keys,
                                   auto handler) {
    auto* action = new QAction(text, playlistController_->list_);
    action->setShortcut(keys);
    action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(action, &QAction::triggered, this, handler);
    playlistController_->list_->addAction(action);
    menu->addAction(action);
    return action;
  };
  // Atalhos de janela para ações que mudam a lista inteira (início/fim), mas não são
  // "da lista": valem com a playlist fechada e a abrem, como no editor do Winamp.
  const auto windowShortcut = [this](QMenu* menu, const QString& text,
                                     const QKeySequence& keys, auto handler) {
    auto* action = new QAction(text, this);
    action->setShortcut(keys);
    action->setShortcutContext(Qt::WindowShortcut);
    connect(action, &QAction::triggered, this, handler);
    addAction(action);
    menu->addAction(action);
    return action;
  };
  listShortcut(listMenu, tr("Selecionar tudo"), QKeySequence(QStringLiteral("Ctrl+Alt+A")),
               [this] { playlistController_->selectAllItems(); });
  listShortcut(listMenu, tr("Selecionar nada"), QKeySequence(QStringLiteral("Ctrl+Alt+D")),
               [this] { playlistController_->selectNone(); });
  listShortcut(listMenu, tr("Inverter seleção"), QKeySequence(QStringLiteral("Ctrl+I")),
               [this] { playlistController_->invertSelection(); });
  windowShortcut(listMenu, tr("Início da lista"), QKeySequence(QStringLiteral("Ctrl+Z")),
                 [this] { playlistController_->selectFirst(); });
  windowShortcut(listMenu, tr("Fim da lista"), QKeySequence(QStringLiteral("Ctrl+B")),
                 [this] { playlistController_->selectLast(); });
  listMenu->addSeparator();
  // Sem atalho: Delete é tratado pelo filtro da playlist/fila, para não roubar a
  // tecla quando a fila (ou outra área) está com o foco (item 49 do BACKLOG).
  listMenu->addAction(tr("Remover selecionada"), this,
                      [this] { playlistController_->removeSelected(); });
  listShortcut(listMenu, tr("Manter só a seleção"), QKeySequence(QStringLiteral("Ctrl+Delete")),
               [this] { playlistController_->cropSelected(); });
  listShortcut(listMenu, tr("Limpar playlist"),
               QKeySequence(QStringLiteral("Ctrl+Shift+Delete")),
               [this] { playlistController_->clearPlaylist(); });
  listMenu->addSeparator();
  // Jump to File (",") e File Info (Alt+3) continuam globais: o Jump vale da janela toda
  // e o Alt+3 escolhe a faixa pela área em foco (playlist, fila ou Biblioteca).
  auto* jumpAction = new QAction(tr("Ir para a faixa…"), this);
  jumpAction->setShortcuts({QKeySequence(Qt::Key_Comma), QKeySequence(Qt::Key_J),
                            QKeySequence(Qt::Key_Period | Qt::KeypadModifier)});
  jumpAction->setShortcutContext(Qt::WindowShortcut);
  connect(jumpAction, &QAction::triggered, this, &MainWindow::openJumpToFile);
  addAction(jumpAction);
  listMenu->addAction(jumpAction);
  auto* fileInfoAction = new QAction(tr("Informações do arquivo"), this);
  fileInfoAction->setShortcut(QKeySequence(QStringLiteral("Alt+3")));
  fileInfoAction->setShortcutContext(Qt::WindowShortcut);
  connect(fileInfoAction, &QAction::triggered, this, &MainWindow::openFileInfo);
  addAction(fileInfoAction);
  listMenu->addAction(fileInfoAction);
  listShortcut(listMenu, tr("Remover arquivos inexistentes"),
               QKeySequence(QStringLiteral("Alt+Delete")),
               [this] { playlistController_->removeMissing(); });
  listShortcut(listMenu, tr("Abrir pasta"), QKeySequence(QStringLiteral("Ctrl+F")),
               [this] { playlistController_->openSelectedFolder(); });
  listShortcut(listMenu, tr("Marcar seleção"), QKeySequence(QStringLiteral("Alt+I")),
               [this] { bookmarkSelectedPlaylistItems(); });
  listMenu->addSeparator();
  showPathAction_ = listMenu->addAction(tr("Mostrar caminho completo"));
  showPathAction_->setCheckable(true);
  showPathAction_->setChecked(playlistController_->showPath_);
  connect(showPathAction_, &QAction::triggered, this, [this](bool on) {
    playlistController_->showPath_ = on;
    playlistController_->rebuildPlaylist();
    saveSettings();
  });
  listButton->setMenu(listMenu);
  panelButtons->addWidget(listButton);

  auto* sortButton = new QPushButton(tr("Ordenar \u25be"), playlistController_->playlistPanel_);
  auto* sortMenu = new QMenu(sortButton);
  listShortcut(sortMenu, tr("Por título"), QKeySequence(QStringLiteral("Ctrl+Shift+1")),
               [this] { playlistController_->sortPlaylist(0); });
  listShortcut(sortMenu, tr("Por nome de arquivo"),
               QKeySequence(QStringLiteral("Ctrl+Shift+2")),
               [this] { playlistController_->sortPlaylist(1); });
  listShortcut(sortMenu, tr("Por caminho"), QKeySequence(QStringLiteral("Ctrl+Shift+3")),
               [this] { playlistController_->sortPlaylist(2); });
  sortMenu->addSeparator();
  listShortcut(sortMenu, tr("Inverter lista"), QKeySequence(QStringLiteral("Ctrl+R")),
               [this] { playlistController_->reverseList(); });
  listShortcut(sortMenu, tr("Embaralhar lista"),
               QKeySequence(QStringLiteral("Ctrl+Shift+R")),
               [this] { playlistController_->shuffleList(); });
  sortButton->setMenu(sortMenu);
  panelButtons->addWidget(sortButton);

  auto* queueButton = new QPushButton(tr("Enfileirar"), playlistController_->playlistPanel_);
  queueButton->setToolTip(tr("Toca a seleção antes de seguir a ordem (ou Alt+clique)"));
  connect(queueButton, &QPushButton::clicked, this, [this] { queueController_->queueSelected(); });
  panelButtons->addWidget(queueButton);

  queueController_->queueToggle_ = new QPushButton(tr("Fila (0) ⌄"), playlistController_->playlistPanel_);
  queueController_->queueToggle_->setToolTip(tr("Ver ou esconder a fila (Ctrl+Shift+Q)"));
  connect(queueController_->queueToggle_, &QPushButton::clicked, this, [this] { queueController_->toggleQueuePanel(); });
  panelButtons->addWidget(queueController_->queueToggle_);

  queueController_->queueClear_ = new QPushButton(tr("Limpar fila"), playlistController_->playlistPanel_);
  queueController_->queueClear_->setToolTip(tr("Esvaziar a fila, sem mexer na playlist"));
  queueController_->queueClear_->setEnabled(false);
  connect(queueController_->queueClear_, &QPushButton::clicked, this, [this] { queueController_->clearQueue(); });
  panelButtons->addWidget(queueController_->queueClear_);

  panelButtons->addStretch(1);
  panelLayout->addLayout(panelButtons);

  auto* queueShortcut = new QAction(this);
  queueShortcut->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Q")));
  connect(queueShortcut, &QAction::triggered, this, [this] { queueController_->toggleQueuePanel(); });
  addAction(queueShortcut);

  setCentralWidget(central);

  engine_->setVolume(0.8f);

  // A playlist mora na mesma janela. No Wayland o cliente não posiciona janelas, então
  // "acoplar" só existe como janela única: a lista entra embaixo, a janela cresce para
  // baixo (o canto superior esquerdo é do compositor e não se mexe) e volta ao tamanho
  // compacto ao fechar.
  playlistController_->playlistWindow_->installEventFilter(this);
  playlistController_->playlistWindow_->hide();
  playlistController_->applyPlaylistMode();
}

void MainWindow::buildMenus() {
  auto* fileMenu = menuBar()->addMenu(tr("&Arquivo"));

  auto* openFileAction = new QAction(tr("Abrir arquivo\u2026"), this);
  openFileAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
  connect(openFileAction, &QAction::triggered, this, &MainWindow::openFileDialog);
  fileMenu->addAction(openFileAction);

  fileMenu->addAction(actAddFiles_);
  fileMenu->addAction(actAddFolder_);

  auto* urlAction = new QAction(tr("Abrir URL\u2026"), this);
  urlAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
  connect(urlAction, &QAction::triggered, this, &MainWindow::openLocation);
  fileMenu->addAction(urlAction);

  fileMenu->addSeparator();

  fileMenu->addAction(actOpenPlaylist_);
  fileMenu->addSeparator();
  actLibrary_ = new QAction(tr("Biblioteca\u2026"), this);
  actLibrary_->setShortcut(QKeySequence(QStringLiteral("Alt+L")));
  connect(actLibrary_, &QAction::triggered, this, [this] { libraryController_->openLibrary(); });
  fileMenu->addAction(actLibrary_);
  fileMenu->addAction(actSavePlaylist_);
  fileMenu->addAction(actNewPlaylist_);

  fileMenu->addSeparator();
  auto* quit = new QAction(QStringLiteral("Sair"), this);
  quit->setShortcut(QKeySequence::Quit);
  connect(quit, &QAction::triggered, this, &MainWindow::close);
  fileMenu->addAction(quit);

  auto* playMenu = menuBar()->addMenu(tr("Reprodução"));

  auto* playAction = new QAction(tr("Reproduzir / pausar"), this);
  playAction->setShortcut(Qt::Key_Space);
  connect(playAction, &QAction::triggered, this, &MainWindow::togglePlayPause);
  playMenu->addAction(playAction);

  auto* nextAction = new QAction(tr("Próxima faixa"), this);
  nextAction->setShortcut(Qt::Key_B);
  connect(nextAction, &QAction::triggered, this, &MainWindow::playNext);
  playMenu->addAction(nextAction);

  stopAfterAction_ = new QAction(tr("Parar depois desta faixa"), this);
  stopAfterAction_->setCheckable(true);
  stopAfterAction_->setShortcuts({QKeySequence(QStringLiteral("Shift+R")),
                                  QKeySequence(QStringLiteral("Ctrl+V"))});
  connect(stopAfterAction_, &QAction::toggled, this, [this](bool on) {
    stopAfterCurrent_ = on;
    updateNextUp();
    statusBar()->showMessage(on ? tr("Vou parar no fim desta faixa")
                                : tr("Sigo para a próxima"), 2500);
  });
  playMenu->addAction(stopAfterAction_);

  auto* jumpTimeAction = new QAction(tr("Ir para o tempo…"), this);
  jumpTimeAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+J")));
  connect(jumpTimeAction, &QAction::triggered, this, &MainWindow::jumpToTime);
  playMenu->addAction(jumpTimeAction);

  // Dormir (QoL 24): prazo em minutos; a reprodução termina no fim da faixa que estiver
  // tocando quando o prazo chegar — não corta música no meio.
  auto* sleepMenu = playMenu->addMenu(tr("Dormir"));
  for (int minutes : {15, 30, 45, 60, 90}) {
    auto* action = sleepMenu->addAction(tr("%1 minutos").arg(minutes));
    connect(action, &QAction::triggered, this, [this, minutes] { setSleepTimer(minutes); });
  }
  sleepMenu->addSeparator();
  sleepAction_ = sleepMenu->addAction(tr("Cancelar o dormir"));
  sleepAction_->setEnabled(false);
  connect(sleepAction_, &QAction::triggered, this, [this, sleepMenu] {
    Q_UNUSED(sleepMenu);
    setSleepTimer(0);
  });
  playMenu->addSeparator();

  auto* prevAction = new QAction(tr("Faixa anterior"), this);
  prevAction->setShortcut(Qt::Key_Z);
  connect(prevAction, &QAction::triggered, this, &MainWindow::playPrevious);
  playMenu->addAction(prevAction);

  auto* optionsMenu = menuBar()->addMenu(tr("Opções"));

  auto* shuffleAction = new QAction(tr("Sorteio"), this);
  shuffleAction->setCheckable(true);
  shuffleAction->setShortcut(Qt::Key_S);
  connect(shuffleAction, &QAction::toggled, this, [this](bool on) {
    if (on == shuffle_) return;
    toggleShuffle();
  });
  optionsMenu->addAction(shuffleAction);
  shuffleAction_ = shuffleAction;

  easyMoveAction_ = new QAction(tr("Arrastar de qualquer ponto"), this);
  easyMoveAction_->setCheckable(true);
  easyMoveAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
  connect(easyMoveAction_, &QAction::toggled, this, &MainWindow::applyEasyMove);
  optionsMenu->addAction(easyMoveAction_);

  repeatAction_ = new QAction(tr("Repetir"), this);
  repeatAction_->setCheckable(true);
  repeatAction_->setShortcut(Qt::Key_R);
  connect(repeatAction_, &QAction::toggled, this, [this](bool on) {
    if (on == repeatActive()) return;
    setRepeatMode(on ? 1 : 0);
  });
  optionsMenu->addAction(repeatAction_);

  // Uma tecla, um caminho: o Alt+G é desta ação. Registrar a mesma tecla também na
  // camada de atalhos deixa o Qt ambíguo e a tecla simplesmente não dispara.
  auto* eqAction = new QAction(tr("Equalizador…"), this);
  eqAction->setShortcut(QStringLiteral("Alt+G"));
  connect(eqAction, &QAction::triggered, this, &MainWindow::focusEqualizer);
  optionsMenu->addAction(eqAction);

  auto* appearanceAction = new QAction(tr("Aparência…"), this);
  appearanceAction->setShortcut(QStringLiteral("Ctrl+,"));
  connect(appearanceAction, &QAction::triggered, this, &MainWindow::openThemeDialog);
  optionsMenu->addAction(appearanceAction);

  // A avaliação rápida mede BPM e tom sem tocar nada: é o que enche o banco para a Rádio
  // local e o Humor terem em que se apoiar. Fica em Opções porque é manutenção, não tocar.
  auto* analysisAction = new QAction(tr("Avaliar BPM e tom da biblioteca…"), this);
  connect(analysisAction, &QAction::triggered, this, &MainWindow::openBatchAnalysis);
  optionsMenu->addAction(analysisAction);

  // A lista responde "por que esta faixa não tem BPM?": agrupa pelo motivo que a avaliação
  // gravou e oferece devolver todas à fila. O número do rótulo sai do banco a cada abertura.
  auto* unmeasuredAction = new QAction(tr("Faixas não medidas…"), this);
  connect(unmeasuredAction, &QAction::triggered, this, &MainWindow::openUnmeasured);
  optionsMenu->addAction(unmeasuredAction);

  // F5 — o dataset é manual de propósito: quem exporta escolhe o arquivo, quem importa escolhe
  // o que aceitar. Nada de rede obrigatória para o app funcionar.
  optionsMenu->addSeparator();
  auto* exportAnalyses = new QAction(tr("Exportar análises…"), this);
  connect(exportAnalyses, &QAction::triggered, this, &MainWindow::exportSharedAnalyses);
  optionsMenu->addAction(exportAnalyses);
  auto* importAnalyses = new QAction(tr("Importar análises…"), this);
  connect(importAnalyses, &QAction::triggered, this, &MainWindow::importSharedAnalyses);
  optionsMenu->addAction(importAnalyses);
  // O desfazer fica logo abaixo do importar: é o par natural, e cada importação guarda o
  // estado anterior das faixas que tocou (D-163).
  auto* undoAnalyses = new QAction(tr("Desfazer importação de análises…"), this);
  connect(undoAnalyses, &QAction::triggered, this, &MainWindow::undoSharedAnalyses);
  optionsMenu->addAction(undoAnalyses);

  auto* rgMenu = optionsMenu->addMenu(QStringLiteral("ReplayGain"));
  auto* rgGroup = new QActionGroup(this);
  rgGroup->setExclusive(true);
  const std::pair<const char*, int> modes[] = {
      {"Desligado", 0}, {"Por faixa", 1}, {"Por álbum", 2}};
  for (const auto& [label, mode] : modes) {
    auto* action = new QAction(QString::fromUtf8(label), this);
    action->setCheckable(true);
    action->setChecked(mode == replayGainMode_);
    rgGroup->addAction(action);
    connect(action, &QAction::triggered, this, [this, mode] { setReplayGainMode(mode); });
    rgMenu->addAction(action);
  }

  auto* prefsAction = new QAction(tr("Preferências…"), this);
  prefsAction->setShortcut(QStringLiteral("Ctrl+P"));
  connect(prefsAction, &QAction::triggered, this, &MainWindow::openPreferences);
  optionsMenu->addAction(prefsAction);

  auto* stopAction = new QAction(QStringLiteral("Parar"), this);
  stopAction->setShortcut(Qt::Key_V);
  connect(stopAction, &QAction::triggered, this, [this] { engine_->stop(); refresh(); });
  playMenu->addAction(stopAction);

  // Marcadores: o recurso novo desta rodada. O ponto salvo é o tempo atual da faixa
  // tocando; a lista também aceita faixas da playlist (que entram no início).
  auto* bookmarksMenu = menuBar()->addMenu(tr("&Marcadores"));
  auto* addBookmarkAction = new QAction(tr("Adicionar faixa atual como marcador"), this);
  addBookmarkAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+B")));
  connect(addBookmarkAction, &QAction::triggered, this, &MainWindow::addBookmark);
  bookmarksMenu->addAction(addBookmarkAction);
  auto* editBookmarksAction = new QAction(tr("Editar marcadores…"), this);
  editBookmarksAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+I")));
  connect(editBookmarksAction, &QAction::triggered, this, &MainWindow::openBookmarks);
  bookmarksMenu->addAction(editBookmarksAction);

  // Tags: a porta de entrada do autotag. Fica no topo, ao lado de Opções, porque é ramo de
  // trabalho — e não um botão no rodapé, que convida o iniciante a clicar sem saber o que faz.
  auto* tagsMenu = menuBar()->addMenu(tr("&Tags"));
  auto* tagsHere = new QAction(tr("Buscar tags nesta faixa…"), this);
  connect(tagsHere, &QAction::triggered, this, [this] {
    const auto track = engine_->track();
    if (track.path.empty()) {
      statusBar()->showMessage(tr("Nenhuma faixa tocando para buscar tags."));
      return;
    }
    openFileInfoFor(QString::fromStdString(track.path));
  });
  tagsMenu->addAction(tagsHere);

  auto* tagsBatch = new QAction(tr("Buscar tags em lote…"), this);
  connect(tagsBatch, &QAction::triggered, this, [this] {
    if (cache_ == nullptr) return;
    QStringList paths;
    for (const auto& path : playlistController_->playlist_->items()) paths.append(QString::fromStdString(path));
    if (paths.isEmpty()) {
      statusBar()->showMessage(tr("A playlist está vazia — nada para buscar em lote."));
      return;
    }
    wamp::ui::BatchTagDialog dialog(cache_.get(), paths, this);
    dialog.exec();
    libraryController_->refreshLibrary();
  });
  tagsMenu->addAction(tagsBatch);

  auto* tagsResume = new QAction(tr("Continuar revisão…"), this);
  connect(tagsResume, &QAction::triggered, this, [this] {
    if (cache_ == nullptr) return;
    wamp::ui::BatchReviewDialog dialog(cache_.get(), this);
    dialog.exec();
    libraryController_->refreshLibrary();
  });
  tagsMenu->addAction(tagsResume);
  tagsMenu->addSeparator();

  auto* tagsUndo = new QAction(tr("Desfazer último lote"), this);
  connect(tagsUndo, &QAction::triggered, this, [this] {
    if (cache_ == nullptr) return;
    wamp::ui::BatchReviewDialog::undoLastBatch(cache_.get(), this);
  });
  tagsMenu->addAction(tagsUndo);

  // O item de retomar só aparece quando há revisão pendente: botão que não faz nada confunde.
  connect(tagsMenu, &QMenu::aboutToShow, this, [this, tagsResume, tagsUndo] {
    if (cache_ == nullptr) {
      tagsResume->setEnabled(false);
      return;
    }
    const int pending = cache_->reviewCount();
    tagsResume->setText(pending > 0 ? tr("Continuar revisão (%1)…").arg(pending)
                                    : tr("Continuar revisão…"));
    tagsResume->setEnabled(pending > 0);
    tagsUndo->setEnabled(true);
  });

  // Ajuda: o desenho do original (F1, opinião, Sobre), sem o "Register Pro" que não
  // existe aqui. Os textos moram em help/ajuda-<idioma>.md.
  auto* helpMenu = menuBar()->addMenu(tr("&Ajuda"));
  auto* helpAction = new QAction(tr("Ajuda do Amplia"), this);
  helpAction->setShortcut(QKeySequence::HelpContents);
  connect(helpAction, &QAction::triggered, this, &MainWindow::openHelp);
  helpMenu->addAction(helpAction);
  helpMenu->addSeparator();
  checkUpdatesAction_ = new QAction(tr("Verificar atualizações…"), this);
  connect(checkUpdatesAction_, &QAction::triggered, this, &MainWindow::openUpdateDialog);
  helpMenu->addAction(checkUpdatesAction_);
  installUpdateAction_ = new QAction(this);
  installUpdateAction_->setVisible(false);
  connect(installUpdateAction_, &QAction::triggered, this, &MainWindow::installPendingUpdate);
  helpMenu->addAction(installUpdateAction_);
  helpMenu->addSeparator();
  auto* feedbackAction = new QAction(tr("Enviar opinião"), this);
  connect(feedbackAction, &QAction::triggered, this, &MainWindow::openFeedback);
  helpMenu->addAction(feedbackAction);
  helpMenu->addSeparator();
  auto* aboutAction = new QAction(tr("Sobre o Amplia…"), this);
  connect(aboutAction, &QAction::triggered, this, &MainWindow::openAbout);
  helpMenu->addAction(aboutAction);
}

void MainWindow::wireShortcuts() {
  // Teclas clássicas do Winamp, além do espaço: X toca, C pausa.
  // (O Jump to File é a tecla "," — vive no menu Playlist, porque `QKeySequence(",")`
  //  trata a vírgula como separador de acorde e a sequência sairia vazia.)

  auto* playKey = new QAction(this);
  playKey->setShortcut(Qt::Key_X);
  connect(playKey, &QAction::triggered, this, [this] {
    if (engine_->state() != wamp::PlaybackState::Playing) startPlayback();
    refresh();
  });
  addAction(playKey);

  auto* pauseKey = new QAction(this);
  pauseKey->setShortcut(Qt::Key_C);
  connect(pauseKey, &QAction::triggered, this, [this] {
    if (engine_->state() == wamp::PlaybackState::Playing) engine_->pause();
    refresh();
  });
  addAction(pauseKey);

  // Saltos percentuais do Winamp: 1..9 vão a 10%..90% e 0 vai ao fim da faixa. Ficam
  // como atalhos de janela; campos de texto continuam recebendo os dígitos.
  const Qt::Key percentKeys[] = {Qt::Key_1, Qt::Key_2, Qt::Key_3, Qt::Key_4, Qt::Key_5,
                                 Qt::Key_6, Qt::Key_7, Qt::Key_8, Qt::Key_9, Qt::Key_0};
  for (int i = 0; i < 10; ++i) {
    const int percent = (i + 1) * 10;
    auto* percentKey = new QAction(this);
    percentKey->setShortcut(QKeySequence(percentKeys[i]));
    percentKey->setShortcutContext(Qt::WindowShortcut);
    connect(percentKey, &QAction::triggered, this, [this, percent] { jumpToPercent(percent); });
    addAction(percentKey);
  }
}

void MainWindow::openFileDialog() {
  playlistController_->playlistDirty_ = true;
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Abrir arquivo de áudio"), QString(),
      QStringLiteral("Áudio (*.mp3 *.flac *.ogg *.opus *.wav *.m4a *.aac *.wma *.ape);;"
                     "Todos os arquivos (*)"));
  if (!path.isEmpty()) openPath(path);
}

void MainWindow::addFilesDialog() {
  const QStringList paths = QFileDialog::getOpenFileNames(
      this, tr("Adicionar à playlist"), QString(),
      QStringLiteral("Áudio (*.mp3 *.flac *.ogg *.opus *.wav *.m4a *.aac *.wma *.ape);;"
                     "Todos os arquivos (*)"));
  if (!paths.isEmpty()) playlistController_->addPaths(paths);
}

bool MainWindow::appendPlaylistFile(const QString& path, std::string* error) {
  std::vector<std::string> entries;
  if (!wamp::loadPlaylistFile(path.toStdString(), &entries, error)) return false;
  const std::vector<std::string> missing = missesFor(entries);
  playlistController_->playlist_->addAll(entries);
  playlistController_->playlistDirty_ = true;
  metadataTotal_ += missing.size();
  scanner_->enqueueAll(missing);
  updateMetadataStatus();
  playlistController_->rebuildPlaylist();
  startReading();
  return true;
}

void MainWindow::warnUnsupportedPath(const QString& path) {
  const QFileInfo info(path);
  auto* box = new QMessageBox(this);
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->setIcon(QMessageBox::Information);
  box->setWindowTitle(tr("Arquivo não suportado"));
  // O nome do arquivo é dado, não marcação: QMessageBox interpreta HTML por padrão.
  box->setTextFormat(Qt::PlainText);
  box->setText(tr("“%1” não é um formato suportado.").arg(info.fileName()));
  box->setInformativeText(
      tr("O Amplia toca: %1.").arg(wamp::ui::audioExtensions().join(tr(", "))));

  QPushButton* open = box->addButton(tr("Abrir no player do sistema"),
                                     QMessageBox::ActionRole);
  box->addButton(QCoreApplication::translate("MainWindow", "Entendido"),
                 QMessageBox::AcceptRole);
  connect(box, &QMessageBox::buttonClicked, this, [open, path](QAbstractButton* clicked) {
    if (clicked == open) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
  });
  box->open();
}

void MainWindow::openFile(const QString& path) {
  if (!isPlaylistFile(path) && !isAudioFile(path) &&
      !wamp::probeAudioOnly(path.toStdString())) {
    // Extensão fora da lista: pode ser áudio num contêiner exótico (.mka, .m4b) — o
    // FFmpeg decide. Vídeo e o resto caem na mensagem, em vez de "falha ao abrir".
    warnUnsupportedPath(path);
    return;
  }
  if (!isPlaylistFile(path)) {
    openPath(path);
    return;
  }
  std::string error;
  if (!appendPlaylistFile(path, &error)) {
    showError(QString::fromStdString(error));
    return;
  }
  playlistController_->setPlaylistVisible(true);
  // Abrir uma lista pela linha de comando toca a primeira faixa, como abrir um arquivo.
  if (!playlistController_->playlist_->hasCurrent() && !playlistController_->playlist_->empty()) {
    playlistController_->playlist_->setCurrent(0);
    openPath(QString::fromStdString(playlistController_->playlist_->at(0)), true);
  }
}

void MainWindow::addFiles(const QStringList& paths) { playlistController_->addPaths(paths); }

bool MainWindow::openPath(const QString& path, bool autoplay, bool addToPlaylist) {
  refresh();
  // "Missing file" do original: só descobrimos ao tocar. Não abre, marca e devolve false
  // para quem chamou pular adiante.
  if (!QFileInfo::exists(path)) {
    setMissing(path.toStdString(), true);
    showError(tr("Arquivo não encontrado: ") + QFileInfo(path).fileName());
    return false;
  }
  if (!engine_->load(path.toStdString())) {
    showError(QString::fromStdString(engine_->lastError()));
    return false;
  }
  applyReplayGain(engine_->track());
  if (autoplay) {
    engine_->play();
    armPlaycount(path.toStdString());
  }

  const std::string native = path.toStdString();
  std::size_t index = wamp::Playlist::kNone;
  for (std::size_t i = 0; i < playlistController_->playlist_->size(); ++i) {
    if (playlistController_->playlist_->at(i) == native) {
      index = i;
      break;
    }
  }
  const bool onPlaylist = index != wamp::Playlist::kNone;
  if (!onPlaylist && addToPlaylist) {
    index = playlistController_->playlist_->add(native);
    playlistController_->playlist_->setCurrent(index);
    if (shuffle_) playlistController_->playlist_->noteShufflePlay(index);
  } else if (onPlaylist) {
    playlistController_->playlist_->setCurrent(index);
    if (shuffle_) playlistController_->playlist_->noteShufflePlay(index);
  } else {
    // Fora da playlist: nenhuma linha fica marcada — quem manda aqui é a fila.
    playlistController_->playlist_->setCurrent(wamp::Playlist::kNone);
  }
  wamp::TrackInfo cached;
  if (!cachedInfo(native, &cached)) scanner_->enqueue(native);
  playlistController_->rebuildPlaylist();

  const wamp::TrackInfo track = engine_->track();
  if (!track.path.empty()) {
    // A faixa que toca já tem tags do decoder: semeia o cache para a linha aparecer
    // completa na hora, sem esperar a fila.
    metadata_[track.path] = track;
    setMissing(track.path, false);
    if (cache_) cache_->store(track);
    updateArtwork(track);
    QListWidgetItem* row = (index != wamp::Playlist::kNone)
                               ? playlistController_->list_->item(static_cast<int>(index))
                               : nullptr;
    if (row != nullptr) {
      row->setText(rowLabel(track.path, true));
      row->setData(kDurationRole, durationText(track.path));
      row->setToolTip(QString::fromStdString(track.path));
    }
    if (autoplay) {
      beginScrobble(track);
    } else {
      // Carregada em pausa: a sessão de scrobble só começa quando o play vier.
      scrobbleTrack_ = track;
      scrobbleStartUnix_ = 0;
      scrobblePlayedMs_ = 0;
      scrobbleLastPos_ = 0;
      scrobbleSent_ = false;
      scrobbleAnnounced_ = false;
    }
  }
  // A prévia da Rádio local parte da faixa tocando: se a Biblioteca está nesse nó, ela
  // acompanha a troca de faixa.
  if (libraryController_->library_ != nullptr && libraryController_->library_->stationActive()) libraryController_->refreshLibrary();
  updateNextUp();
  refresh();
  return true;
}

void MainWindow::openJumpToFile() {
  if (QApplication::activeModalWidget() != nullptr) return;  // não rouba foco de diálogo

  if (jumpDialog_ != nullptr) {
    jumpDialog_->raise();
    jumpDialog_->activateWindow();
    return;
  }
  if (playlistController_->playlist_->empty()) {
    statusBar()->showMessage(tr("A playlist está vazia"), 3000);
    return;
  }

  QVector<wamp::ui::JumpEntry> entries;
  entries.reserve(static_cast<int>(playlistController_->playlist_->size()));
  for (const std::string& path : playlistController_->playlist_->items()) {
    wamp::ui::JumpEntry entry;
    entry.path = QString::fromStdString(path);
    const auto it = metadata_.find(path);
    if (it != metadata_.end()) {
      entry.title = QString::fromStdString(it->second.title);
      entry.artist = QString::fromStdString(it->second.artist);
      entry.album = QString::fromStdString(it->second.album);
    }
    if (entry.title.isEmpty()) entry.title = baseName(path);
    entries.push_back(entry);
  }

  jumpDialog_ = new wamp::ui::JumpDialog(std::move(entries), this);
  jumpDialog_->setPlayingPath(QString::fromStdString(engine_->track().path));
  jumpDialog_->setAttribute(Qt::WA_DeleteOnClose);
  connect(jumpDialog_, &wamp::ui::JumpDialog::playRequested, this, &MainWindow::jumpPlay);
  connect(jumpDialog_, &wamp::ui::JumpDialog::queueRequested, this, &MainWindow::jumpQueue);
  connect(jumpDialog_, &QObject::destroyed, this, [this] { jumpDialog_ = nullptr; });
  jumpDialog_->show();
  jumpDialog_->activateWindow();
}

void MainWindow::jumpPlay(const QString& path) {
  const std::string native = path.toStdString();
  for (std::size_t i = 0; i < playlistController_->playlist_->size(); ++i) {
    if (playlistController_->playlist_->at(i) != native) continue;
    playIndex(i);
    return;
  }
}

void MainWindow::jumpQueue(const QString& path) {
  const std::string native = path.toStdString();
  for (std::size_t i = 0; i < playlistController_->playlist_->size(); ++i) {
    if (playlistController_->playlist_->at(i) != native) continue;
    queueController_->enqueuePaths({path}, 0);
    updateNextUp();
    statusBar()->showMessage(tr("Enfileirada: %1").arg(baseName(native)), 3000);
    return;
  }
}

void MainWindow::openLocation() {
  bool ok = false;
  const QString url = QInputDialog::getText(this, tr("Abrir URL"),
                                            tr("Endereço da rádio ou do arquivo:"),
                                            QLineEdit::Normal, QString(), &ok);
  if (!ok) return;
  const QString trimmed = url.trimmed();
  if (trimmed.isEmpty()) return;
  const QString scheme = QUrl(trimmed).scheme().toLower();
  const QStringList allowed = {QStringLiteral("http"), QStringLiteral("https"),
                               QStringLiteral("mms"), QStringLiteral("mmsh"),
                               QStringLiteral("rtsp"), QStringLiteral("rtmp")};
  if (!allowed.contains(scheme)) {
    QMessageBox::information(this, tr("Abrir URL"),
                             tr("Endereço não suportado. Use http, https, mms ou rtsp."));
    return;
  }
  // Rede não passa pela varredura de pastas nem pela fila de metadados: o FFmpeg
  // abre o stream direto, e sondar URL a cada item atrasaria a lista.
  const std::string path = trimmed.toStdString();
  playlistController_->playlist_->add(path);
  playlistController_->playlistDirty_ = true;
  const std::size_t index = playlistController_->playlist_->size() - 1;
  playlistController_->playlist_->setCurrent(index);
  playlistController_->rebuildPlaylist();
  openPath(trimmed);
  statusBar()->showMessage(tr("Abrindo %1").arg(trimmed), 4000);
}

void MainWindow::focusPlaylist() {
  playlistController_->setPlaylistVisible(true);
}

void MainWindow::focusEqualizer() {
  openEqualizer();
}

void MainWindow::cycleWindows() {
  QList<QWidget*> windows;
  windows << this;
  if (!playlistController_->playlistIntegrated() && playlistController_->playlistWindow_ != nullptr && playlistController_->playlistWindow_->isVisible()) {
    windows << playlistController_->playlistWindow_;
  }
  if (eqDialog_ != nullptr && eqDialog_->isVisible()) windows << eqDialog_.get();
  if (windows.size() < 2) return;
  QWidget* active = QApplication::activeWindow();
  const int index = windows.indexOf(active);
  QWidget* next = windows[(index + 1) % windows.size()];
  next->raise();
  next->activateWindow();
}

void MainWindow::showPlaylist(bool visible) {
  playlistController_->playlistAutoShown_ = true;  // escolha explícita: o auto-mostrar não mexe mais
  playlistController_->setPlaylistVisible(visible);
}

void MainWindow::showError(const QString& message) {
  if (display_ != nullptr) {
    display_->setTrackText(tr("Erro: ") + message);
    display_->setToolTip(message);
  }
  statusBar()->showMessage(message, 6000);
}
