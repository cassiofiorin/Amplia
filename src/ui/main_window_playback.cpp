#include "main_window_common.h"

using namespace wamp::ui::detail;

namespace {

wamp::ScrobbleEvent makeScrobbleEvent(const wamp::TrackInfo& track, std::int64_t startedAt,
                                      std::int64_t playedMs) {
  wamp::ScrobbleEvent event;
  event.artist = track.artist;
  event.title = track.title;
  event.album = track.album;
  event.albumArtist = track.albumArtist;
  event.path = track.path;
  event.durationMs = track.durationMs;
  event.startedAt = startedAt;
  event.playedMs = playedMs;
  return event;
}

}  // namespace

bool MainWindow::metadataReady() {
  if (scanner_ && scanner_->pending() > 0) {
    statusBar()->showMessage(
        tr("Aguarde a leitura das tags terminar para ordenar"), 5000);
    return false;
  }
  return true;
}

void MainWindow::playIndex(std::size_t index) {
  const std::size_t total = playlistController_->playlist_->size();
  if (index >= total) return;
  libraryController_->recordSkipIfEarly(index);
  // Pula as que não existem: no máximo uma volta na lista, para não girar para sempre.
  for (std::size_t tentativa = 0; tentativa < total; ++tentativa) {
    const std::size_t atual = (index + tentativa) % total;
    playlistController_->playlist_->setCurrent(atual);
    if (openPath(QString::fromStdString(playlistController_->playlist_->at(atual)))) {
      playlistController_->list_->setCurrentRow(static_cast<int>(atual));
      return;
    }
  }
  statusBar()->showMessage(tr("Nenhuma faixa desta lista pôde ser aberta"), 6000);
}

void MainWindow::playNext() {
  // A fila toca antes da playlist — e vale mesmo sem faixa atual (playlist vazia).
  while (!queueController_->pathQueue_.empty()) {
    const QString next = QString::fromStdString(queueController_->pathQueue_.front().path);
    queueController_->pathQueue_.erase(queueController_->pathQueue_.begin());
    queueController_->refreshQueuePanel();
    libraryController_->maybeReplenishStation();
    if (openPath(next, true, false)) return;
    // Arquivo ausente: tenta a próxima da fila antes de cair na playlist.
  }
  if (!shuffle_ && playlistController_->playlist_->hasCurrent() && playlistController_->playlist_->isLast(playlistController_->playlist_->currentIndex())) {
    statusBar()->showMessage(tr("Fim da playlist"), 3000);
    return;
  }
  playIndex(nextTrackIndex());
}

void MainWindow::updateNextUp() {
  nextUpPath_.clear();
  nextUpFromQueue_ = false;

  // "Parar depois desta": sem prefetch, o fim chega pelo onEnded e paramos ali.
  if (stopAfterCurrent_) {
    engine_->setNextTrack(std::string());
    return;
  }

  // Repetindo uma faixa só, não há próxima: sem prefetch, o fim chega pelo onEnded.
  if (repeatMode_ == 2) {
    engine_->setNextTrack(std::string());
    return;
  }

  // A fila vem antes da playlist, e não depende de existir faixa atual: com a
  // playlist vazia (ou parada) a próxima ainda é a primeira da fila.
  if (!queueController_->pathQueue_.empty()) {
    nextUpPath_ = queueController_->pathQueue_.front().path;
    nextUpFromQueue_ = true;
    engine_->setNextTrack(nextUpPath_);
    return;
  }

  if (playlistController_->playlist_->empty() || !playlistController_->playlist_->hasCurrent()) {
    engine_->setNextTrack(std::string());
    return;
  }

  const std::size_t index = nextTrackIndex();
  if (index != wamp::Playlist::kNone && index < playlistController_->playlist_->size()) {
    nextUpPath_ = playlistController_->playlist_->at(index);
    engine_->setNextTrack(nextUpPath_);
  } else {
    engine_->setNextTrack(std::string());
  }
}

void MainWindow::applyGaplessTrackChange(const QString& path) {
  const std::string native = path.toStdString();
  if (nextUpFromQueue_ && !queueController_->pathQueue_.empty() && queueController_->pathQueue_.front().path == native) {
    queueController_->pathQueue_.erase(queueController_->pathQueue_.begin());
    queueController_->refreshQueuePanel();
    libraryController_->maybeReplenishStation();
  }

  std::size_t index = wamp::Playlist::kNone;
  for (std::size_t i = 0; i < playlistController_->playlist_->size(); ++i) {
    if (playlistController_->playlist_->at(i) == native) {
      index = i;
      break;
    }
  }
  if (index == wamp::Playlist::kNone) {
    // Faixa que não é da playlist (fila, rádio, arquivo avulso) emendada pelo gapless: não
    // entra na lista. Era o último furo do D-160 — a estação engordava a playlist sem que
    // ninguém a ouvisse pela lista (visto em 11/12: "AURORA - All Is Soft Inside" no fim).
    playlistController_->playlist_->setCurrent(wamp::Playlist::kNone);
    playlistController_->rebuildPlaylist();
    playlistController_->list_->clearSelection();
  } else {
    playlistController_->playlist_->setCurrent(index);
    playlistController_->rebuildPlaylist();
    playlistController_->list_->scrollToItem(playlistController_->list_->item(static_cast<int>(index)));
  }

  const wamp::TrackInfo track = engine_->track();
  if (!track.path.empty()) {
    metadata_[track.path] = track;
    setMissing(track.path, false);
    if (cache_) cache_->store(track);
    updateArtwork(track);
    beginScrobble(track);
    // A emenda pelo gapless não passa por openPath(); sem armar aqui, a faixa fica fora
    // das estatísticas e do histórico recente que a rádio usa para escolher.
    armPlaycount(track.path);
  }
  scanner_->enqueue(native);
  updateNextUp();
  applyReplayGain(engine_->track());
  refresh();
}

