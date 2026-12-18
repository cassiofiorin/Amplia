#include "main_window_common.h"

using namespace wamp::ui::detail;

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut) {
    QWidget* area = nullptr;
    if (playlistController_->list_ != nullptr &&
        (watched == playlistController_->list_ || watched == playlistController_->list_->viewport())) {
      area = playlistController_->list_;
    } else if (queueController_->queueList_ != nullptr &&
               (watched == queueController_->queueList_ ||
                watched == queueController_->queueList_->viewport())) {
      area = queueController_->queueList_;
    } else if (queueController_->queueCurrent_ != nullptr &&
               (watched == queueController_->queueCurrent_ ||
                watched == queueController_->queueCurrent_->viewport())) {
      area = queueController_->queueCurrent_;
    }
    if (auto* view = qobject_cast<QListWidget*>(area)) view->viewport()->update();
  }
  if (queueController_->queueList_ != nullptr &&
      (watched == queueController_->queueList_ ||
       watched == queueController_->queueList_->viewport()) &&
      event->type() == QEvent::KeyPress) {
    auto* key = static_cast<QKeyEvent*>(event);
    if ((key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace) &&
        queueController_->queueList_->currentRow() >= 0) {
      queueController_->rejectQueuedItem(static_cast<std::size_t>(queueController_->queueList_->currentRow()));
      return true;
    }
  }
  if (queueController_->queueList_ != nullptr &&
      (watched == queueController_->queueList_ ||
       watched == queueController_->queueList_->viewport()) &&
      event->type() == QEvent::ShortcutOverride) {
    auto* key = static_cast<QKeyEvent*>(event);
    switch (key->key()) {
      case Qt::Key_Up:
      case Qt::Key_Down:
      case Qt::Key_PageUp:
      case Qt::Key_PageDown:
      case Qt::Key_Home:
      case Qt::Key_End:
        key->accept();
        return true;
      default:
        break;
    }
  }
  // A linha da faixa atual é representação: aceita Alt+3 (atalho da janela), mas não pode
  // deixar setas/Page/Home/End virarem volume ou seek, nem Delete apagar algo por engano.
  if (queueController_->queueCurrent_ != nullptr &&
      (watched == queueController_->queueCurrent_ ||
       watched == queueController_->queueCurrent_->viewport())) {
    if (event->type() == QEvent::MouseButtonPress &&
        static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
      queueController_->queueCurrent_->setFocus(Qt::MouseFocusReason);
    }
    if (event->type() == QEvent::KeyPress) {
      auto* key = static_cast<QKeyEvent*>(event);
      if (key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace) {
        key->accept();
        return true;
      }
    }
    if (event->type() == QEvent::ShortcutOverride) {
      auto* key = static_cast<QKeyEvent*>(event);
      switch (key->key()) {
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
        case Qt::Key_Home:
        case Qt::Key_End:
          key->accept();
          return true;
        default:
          break;
      }
    }
  }
  // Arrastar de qualquer ponto: o painel do display e o fundo da janela iniciam o
  // movimento do sistema. Botões, sliders e a lista ficam de fora para não roubar o clique.
  if (easyMove_ && event->type() == QEvent::MouseButtonPress && QApplication::activeModalWidget() == nullptr) {
    auto* press = static_cast<QMouseEvent*>(event);
    const bool onDisplay = (display_ != nullptr && watched == display_);
    const bool onBackground = (watched == centralWidget());
    if (press->button() == Qt::LeftButton && (onDisplay || onBackground)) {
      if (windowHandle() != nullptr) windowHandle()->startSystemMove();
    }
  }

  // Fechar a janela da playlist (X) só esconde; o botão PL acompanha.
  const bool playlistMoved = playlistController_->playlistWindow_ != nullptr && watched == playlistController_->playlistWindow_;
  const bool libraryMoved = libraryController_->library_ != nullptr && watched == libraryController_->library_.get();
  if ((playlistMoved || libraryMoved) &&
      (event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
    scheduleSettingsSave();
  }
  if (playlistController_->playlistWindow_ != nullptr && watched == playlistController_->playlistWindow_ &&
      event->type() == QEvent::Close) {
    playlistButton_->setChecked(false);
    saveSettings();
  }
  if (playlistController_->list_ != nullptr && watched == playlistController_->list_->viewport() &&
      event->type() == QEvent::MouseButtonPress) {
    auto* mouse = static_cast<QMouseEvent*>(event);
    const bool alt = mouse->modifiers() & Qt::AltModifier;
    if (mouse->button() == Qt::LeftButton && alt) {
      QListWidgetItem* item = playlistController_->list_->itemAt(mouse->position().toPoint());
      if (item != nullptr) {
        // Alt+clique esquerdo enfileira (de novo, tira da fila), como no JTFE do Winamp.
        // Chegou a remover a faixa por um dia, e remover sem aviso ao lado de enfileirar é
        // um risco alto demais para um modificador: quem remove é `Delete` ou o menu (D-166).
        queueController_->toggleQueue(playlistController_->list_->row(item));
        return true;
      }
    }
    if (mouse->button() == Qt::RightButton) {
      QListWidgetItem* item = playlistController_->list_->itemAt(mouse->position().toPoint());
      if (item != nullptr) {
        playlistController_->list_->setCurrentItem(item);
        showListMenu(mouse->globalPosition().toPoint());
        return true;
      }
    }
  }

  // Arrastar arquivos sobre a **fila**: enfileira (origem 1 = biblioteca), sem tocar.
  if (queueController_->queueList_ != nullptr && watched == queueController_->queueList_->viewport() &&
      event->type() == QEvent::MouseButtonPress) {
    auto* mouse = static_cast<QMouseEvent*>(event);
    // Alt+clique numa linha da fila tira a faixa da fila (o gesto simétrico do Alt+clique
    // na playlist, que enfileira). Sem modificador, o clique só seleciona.
    if (mouse->button() == Qt::LeftButton && (mouse->modifiers() & Qt::AltModifier)) {
      QListWidgetItem* item = queueController_->queueList_->itemAt(mouse->position().toPoint());
      if (item != nullptr) {
        queueController_->rejectQueuedItem(static_cast<std::size_t>(queueController_->queueList_->row(item)));
        return true;
      }
    }
  }
  if (queueController_->queueList_ != nullptr && watched == queueController_->queueList_->viewport()) {
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
      auto* drag = static_cast<QDragMoveEvent*>(event);
      if (drag->mimeData()->hasUrls()) {
        // Soltar aqui enfileira; mover linhas dentro da fila reordena.
        drag->setDropAction(drag->mimeData()->hasFormat(kMimeQueueRows) ? Qt::MoveAction
                                                                        : Qt::CopyAction);
        drag->accept();
        return true;
      }
    } else if (event->type() == QEvent::Drop) {
      auto* drop = static_cast<QDropEvent*>(event);
      const QModelIndex index = queueController_->queueList_->indexAt(drop->position().toPoint());
      const int at = index.isValid() ? index.row() : static_cast<int>(queueController_->pathQueue_.size());
      if (drop->mimeData()->hasFormat(kMimeQueueRows)) {
        drop->setDropAction(Qt::MoveAction);
        drop->accept();
        queueController_->moveQueueRows(decodeRows(drop->mimeData()->data(kMimeQueueRows)), at);
        // A view ainda mexe nas linhas ao fim do arrasto; repovoar depois dela deixa a
        // fila coerente com o vetor na hora, sem esperar o próximo evento.
        QTimer::singleShot(0, this, [this] { queueController_->refreshQueuePanel(); });
        return true;
      }
      QStringList paths;
      int rejected = 0;
      const QList<QUrl> urls = drop->mimeData()->urls();
      for (const QUrl& url : urls) {
        const QString local = url.toLocalFile();
        if (local.isEmpty()) {
          ++rejected;
        } else {
          paths << local;
        }
      }
      if (!paths.isEmpty()) {
        // "playlist" mantém a origem PLAYLIST; o resto entra como BIBLIOTECA.
        const QString source = QString::fromUtf8(drop->mimeData()->data(kMimeSource));
        const int origin = source == QLatin1String("playlist") ? 0 : 1;
        drop->setDropAction(Qt::CopyAction);
        drop->accept();
        queueController_->enqueuePathsAt(paths, origin, at);
        warnAboutNetworkDrop(this, urls, rejected);
        return true;
      }
      if (!urls.isEmpty()) {
        warnAboutNetworkDrop(this, urls, rejected);
        return true;
      }
    }
  }

  // Arrastar arquivos sobre a lista: a viewport engoliria o drop (o view do Qt aceita
  // drags para arrumar itens), então o alvo é tratado aqui e cai no mesmo caminho da janela.
  if (playlistController_->list_ != nullptr && watched == playlistController_->list_->viewport()) {
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
      auto* drag = static_cast<QDragMoveEvent*>(event);
      if (drag->mimeData()->hasUrls()) {
        const bool own = drag->mimeData()->hasFormat(kMimePlaylistRows);
        // Linhas da própria playlist: reordena. De fora: acrescenta/copia.
        drag->setDropAction(own ? Qt::MoveAction : Qt::CopyAction);
        drag->accept();
        return true;
      }
    } else if (event->type() == QEvent::Drop) {
      auto* drop = static_cast<QDropEvent*>(event);
      const QModelIndex index = playlistController_->list_->indexAt(drop->position().toPoint());
      const int at = index.isValid() ? index.row() : static_cast<int>(playlistController_->list_->count());
      if (drop->mimeData()->hasFormat(kMimePlaylistRows)) {
        drop->setDropAction(Qt::MoveAction);
        drop->accept();
        playlistController_->movePlaylistRows(decodeRows(drop->mimeData()->data(kMimePlaylistRows)), at);
        QTimer::singleShot(0, this, [this] {
          playlistController_->rebuildPlaylist();
          updateNextUp();
        });
        return true;
      }
      if (drop->mimeData()->hasFormat(kMimeQueueRows)) {
        // Da fila para a playlist: as faixas entram onde foram soltas e saem da fila.
        const QList<int> rows = decodeRows(drop->mimeData()->data(kMimeQueueRows));
        QStringList paths;
        for (int row : rows) {
          if (row >= 0 && static_cast<std::size_t>(row) < queueController_->pathQueue_.size()) {
            paths << QString::fromStdString(queueController_->pathQueue_[static_cast<std::size_t>(row)].path);
          }
        }
        if (!paths.isEmpty()) {
          drop->setDropAction(Qt::MoveAction);
          drop->accept();
          for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
            if (*it >= 0 && static_cast<std::size_t>(*it) < queueController_->pathQueue_.size()) {
              queueController_->pathQueue_.erase(queueController_->pathQueue_.begin() + *it);
            }
          }
          queueController_->refreshQueuePanel();
          playlistController_->insertDroppedAt(paths, at);
          return true;
        }
      }
      QStringList paths;
      int rejected = 0;
      const QList<QUrl> urls = drop->mimeData()->urls();
      for (const QUrl& url : urls) {
        const QString local = url.toLocalFile();
        if (local.isEmpty()) {
          ++rejected;
        } else {
          paths << local;
        }
      }
      if (!paths.isEmpty()) {
        drop->setDropAction(Qt::CopyAction);
        drop->accept();
        playlistController_->insertDroppedAt(paths, at);
        warnAboutNetworkDrop(this, urls, rejected);
        return true;
      }
      if (!urls.isEmpty()) {
        warnAboutNetworkDrop(this, urls, rejected);
        return true;
      }
    }
  }
  // Teclas que pertencem à lista quando ela tem o foco: aceitar o ShortcutOverride faz o
  // Qt entregar o evento ao widget em vez de disparar o atalho da janela (setas = volume,
  // Ctrl+A = sempre no topo). Sem isso, no modo integrado as setas mexiam no volume em vez
  // de rolar a lista.
  if (playlistController_->list_ != nullptr &&
      (watched == playlistController_->list_ ||
       watched == playlistController_->list_->viewport()) &&
      event->type() == QEvent::ShortcutOverride) {
    auto* key = static_cast<QKeyEvent*>(event);
    const bool ctrl = key->modifiers().testFlag(Qt::ControlModifier);
    switch (key->key()) {
      case Qt::Key_Up:
      case Qt::Key_Down:
      case Qt::Key_PageUp:
      case Qt::Key_PageDown:
      case Qt::Key_Home:
      case Qt::Key_End:
      case Qt::Key_Space:
        key->accept();
        return true;
      case Qt::Key_A:
        if (ctrl) {
          key->accept();
          return true;
        }
        break;
      default:
        break;
    }
  }
  if (playlistController_->list_ != nullptr &&
      (watched == playlistController_->list_ ||
       watched == playlistController_->list_->viewport()) &&
      event->type() == QEvent::KeyPress) {
    auto* key = static_cast<QKeyEvent*>(event);
    if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
      const int row = playlistController_->list_->currentRow();
      if (row >= 0) {
        playIndex(static_cast<std::size_t>(row));
        return true;
      }
    }
    if (key->key() == Qt::Key_Delete) {
      playlistController_->removeSelected();
      return true;
    }
    if (key->key() == Qt::Key_Space) {
      if (playlistController_->playlist_->hasCurrent()) {
        const int row = static_cast<int>(playlistController_->playlist_->currentIndex());
        if (QListWidgetItem* item = playlistController_->list_->item(row)) playlistController_->list_->scrollToItem(item);
      }
      return true;
    }
    if (key->key() == Qt::Key_A && key->modifiers().testFlag(Qt::ControlModifier)) {
      playlistController_->list_->selectAll();
      return true;
    }
    if (key->modifiers().testFlag(Qt::AltModifier) &&
        !key->modifiers().testFlag(Qt::ControlModifier) &&
        !key->modifiers().testFlag(Qt::ShiftModifier)) {
      if (key->key() == Qt::Key_Up) {
        playlistController_->moveSelectedRows(-1);
        return true;
      }
      if (key->key() == Qt::Key_Down) {
        playlistController_->moveSelectedRows(1);
        return true;
      }
    }
  }
  return QMainWindow::eventFilter(watched, event);
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Delete && event->modifiers() == Qt::NoModifier) {
    // Delete só deleta com foco real na playlist ou na fila. Sem área focada, mostra
    // uma vez o aviso — e nunca atrapalha um campo de texto (que consome a tecla).
    QWidget* focus = QApplication::focusWidget();
    const auto inArea = [&](QListWidget* list) {
      return list != nullptr && (focus == list || focus == list->viewport());
    };
    const bool areaFocused = inArea(playlistController_->list_) || inArea(queueController_->queueList_);
    const bool editing = focus != nullptr &&
                         (qobject_cast<QLineEdit*>(focus) != nullptr ||
                          qobject_cast<QTextEdit*>(focus) != nullptr ||
                          qobject_cast<QPlainTextEdit*>(focus) != nullptr ||
                          qobject_cast<QAbstractSpinBox*>(focus) != nullptr);
    if (!areaFocused && !editing && isActiveWindow()) {
      if (!deleteHintDismissed_) showDeleteHint();
      event->accept();
      return;
    }
  }
  QMainWindow::keyPressEvent(event);
}