std::size_t MainWindow::nextTrackIndex() {
  if (playlistController_->playlist_->empty()) return wamp::Playlist::kNone;
  // Sem sorteio e sem repetição, a última faixa é o fim: `nextIndex()` daria a volta.
  if (!shuffle_ && repeatMode_ == 0 && playlistController_->playlist_->isLast(playlistController_->playlist_->currentIndex())) {
    return wamp::Playlist::kNone;
  }
  if (shuffle_) return playlistController_->playlist_->shuffledNextIndex(shuffleLevel_);
  return playlistController_->playlist_->nextIndex();
}

void MainWindow::toggleTimeMode() {
  remaining_ = !remaining_;
  if (display_ != nullptr) display_->setShowRemaining(remaining_);
  saveSettings();
}

void MainWindow::setPlaylistFontSize(int px) {
  playlistController_->playlistFontPx_ = std::clamp(px, 9, 22);
  if (playlistController_->list_ == nullptr) return;
  QFont font = playlistController_->list_->font();
  font.setFamily(QStringLiteral("monospace"));
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(playlistController_->playlistFontPx_);
  playlistController_->list_->setFont(font);
  if (playlistController_->delegate_ != nullptr) playlistController_->rebuildPlaylist();
}

void MainWindow::jumpTracks(int delta) {
  if (playlistController_->playlist_ == nullptr || playlistController_->playlist_->empty()) return;
  const int size = static_cast<int>(playlistController_->playlist_->size());
  int current = playlistController_->playlist_->hasCurrent() ? static_cast<int>(playlistController_->playlist_->currentIndex()) : -1;
  int target = std::clamp(current + delta, 0, size - 1);
  playIndex(static_cast<std::size_t>(target));
}

void MainWindow::toggleMute() {
  const int current = volumeSlider_ != nullptr ? volumeSlider_->value() : 0;
  const int target = current == 0 ? std::max(1, lastVolume_) : 0;
  if (volumeSlider_ != nullptr) volumeSlider_->setValue(target);
  engine_->setVolume(static_cast<float>(target) / 100.0f);
  statusBar()->showMessage(target == 0 ? QStringLiteral("Silenciado")
                                       : tr("Volume %1%").arg(target),
                           2000);
  saveSettings();
}

void MainWindow::toggleShuffle() {
  shuffle_ = !shuffle_;
  if (shuffle_) playlistController_->playlist_->resetShuffle();
  updateNextUp();
  shuffleButton_->setChecked(shuffle_);
  if (shuffleAction_ != nullptr && shuffleAction_->isChecked() != shuffle_) {
    QSignalBlocker block(shuffleAction_);
    shuffleAction_->setChecked(shuffle_);
  }
  statusBar()->showMessage(
      shuffle_ ? tr("Sorteio ligado (%1%)").arg(qRound(shuffleLevel_ * 100))
               : tr("Sorteio desligado"),
      3000);
  saveSettings();
}

void MainWindow::toggleRepeat() { setRepeatMode((repeatMode_ + 1) % 3); }

void MainWindow::setRepeatMode(int mode) {
  repeatMode_ = std::clamp(mode, 0, 2);
  if (repeatAction_ != nullptr && repeatAction_->isChecked() != repeatActive()) {
    QSignalBlocker block(repeatAction_);
    repeatAction_->setChecked(repeatActive());
  }
  if (repeatButton_ != nullptr) {
    repeatButton_->setChecked(repeatActive());
    const bool one = repeatMode_ == 2;
    repeatButton_->setGlyph([one](QPainter& painter, const QRectF& box, const QColor& color) {
      wamp::ui::paintRepeat(painter, box, color, one);
    });
    repeatButton_->setToolTip(repeatMode_ == 2   ? tr("Repetir a faixa (R)")
                              : repeatMode_ == 1 ? tr("Repetir a lista (R)")
                                                 : tr("Repetição desligada (R)"));
  }
  updateNextUp();
  updateTray();
  statusBar()->showMessage(repeatMode_ == 2   ? tr("Repetindo a faixa")
                           : repeatMode_ == 1 ? tr("Repetindo a lista")
                                              : tr("Repetição desligada"),
                           3000);
  saveSettings();
  refresh();
}

void MainWindow::setReplayGainMode(int mode) {
  replayGainMode_ = std::clamp(mode, 0, 2);
  applyReplayGain(engine_->track());
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("replaygain/mode"), replayGainMode_);
  QString modeName;
  switch (replayGainMode_) {
    case 1: modeName = tr("por faixa"); break;
    case 2: modeName = tr("por álbum"); break;
    default: modeName = tr("desligado"); break;
  }
  statusBar()->showMessage(tr("ReplayGain: %1").arg(modeName), 4000);
}

void MainWindow::applyReplayGain(const wamp::TrackInfo& track) {
  if (replayGainMode_ == 0 || track.path.empty()) {
    engine_->setReplayGainFactor(1.0);
    return;
  }

  wamp::TagFormat format;
  std::string error;
  if (!wamp::TagEditor::read(track.path, nullptr, &format, nullptr, &error)) {
    engine_->setReplayGainFactor(1.0);
    return;
  }

  // Álbum usa os campos de álbum; se a faixa só tiver os de faixa, ela cai neles.
  const bool album = replayGainMode_ == 2;
  std::string gain = album ? format.replayGainAlbum : format.replayGainTrack;
  std::string peak = album ? format.replayGainAlbumPeak : format.replayGainTrackPeak;
  if (gain.empty() && album) {
    gain = format.replayGainTrack;
    peak = format.replayGainTrackPeak;
  }
  const double factor = wamp::replayGainFactor(gain, peak);
  engine_->setReplayGainFactor(factor);
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_RG")) {
    qInfo("rg: modo=%d ganho=(%s) pico=(%s) fator=%.4f", replayGainMode_, gain.c_str(), peak.c_str(),
          factor);
  }
}

void MainWindow::playPrevious() {
  if (playlistController_->playlist_->empty()) return;
  if (engine_->positionMs() > 3000) {
    engine_->seek(0);
    return;
  }
  if (shuffle_) {
    // Com sorteio ligado, "anterior" anda no que você ouviu, não na ordem da lista — que é
    // justamente o que o sorteio embaralhou.
    const std::size_t previous = playlistController_->playlist_->shuffledPreviousIndex();
    if (previous != wamp::Playlist::kNone) {
      playlistController_->playlist_->dropLastShufflePlay();
      playIndex(previous);
      return;
    }
  }
  playIndex(playlistController_->playlist_->previousIndex());
}

void MainWindow::setSleepTimer(int minutes) {
  if (minutes <= 0) {
    sleepStopPending_ = false;
    sleepDeadline_ = QDateTime();
    if (sleepTimer_ != nullptr) sleepTimer_->stop();
    if (sleepTick_ != nullptr) sleepTick_->stop();
    if (sleepAction_ != nullptr) sleepAction_->setEnabled(false);
    statusBar()->showMessage(tr("Dormir cancelado"), 2500);
    return;
  }

  sleepDeadline_ = QDateTime::currentDateTime().addSecs(minutes * 60);
  sleepStopPending_ = false;
  if (sleepTimer_ == nullptr) {
    sleepTimer_ = new QTimer(this);
    sleepTimer_->setSingleShot(true);
    connect(sleepTimer_, &QTimer::timeout, this, &MainWindow::sleepDeadlineReached);
  }
  if (sleepTick_ == nullptr) {
    sleepTick_ = new QTimer(this);
    sleepTick_->setInterval(30000);
    connect(sleepTick_, &QTimer::timeout, this, &MainWindow::refreshSleepLabel);
  }
  sleepTimer_->start(static_cast<int>(minutes) * 60 * 1000);
  sleepTick_->start();
  if (sleepAction_ != nullptr) sleepAction_->setEnabled(true);
  statusBar()->showMessage(
      tr("Dormindo em %1 minuto(s): a reprodução para no fim da faixa de então").arg(minutes),
      4000);
  refreshSleepLabel();
}

void MainWindow::sleepDeadlineReached() {
  // O prazo venceu: a faixa atual termina normalmente e a próxima não começa.
  if (engine_->state() != wamp::PlaybackState::Playing) {
    setSleepTimer(0);
    return;
  }
  sleepStopPending_ = true;
  if (sleepTick_ != nullptr) sleepTick_->stop();
  statusBar()->showMessage(tr("Dormir: paro no fim desta faixa"), 4000);
}

void MainWindow::refreshSleepLabel() {
  if (!sleepDeadline_.isValid() || sleepAction_ == nullptr) return;
  const qint64 seconds = QDateTime::currentDateTime().secsTo(sleepDeadline_);
  if (seconds <= 0) {
    sleepAction_->setText(tr("Dormir: paro no fim desta faixa"));
    return;
  }
  const int minutesLeft = static_cast<int>((seconds + 59) / 60);
  sleepAction_->setText(tr("Dormir: faltam %1 minuto(s)").arg(minutesLeft));
}