void MainWindow::showDeleteHint() {
  QMessageBox box(this);
  box.setWindowTitle(QStringLiteral("Amplia"));
  box.setIcon(QMessageBox::Information);
  box.setText(tr("Você tentou deletar algo? Clique na fila ou na playlist e pressione Delete novamente."));
  auto* dontShow = new QCheckBox(tr("Não mostrar novamente"), &box);
  box.setCheckBox(dontShow);
  box.setStandardButtons(QMessageBox::Ok);
  box.setDefaultButton(QMessageBox::Ok);
  box.exec();
  if (dontShow->isChecked()) {
    deleteHintDismissed_ = true;
    saveSettings();
  }
}

void MainWindow::schedulePendingPlaylistOpen() {
  // O showEvent pode acontecer antes de loadSettings() (a janela é mapeada durante a
  // construção, dependendo do ambiente), então o agendamento é idempotente e chamado dos
  // dois lados. Sem isso, abrir com a playlist ligada não abria a playlist.
  if (!playlistController_->pendingPlaylistVisible_ || playlistController_->playlistShowScheduled_) return;
  playlistController_->playlistShowScheduled_ = true;
  // O atraso existe para o KWin receber o xdg_toplevel.set_parent da janela externa, que
  // só é enviado quando a principal já foi mapeada. Com a playlist integrada não há janela
  // nenhuma para subordinar (e em X11 o pedido de parentesco não depende do mapeamento).
  const int defaultDelay = (playlistController_->playlistIntegrated() || windowPositionSupported()) ? 0 : 200;
  const int delay = AMPLIA_TEST_HOOK("AMPLIA_PLAYLIST_DELAY_MS")
                        ? qEnvironmentVariableIntValue("AMPLIA_PLAYLIST_DELAY_MS")
                        : defaultDelay;
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("janelas: abrindo playlist com atraso de %d ms (modo=%s)", delay,
          qPrintable(playlistController_->playlistMode_));
  }
  QTimer::singleShot(delay, this, [this] {
    playlistController_->pendingPlaylistVisible_ = false;
    playlistController_->setPlaylistVisible(true);
  });
}

void MainWindow::showEvent(QShowEvent* event) {
  QMainWindow::showEvent(event);
#if defined(Q_OS_WIN)
  applyFramelessResizeFrame(reinterpret_cast<HWND>(winId()));
  if (taskbar_ != nullptr) {
    auto attach = [this] {
      if (taskbar_ != nullptr) {
        taskbar_->attach(this, tr("Faixa anterior"), tr("Reproduzir"), tr("Pausar"),
                         tr("Próxima faixa"));
      }
    };
    attach();
    // O botão da taskbar pode nascer um pouco depois do Show; tenta de novo no próximo
    // ciclo da fila de eventos e depois de um instante.
    QTimer::singleShot(0, this, attach);
    QTimer::singleShot(300, this, attach);
  }
#endif
  schedulePendingPlaylistOpen();
}

void MainWindow::moveEvent(QMoveEvent* event) {
  QMainWindow::moveEvent(event);
  // Só faz sentido quando o backend deixa posicionar (XWayland/X11).
  if (windowPositionSupported()) scheduleSettingsSave();
}

bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#if defined(Q_OS_WIN)
  // Janela frameless não tem moldura: quem redimensiona é esta faixa, devolvendo o
  // hit-test nativo (o arrasto continua no Qt, via startSystemMove da TitleBar).
  if (eventType == QByteArrayLiteral("windows_generic_MSG") && message != nullptr) {
    MSG* msg = static_cast<MSG*>(message);
    if (taskbar_ != nullptr && msg->message != 0 &&
        msg->message == wamp::ui::taskbarButtonCreatedMessage()) {
      // O Explorer só cria o botão depois do primeiro Show (e o recria ao voltar
      // da bandeja ou reiniciar). ThumbBarAddButtons antes disso retorna S_OK sem
      // efeito; é aqui que os botões entram de fato.
      taskbar_->attach(this, tr("Faixa anterior"), tr("Reproduzir"), tr("Pausar"),
                       tr("Próxima faixa"), true);
      *result = 0;
      return true;
    }
    if (msg->message == WM_COMMAND && taskbar_ != nullptr) {
      const int button = taskbar_->clickedButton(static_cast<unsigned int>(msg->wParam));
      if (button != 0) {
        if (button == wamp::ui::WindowsTaskbar::Previous) {
          playPrevious();
        } else if (button == wamp::ui::WindowsTaskbar::PlayPause) {
          togglePlayPause();
        } else {
          playNext();
        }
        *result = 0;
        return true;
      }
    }
    if (msg->message == WM_NCCALCSIZE) {
      // Com WS_THICKFRAME, o DefWindowProc reservaria uma borda não-cliente. A janela
      // continua sem moldura; maximizada, porém, o retângulo externo é estendido pelo
      // Windows e essa borda precisa ser descontada para o conteúdo não sair da tela.
      wamp::ui::adjustFramelessMaximizedClient(reinterpret_cast<void*>(msg->hwnd),
                                               static_cast<unsigned int>(msg->wParam),
                                               reinterpret_cast<void*>(msg->lParam));
      *result = 0;
      return true;
    }
    if (msg->message == WM_NCACTIVATE) {
      *result = 1;
      return true;
    }
    if (msg->message == WM_NCPAINT) {
      *result = 0;
      return true;
    }
    if (msg->message == WM_NCHITTEST && !isMaximized() && !isFullScreen()) {
      RECT frame;
      POINT cursor{};
      if (GetWindowRect(reinterpret_cast<HWND>(winId()), &frame) != 0 &&
          GetCursorPos(&cursor) != 0) {
        const int x = cursor.x;
        const int y = cursor.y;
        // A faixa acompanha a escala de DPI: 6 px lógicos viram 6 * dpr px nativos.
        const int edge = static_cast<int>(std::lround(6.0 * devicePixelRatioF()));
        const bool left = x < frame.left + edge;
        const bool right = x >= frame.right - edge;
        const bool top = y < frame.top + edge;
        const bool bottom = y >= frame.bottom - edge;
        int hit = 0;
        if (top && left) hit = HTTOPLEFT;
        else if (top && right) hit = HTTOPRIGHT;
        else if (bottom && left) hit = HTBOTTOMLEFT;
        else if (bottom && right) hit = HTBOTTOMRIGHT;
        else if (left) hit = HTLEFT;
        else if (right) hit = HTRIGHT;
        else if (top) hit = HTTOP;
        else if (bottom) hit = HTBOTTOM;
        if (hit != 0) {
          *result = hit;
          return true;
        }
      }
    }
  }