void MainWindow::onTrackEnded() {
  if (sleepStopPending_) {
    sleepStopPending_ = false;
    setSleepTimer(0);
    statusBar()->showMessage(tr("Parado pelo dormir"), 4000);
    return;
  }
  if (stopAfterCurrent_) {
    stopAfterCurrent_ = false;
    if (stopAfterAction_ != nullptr) stopAfterAction_->setChecked(false);
    updateNextUp();
    statusBar()->showMessage(tr("Parado no fim da faixa"), 3000);
    return;
  }
  finishScrobble();
  // Fila própria primeiro: quando ela esvazia, a reprodução volta à playlist (decisão
  // tomada com o usuário — "seguir para a playlist carregada").
  if (!queueController_->pathQueue_.empty()) {
    const std::string next = queueController_->pathQueue_.front().path;
    queueController_->pathQueue_.erase(queueController_->pathQueue_.begin());
    nextUpFromQueue_ = false;
    queueController_->refreshQueuePanel();
    libraryController_->maybeReplenishStation();
    if (openPath(QString::fromStdString(next), true, false)) return;
  }
  if (playlistController_->playlist_->empty()) return;
  if (repeatMode_ == 2) {
    // Repetir a faixa: recomeça a mesma, mantendo a sessão de scrobble nova.
    const wamp::TrackInfo track = engine_->track();
    if (!track.path.empty()) {
      openPath(QString::fromStdString(track.path));
      return;
    }
  }
  // O engine só avisa fim quando não havia próxima faixa: o gapless já teria
  // emendado a seguinte sem parar o áudio.
  if (!nextUpPath_.empty()) {
    const QString next = QString::fromStdString(nextUpPath_);
    // A origem é lida antes do reset: é ela que diz se a faixa pode entrar na playlist.
    const bool fromQueue = nextUpFromQueue_;
    if (fromQueue) {
      if (!queueController_->pathQueue_.empty()) queueController_->pathQueue_.erase(queueController_->pathQueue_.begin());
      nextUpFromQueue_ = false;
      queueController_->refreshQueuePanel();
      libraryController_->maybeReplenishStation();
    }
    if (!openPath(next, true, !fromQueue)) {
      // Faixa da fila/nova não abriu (arquivo ausente): segue adiante pela lista.
      playIndex(nextTrackIndex());
    }
    return;
  }
  statusBar()->showMessage(tr("Fim da playlist"), 3000);
}

void MainWindow::beginScrobble(const wamp::TrackInfo& track) {
  finishScrobble();  // fecha a sessão anterior, se houver
  scrobbleTrack_ = track;
  scrobbleStartUnix_ = QDateTime::currentSecsSinceEpoch();
  scrobblePlayedMs_ = 0;
  scrobbleLastPos_ = 0;
  scrobbleSent_ = false;
  scrobbleAnnounced_ = false;
}

void MainWindow::finishScrobble() {
  if (!scrobbler_ || scrobbleTrack_.path.empty() || scrobbleSent_) return;
  const wamp::ScrobbleEvent event =
      makeScrobbleEvent(scrobbleTrack_, scrobbleStartUnix_, scrobblePlayedMs_);
  if (wamp::qualifiesForScrobble(event.durationMs, event.playedMs)) {
    scrobbler_->scrobble(event);
    scrobbleSent_ = true;
  }
}

void MainWindow::onPlaybackTick() {
  if (!scrobbler_) return;
  if (engine_->state() != wamp::PlaybackState::Playing) return;

  // Faixa carregada em pausa (adicionada à playlist) só conta quando começa a tocar.
  if (scrobbleStartUnix_ == 0) {
    const wamp::TrackInfo track = engine_->track();
    if (track.path.empty()) return;
    scrobbleTrack_ = track;
    scrobbleStartUnix_ = QDateTime::currentSecsSinceEpoch();
    scrobblePlayedMs_ = 0;
    scrobbleLastPos_ = engine_->positionMs();
    scrobbleSent_ = false;
    return;
  }
  if (scrobbleTrack_.path.empty()) return;

  const std::int64_t position = engine_->positionMs();
  if (engine_->state() == wamp::PlaybackState::Playing) {
    const std::int64_t delta = position - scrobbleLastPos_;
    // Um salto grande é seek, não reprodução: só o avanço natural conta como tempo tocado.
    if (delta > 0 && delta < 5000) scrobblePlayedMs_ += delta;
  }
  scrobbleLastPos_ = position;

  // "Ouvindo agora" é opção (Preferências ▸ Scrobbling, desligada por padrão): o Last.fm
  // não tem chamada para encerrar o anúncio, então ele fica pendurado no perfil se o
  // player parar. Anunciar só depois de alguns segundos evita anúncio de faixa que nem tocou.
  if (!scrobbleAnnounced_ && scrobbler_->config().announceNowPlaying &&
      scrobblePlayedMs_ >= kNowPlayingDelayMs) {
    scrobbler_->nowPlaying(makeScrobbleEvent(scrobbleTrack_, scrobbleStartUnix_, scrobblePlayedMs_));
    scrobbleAnnounced_ = true;
  }

  if (!scrobbleSent_ && wamp::qualifiesForScrobble(scrobbleTrack_.durationMs, scrobblePlayedMs_)) {
    wamp::ScrobbleEvent event =
        makeScrobbleEvent(scrobbleTrack_, scrobbleStartUnix_, scrobblePlayedMs_);
    scrobbler_->scrobble(event);
    scrobbleSent_ = true;
  }
}

QString MainWindow::rowLabel(const std::string& path, bool current) const {
  QString text;
  if (playlistController_->showPath_) {
    // Caminho completo: é o que se quer quando duas pastas têm o mesmo "01 - Intro".
    text = QString::fromStdString(path);
  } else {
    const auto it = metadata_.find(path);
    if (it != metadata_.end() && (!it->second.artist.empty() || !it->second.title.empty())) {
      text = QString::fromStdString(it->second.displayTitle());
    } else {
      text = baseName(path);
    }
  }
  if (current) text.prepend(tr("\u25b6 "));
  if (missingFiles_.count(path) != 0) text.prepend(QStringLiteral("\u26a0 "));
  return text;
}

QString MainWindow::durationText(const std::string& path) const {
  const auto it = metadata_.find(path);
  if (it == metadata_.end() || it->second.durationMs <= 0) return {};
  return formatTime(it->second.durationMs);
}

void MainWindow::updateMetadataStatus() {
  if (queueLabel_ == nullptr || scanner_ == nullptr) return;
  const std::size_t left = scanner_->pending();
  if (left == 0) {
    metadataTotal_ = 0;
    metadataBatchStartMs_ = 0;
    metadataLastMs_ = 0;
    metadataRate_ = 0.0;
    queueLabel_->hide();
    if (libraryController_->library_) libraryController_->library_->setStatus(QString());
    return;
  }
  // total acumulado das filas somadas; se vier uma fila nova sem a anterior zerar,
  // somamos no enfileiramento (abaixo) em vez de adivinhar aqui.
  if (metadataTotal_ < left) metadataTotal_ = left;
  const std::size_t done = metadataTotal_ - left;

  // ETA pela taxa medida, com média móvel: a rede oscila e a média de tudo deixaria o
  // número preso numa fase lenta. Sem número nos primeiros 25 s — ali a taxa ainda está
  // subindo e qualquer estimativa mente.
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  if (metadataBatchStartMs_ == 0) metadataBatchStartMs_ = now;
  if (metadataLastMs_ > 0) {
    const double dt = static_cast<double>(now - metadataLastMs_) / 1000.0;
    const double instant = dt > 0.0 ? static_cast<double>(done - metadataLastDone_) / dt : 0.0;
    metadataRate_ = metadataRate_ <= 0.0 ? instant : 0.7 * metadataRate_ + 0.3 * instant;
  }
  metadataLastMs_ = now;
  metadataLastDone_ = static_cast<qint64>(done);

  QString eta;
  const qint64 elapsed = now - metadataBatchStartMs_;
  if (elapsed > 25000 && metadataRate_ > 0.2) {
    const qint64 seconds = static_cast<qint64>(static_cast<double>(left) / metadataRate_);
    eta = seconds < 60 ? tr(" — falta menos de 1 min")
                       : tr(" — faltam %1 min").arg(std::max<qint64>(1, seconds / 60));
  }

  // Texto curto: a barra é estreita e o rótulo da versão ocupa a direita. O aviso
  // completo fica no tooltip, para não competir por espaço.
  const QString text =
      tr("Lendo metadados… %1/%2%3 — não feche").arg(done).arg(metadataTotal_).arg(eta);
  // Elide pelo espaço real: sem isso o texto escapa da geometria do rótulo e deixa
  // fragmentos na barra (visto ao lado da versão).
  const int available = queueLabel_->width() > 40 ? queueLabel_->width() - 8 : 320;
  queueLabel_->setText(queueLabel_->fontMetrics().elidedText(text, Qt::ElideRight, available));
  queueLabel_->setToolTip(tr("Lendo as tags de %1 de %2 faixas. Não feche o Amplia durante "
                             "o processamento — a lista ficaria sem metadados.")
                              .arg(done)
                              .arg(metadataTotal_));
  // Sem mensagem passageira por baixo: os rótulos têm fundo transparente e o texto da
  // mensagem aparecia nos vãos, colado na versão.
  statusBar()->clearMessage();
  queueLabel_->show();
  // A Biblioteca não tem fila própria: mostra o mesmo andamento, para o usuário não
  // fechar o app no meio da indexação (o banco ficaria com metade das tags).
  if (libraryController_->library_) libraryController_->library_->setStatus(queueLabel_->text());
}

void MainWindow::armPlaycount(const std::string& path) {
  if (cache_ == nullptr) return;
  if (playcountTimer_ == nullptr) {
    playcountTimer_ = new QTimer(this);
    playcountTimer_->setSingleShot(true);
    connect(playcountTimer_, &QTimer::timeout, this, [this] {
      // Mesma janela do ML original (350 ms): pulou a faixa antes disso, não conta.
      if (playcountPath_.empty()) return;
      if (engine_->state() != wamp::PlaybackState::Playing) return;
      // A contagem vai para o banco e, se a Biblioteca estiver aberta, para a tela: sem
      // isso a coluna "Tocadas" só mudava na próxima reconsulta.
      const std::string played = playcountPath_;
      playcountPath_.clear();
      const int count = cache_->bumpPlaycount(played);
      if (count > 0 && libraryController_->library_) {
        libraryController_->library_->notePlay(QString::fromStdString(played), count);
      }
    });
  }
  playcountPath_ = path;
  playcountTimer_->start(350);
}