#endif
  return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
  QMainWindow::resizeEvent(event);
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("resize: %dx%d -> %dx%d (aberta=%d modo=%s min=%d)",
          event->oldSize().width(), event->oldSize().height(), event->size().width(),
          event->size().height(), playlistController_->playlistOpen_ ? 1 : 0, qPrintable(playlistController_->playlistMode_),
          minimumHeight());
  }
  // Sem a playlist não existe quem absorva altura: esticar a janela deixaria um vão morto
  // embaixo do transporte. A altura é a do bloco compacto (o mesmo critério do Winamp,
  // cuja janela principal não é redimensionável).
  if (!playlistController_->playlistOpen_ && playlistController_->playlistIntegrated() && std::abs(height() - compactHeight_) > 1) {
    if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) qInfo("clamp: volta ao compacto");
    resize(width(), compactHeight_);
    return;
  }
  // Lista integrada e aberta: o piso é o DOBRO do compacto. Um pedido de resize vindo de
  // fora do layout (compositor, troca de dono do painel) não pode espremer display e
  // transporte — reasserção aqui, porque `setMinimumHeight` sozinho não segura o pedido.
  if (playlistController_->playlistOpen_ && playlistController_->playlistIntegrated()) {
    const int floorHeight = compactHeight_ * 2;
    if (height() < floorHeight) {
      const int target = std::max(floorHeight, compactHeight_ + playlistController_->integratedHeight_);
      if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
        qInfo("piso: %d < %d, voltando para %d", height(), floorHeight, target);
      }
      resize(width(), target);
      return;
    }
    // Esticou de propósito: lembra a altura para a próxima sessão.
    if (height() > compactHeight_ + playlistController_->integratedHeight_) {
      playlistController_->integratedHeight_ = std::clamp(height() - compactHeight_, 160, 900);
    }
  }
}