void MainWindow::resumePendingScan() {
  if (cache_ == nullptr || scanner_ == nullptr) return;
  std::string error;
  const std::vector<std::string> pending = cache_->scanQueue(&error);
  if (pending.empty()) return;
  metadataTotal_ += pending.size();
  scanner_->enqueueAll(pending);
  updateMetadataStatus();
  qInfo("amplia: retomando indexação de %zu faixa(s)", pending.size());
}

void MainWindow::onMetadata(const std::string& path, const wamp::TrackInfo& info, bool ok) {
  if (ok) {
    metadata_[path] = info;
    if (cache_) cache_->store(info);
    // A tabela da Biblioteca é recarregada no fim do lote (ver abaixo), não a cada faixa:
    // reordenar a tabela a cada tag faria as linhas pularem enquanto o usuário lê.
    if (libraryController_->library_ != nullptr && libraryController_->library_->isVisible() && scanner_ != nullptr &&
        scanner_->pending() == 0) {
      libraryController_->refreshLibrary();
    }
  }

  if (ok && libraryController_->library_ != nullptr && libraryController_->library_->isVisible()) libraryController_->refreshLibrary();

  if (!ok && cache_ != nullptr) cache_->dropFromScanQueue(path);

  const QString qpath = QString::fromStdString(path);
  const bool current =
      playlistController_->playlist_->hasCurrent() && playlistController_->playlist_->at(playlistController_->playlist_->currentIndex()) == path;
  for (int row = 0; row < playlistController_->list_->count(); ++row) {
    QListWidgetItem* item = playlistController_->list_->item(row);
    if (item->data(Qt::UserRole).toString() != qpath) continue;
    if (!ok) continue;  // arquivo ilegível: a linha segue com o nome do arquivo
    item->setText(rowLabel(path, current));
    item->setData(kDurationRole, durationText(path));
  }

  // Fim de lote: confirma tags e a baixa na fila de indexação (inclusive a remoção de
  // arquivo ilegível). Sem isso, um kill no meio perderia o "já li" até o flush periódico.
  if (scanner_->pending() == 0 && cache_ != nullptr) cache_->flush();

  updateMetadataStatus();
  if (scanner_->pending() == 0) {
    statusBar()->showMessage(tr("Metadados da playlist carregados"), 2500);
  }
}

void MainWindow::refreshTags(const QStringList& paths) {
  if (paths.isEmpty() || scanner_ == nullptr) return;
  // Reler é o mesmo caminho da indexação: a leitura grava no banco e o `onMetadata` atualiza
  // a linha da playlist e a tabela da Biblioteca (a janela do Alt+3 não é tocada).
  for (const QString& path : paths) scanner_->enqueue(path.toStdString());
  statusBar()->showMessage(paths.size() == 1
                               ? tr("Relendo as tags da faixa…")
                               : tr("Relendo as tags de %1 faixas…").arg(paths.size()),
                           2500);
}

bool MainWindow::cachedInfo(const std::string& path, wamp::TrackInfo* info) {
  if (!cache_ || info == nullptr) return false;
  if (!cache_->lookup(path, info)) return false;
  metadata_[path] = *info;
  return true;
}

bool MainWindow::cachedInfoFast(const std::string& path, wamp::TrackInfo* info) {
  if (!cache_ || info == nullptr) return false;
  if (!cache_->lookupFast(path, info)) return false;
  metadata_[path] = *info;
  return true;
}

void MainWindow::setMissing(const std::string& path, bool missing) {
  if (missing) {
    if (!missingFiles_.insert(path).second) return;
  } else if (missingFiles_.erase(path) == 0) {
    return;
  }
  const QString qpath = QString::fromStdString(path);
  for (int row = 0; row < playlistController_->list_->count(); ++row) {
    QListWidgetItem* item = playlistController_->list_->item(row);
    if (item->data(Qt::UserRole).toString() != qpath) continue;
    item->setData(kMissingRole, missing);
    const bool current =
        playlistController_->playlist_->hasCurrent() && playlistController_->playlist_->at(playlistController_->playlist_->currentIndex()) == path;
    item->setText(rowLabel(path, current));
    item->setToolTip(missing ? tr("Arquivo não encontrado") : qpath);
  }
}

std::vector<std::string> MainWindow::missesFor(const std::vector<std::string>& paths) {
  std::vector<std::string> missing;
  missing.reserve(paths.size());
  for (const std::string& path : paths) {
    if (metadata_.find(path) != metadata_.end()) continue;
    wamp::TrackInfo cached;
    if (cachedInfo(path, &cached)) continue;
    missing.push_back(path);
  }
  return missing;
}

void MainWindow::startReading() {
  // A fila é mostrada pelo rótulo fixo da barra (com total e aviso), não por mensagem
  // transitória: as duas se sobrepunham e a mensagem era cortada pelo rótulo da versão.
  updateMetadataStatus();
}

void MainWindow::togglePlayPause() {
  if (engine_->state() == wamp::PlaybackState::Playing) {
    engine_->pause();
  } else {
    startPlayback();
  }
  refresh();
}