void MainWindow::closeEvent(QCloseEvent* event) {
  geomLog(QStringLiteral("close: plataforma=%1 banda=%2 saindo=%3")
              .arg(QGuiApplication::platformName())
              .arg(closeToTray_ ? 1 : 0)
              .arg(quitting_ ? 1 : 0));
  // Fechar escondendo para a bandeja não interrompe nada — a indexação segue lá.
  const bool hidingToTray =
      closeToTray_ && !quitting_ && tray_ != nullptr && tray_->isVisible();
  if (!hidingToTray && !installingUpdate_ && scanner_ != nullptr &&
      scanner_->pending() > 0) {
    qInfo("amplia: close com %zu faixa(s) na fila — perguntando", scanner_->pending());

    // Diálogo próprio em vez de QMessageBox: ele fixa o layout no tamanho do texto e
    // corta rótulos longos como "Fechar mesmo assim" (o mínimo é ignorado no showEvent).
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Ainda lendo metadados"));
    dialog.setMinimumWidth(460);
    auto* layout = new QVBoxLayout(&dialog);
    auto* title = new QLabel(tr("Ainda faltam %1 de %2 faixas.")
                                 .arg(static_cast<qulonglong>(scanner_->pending()))
                                 .arg(static_cast<qulonglong>(metadataTotal_)),
                             &dialog);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    auto* hint = new QLabel(tr("A indexação continua na próxima vez que o Amplia abrir — "
                               "os pendentes já estão guardados no banco."),
                            &dialog);
    hint->setWordWrap(true);
    layout->addWidget(title);
    layout->addWidget(hint);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    auto* keep = new QPushButton(tr("Continuar lendo"), &dialog);
    auto* leave = new QPushButton(tr("Fechar mesmo assim"), &dialog);
    keep->setDefault(true);
    buttons->addWidget(keep);
    buttons->addWidget(leave);
    layout->addLayout(buttons);

    connect(keep, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(leave, &QPushButton::clicked, &dialog, &QDialog::accept);

    if (AMPLIA_TEST_HOOK("AMPLIA_GRAB_GUARD")) {
      // Depuração: fotografa o próprio diálogo e responde "continuar" (a sessão de teste
      // não tem como clicar).
      dialog.show();
      QCoreApplication::processEvents();
      dialog.grab().save(qEnvironmentVariable("AMPLIA_GRAB_GUARD"));
      dialog.hide();
      event->ignore();
      return;
    }
    if (dialog.exec() != QDialog::Accepted) {
      event->ignore();
      return;
    }
  }

  closing_ = true;
  // Anota antes de fechar: saveSettings() roda depois e a auxiliar já estaria invisível.
  playlistController_->playlistOpenAtExit_ = playlistController_->playlistOpen_;
  if (playlistController_->playlistWindow_ != nullptr && !playlistController_->playlistIntegrated()) playlistController_->playlistWindow_->close();
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_CLOSE")) {
    qInfo("close: closeToTray=%d quitting=%d tray=%d visivel=%d", closeToTray_ ? 1 : 0,
          quitting_ ? 1 : 0, tray_ != nullptr ? 1 : 0, isVisible() ? 1 : 0);
  }
  // Fechar com o agente ligado só esconde a janela: a música continua e o ícone
  // da bandeja é o caminho de volta. "Sair" no menu da bandeja desliga `quitting_`.
  if (closeToTray_ && !quitting_ && tray_ != nullptr && tray_->isVisible()) {
    // Esconder não é fechar, mas é a hora em que o usuário "terminou" a janela: grava o
    // estado agora. Sem isso, quem usa a bandeja nunca salvava a posição/tamanho das
    // janelas (só o "Sair" salvava) e a posição parecia não funcionar.
    saveSettings();
    hide();
    event->ignore();
    closing_ = false;
    if (!trayNoticeShown_) {
      trayNoticeShown_ = true;
      tray_->showMessage(QStringLiteral("Amplia"),
                         tr("Continuo tocando aqui. Clique no ícone para voltar."),
                         QSystemTrayIcon::Information, 4000);
    }
    return;
  }
  if (cache_) cache_->flush();
  saveSettings();

  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_CLOSE")) qInfo("close: indo para o base");
  QMainWindow::closeEvent(event);
  // Com o ícone da bandeja no ar, o Qt deixa de encerrar sozinho ao fechar a última
  // janela (o item SNI segura o processo). Sair é explícito: agenda o encerramento
  // para depois do evento de fechamento.
  if (event->isAccepted() && (quitting_ || !closeToTray_)) {
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
  }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
  if (event->mimeData()->hasUrls()) {
    event->acceptProposedAction();
  }
}

void MainWindow::dragMoveEvent(QDragMoveEvent* event) {
  if (!event->mimeData()->hasUrls()) return;
  const bool own = event->mimeData()->hasFormat(kMimePlaylistRows) ||
                   event->mimeData()->hasFormat(kMimeQueueRows);
  event->setDropAction(own ? Qt::MoveAction : Qt::CopyAction);
  event->accept();
}

void MainWindow::handleDroppedPaths(const QStringList& paths) {
  if (paths.isEmpty()) return;
  playlistController_->addPaths(paths);  // arrastar organiza a lista; não começa a tocar sozinho
}

void MainWindow::dropEvent(QDropEvent* event) {
  const QList<QUrl> urls = event->mimeData()->urls();
  if (urls.isEmpty()) return;

  QStringList paths;
  int rejected = 0;
  for (const QUrl& url : urls) {
    const QString local = url.toLocalFile();
    if (!local.isEmpty()) {
      paths << local;
    } else {
      ++rejected;
    }
  }
  if (paths.isEmpty()) {
    warnAboutNetworkDrop(this, urls, rejected);
    return;
  }

  event->acceptProposedAction();
  handleDroppedPaths(paths);
  warnAboutNetworkDrop(this, urls, rejected);
}