void MainWindow::startPlayback() {
  if (engine_->state() == wamp::PlaybackState::Idle) {
    engine_->play();
    // Sem faixa carregada no engine (após stop, ou antes do primeiro play), o play
    // precisa escolher uma faixa da fila ou da playlist (item 54 do BACKLOG).
    if (engine_->state() == wamp::PlaybackState::Idle) startPlaybackFromIdle();
  } else {
    engine_->play();
  }
}

void MainWindow::startPlaybackFromIdle() {
  if (!queueController_->pathQueue_.empty()) {
    playNext();
    return;
  }
  wamp::Playlist* playlist = playlistController_->playlist_.get();
  if (playlist == nullptr || playlist->empty()) return;
  std::size_t index = wamp::Playlist::kNone;
  if (playlist->hasCurrent()) {
    index = playlist->currentIndex();
  } else if (shuffle_) {
    index = playlist->shuffledNextIndex(shuffleLevel_);
  } else {
    index = playlist->nextIndex();
  }
  if (index != wamp::Playlist::kNone) playIndex(index);
}

void MainWindow::pruneArtCache() {
  const QString dir = wamp::paths::cacheDir() + QStringLiteral("/art");
  // O nome do arquivo da faixa atual sai do caminho; comparar pelo nome basta porque o
  // nome é o hash do caminho + mtime + origem.
  const QString keep =
      artPath_.empty() ? QString() : QFileInfo(QString::fromStdString(artPath_)).fileName();
  const QDateTime cutoff = QDateTime::currentDateTime().addDays(-30);
  // Fora da thread da interface: são dezenas de arquivos e o áudio não pode esperar.
  std::thread([dir, keep, cutoff] {
    QDir cache(dir);
    if (!cache.exists()) return;
    const QFileInfoList files =
        cache.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Time);
    for (const QFileInfo& info : files) {
      if (!keep.isEmpty() && info.fileName() == keep) continue;
      if (info.lastModified() > cutoff) continue;
      QFile::remove(info.absoluteFilePath());
    }
  }).detach();
}

void MainWindow::updateArtwork(const wamp::TrackInfo& track) {
  artPath_.clear();
  if (track.path.empty()) {
    refreshPanelArt();
    return;
  }

  // O applet do KDE só sabe carregar uma URL, então a capa vira um arquivo no cache,
  // nomeado por caminho + data de modificação + origem: mudou o arquivo ou a fonte da
  // capa, muda o nome e ninguém vê capa velha.
  const QString cacheDir = wamp::paths::cacheDir() + QStringLiteral("/art");
  QDir().mkpath(cacheDir);

  const auto digestFor = [&track](const char* source) {
    const QString key = QString::fromStdString(track.path) + QLatin1Char('|') +
                        QString::number(track.modifiedMs) + QLatin1Char('|') +
                        QString::fromLatin1(source);
    return QString::fromLatin1(
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex());
  };

  // 1) Capa embutida no arquivo (ID3v2 APIC, FLAC picture, MP4 covr).
  std::vector<wamp::TagPicture> pictures;
  std::string error;
  if (wamp::TagEditor::read(track.path, nullptr, nullptr, &pictures, &error) &&
      !pictures.empty() && !pictures.front().data.empty()) {
    const wamp::TagPicture& picture = pictures.front();
    QString suffix = QStringLiteral("jpg");
    if (picture.mime.find("png") != std::string::npos) {
      suffix = QStringLiteral("png");
    } else if (picture.mime.find("webp") != std::string::npos) {
      suffix = QStringLiteral("webp");
    } else if (picture.mime.find("gif") != std::string::npos) {
      suffix = QStringLiteral("gif");
    }
    const QString file = cacheDir + QLatin1Char('/') + digestFor("tag") + QLatin1Char('.') + suffix;
    if (!QFile::exists(file)) {
      QFile out(file);
      if (out.open(QIODevice::WriteOnly)) {
        out.write(picture.data.data(), static_cast<qint64>(picture.data.size()));
        out.close();
      }
    }
    if (QFile::exists(file)) {
      artPath_ = file.toStdString();
      refreshPanelArt();
      return;
    }
  }

  // 2) Sem tag, a capa da pasta: é assim que a maioria das discografias vem do Windows.
  const QString cover = QString::fromStdString(wamp::TagEditor::folderCover(track.path));
  if (cover.isEmpty()) {
    refreshPanelArt();
    return;
  }
  QString suffix = QFileInfo(cover).suffix().toLower();
  if (suffix.isEmpty()) suffix = QStringLiteral("jpg");
  const QString file = cacheDir + QLatin1Char('/') + digestFor("folder") + QLatin1Char('.') + suffix;
  if (!QFile::exists(file)) QFile::copy(cover, file);
  if (QFile::exists(file)) artPath_ = file.toStdString();
  refreshPanelArt();
}

void MainWindow::refreshPanelArt() {
  if (display_ == nullptr) return;
  const wamp::TrackInfo track = engine_->track();
  if (covers_ == nullptr || track.path.empty() || track.album.empty()) {
    display_->setAlbumArt(QPixmap());
    return;
  }
  const QString key = wamp::ui::CoverCache::albumKey(QString::fromStdString(track.artist),
                                                    QString::fromStdString(track.album));
  // Nulo enquanto carrega: o `loaded` volta aqui e põe a imagem no lugar.
  display_->setAlbumArt(covers_->cover(key, QString::fromStdString(track.path), 128));
}

void MainWindow::updateWindowTitle() {
  const wamp::TrackInfo track = engine_->track();
  const wamp::PlaybackState state = engine_->state();
  QString title = QStringLiteral("Amplia");
  // Tocando (ou pausado) mostra a faixa: o painel de tarefas e o applet do KDE usam o
  // título da janela. Parado/ocioso volta ao nome do app.
  if (!track.path.empty() && state != wamp::PlaybackState::Idle) {
    const QString display = QString::fromStdString(track.displayTitle());
    if (!display.isEmpty()) title = tr("%1 — Amplia").arg(display);
  }
  // A barra própria desenha sempre o nome completo; o título da janela é o que a
  // taskbar lê, e no Windows ele rola quando não cabe.
  setProperty("ampliaStaticTitle", title);
  QString shown = title;
#if defined(Q_OS_WIN)
  if ((state == wamp::PlaybackState::Playing || state == wamp::PlaybackState::Paused) &&
      title.size() > 24) {
    if (marqueeBase_ != title) {
      marqueeBase_ = title;
      marqueeOffset_ = 0;
      marqueeTick_ = 0;
    }
    // O refresh roda a cada 200 ms; avança um caractere a cada dois passos (~2,5/s).
    if (++marqueeTick_ >= 2) {
      marqueeTick_ = 0;
      const QString cycle = title + QStringLiteral("     ");
      marqueeOffset_ = (marqueeOffset_ + 1) % cycle.size();
    }
    if (marqueeOffset_ > 0) {
      const QString cycle = title + QStringLiteral("     ");
      shown = cycle.mid(marqueeOffset_) + cycle.left(marqueeOffset_);
    }
  } else {
    marqueeBase_.clear();
    marqueeOffset_ = 0;
    marqueeTick_ = 0;
  }
#endif
#if defined(Q_OS_WIN)
  // A taskbar do Windows dimensiona o botão pelo título nativo. Preenche com U+00A0
  // (que a barra não apara como espaço comum) até o limite padrão do botão, para ele
  // não crescer/encolher quando a faixa muda. O título da barra própria continua sendo
  // `ampliaStaticTitle`, sem o preenchimento.
  const QString taskbarTitle = shown + QString(40, QChar(0x00A0));
  if (windowTitle() != taskbarTitle) setWindowTitle(taskbarTitle);
#else
  if (windowTitle() != shown) setWindowTitle(shown);
#endif
}

void MainWindow::refresh() {
  // A faixa em reprodução é referência em três lugares: playlist, Biblioteca e Ir para a
  // faixa. A marca sai daqui para não depender de cada caminho que troca de faixa.
  const QString playing = QString::fromStdString(engine_->track().path);
  if (libraryController_->library_) libraryController_->library_->setPlayingPath(playing);
  if (jumpDialog_ != nullptr) jumpDialog_->setPlayingPath(playing);
  if (queueController_ != nullptr) queueController_->refreshNowPlaying();
  const wamp::PlaybackState state = engine_->state();
  // Play e pause são botões separados, como na skin clássica; o aceso mostra o estado.
  playButton_->setChecked(state == wamp::PlaybackState::Playing);
  pauseButton_->setChecked(state == wamp::PlaybackState::Paused);
  if (eqButton_ != nullptr && eqButton_->isChecked() != engine_->equalizerEnabled()) {
    // O EQ também liga pelo Alt+G e pela caixa "Habilitar": o botão segue o motor.
    const QSignalBlocker block(eqButton_);
    eqButton_->setChecked(engine_->equalizerEnabled());
  }

  const wamp::TrackInfo track = engine_->track();
  const std::int64_t duration = engine_->durationMs();

  if (display_ != nullptr) {
    display_->setState(state);
    display_->setPositionMs(engine_->positionMs());
    display_->setDurationMs(duration);
    display_->setFormat(track.bitrate, track.sampleRate, track.channels);
    display_->setEqualizerActive(engine_->equalizerEnabled());
    display_->setRepeatMode(repeatMode_);
    display_->setShuffleActive(shuffle_);
    if (!track.path.empty()) {
      // A duração vai junto do nome, como no original: "Artista - Faixa (4:54)".
      const std::string artist = track.artist.empty() ? track.albumArtist : track.artist;
      display_->setTrackInfo(QString::fromStdString(artist),
                             QString::fromStdString(track.title.empty() ? track.displayTitle()
                                                                        : track.title));
      display_->setToolTip(QString::fromStdString(track.path));
    } else {
      display_->setTrackInfo(QString(), QString());
    }
  }

  updateWindowTitle();
  if (taskbar_ != nullptr) taskbar_->setPlaying(state == wamp::PlaybackState::Playing);

  if (mpris_) {
    mpris_->refreshStatus();
    mpris_->refreshMetadata();
  }
  onPlaybackTick();
}
