#include "main_window.h"

#include "wamp/metadata.h"
#include "wamp/media_server.h"
#include "wamp/scrobbler.h"
#include "wamp/equalizer.h"
#include "wamp/playlist_file.h"
#include "wamp/tag_editor.h"

#include "equalizer_dialog.h"
#include "cover_cache.h"
#include "share_file.h"
#include "share_preview_dialog.h"
#include "display_panel.h"
#include "icons.h"
#include "title_bar.h"
#include "window_chrome.h"
#include "windows_taskbar.h"

#include "paths.h"

#include <cmath>

#include <QElapsedTimer>
#include <QPainter>
#include <QProgressDialog>
#include <QTextStream>
#include <QTimer>

#include <cerrno>
#include <memory>
#include <thread>
#include <climits>

#if defined(Q_OS_WIN)
// Borda de redimensionamento da janela frameless (WM_NCHITTEST). NOMINMAX evita que
// min/max virem macro e quebrem o std::min/std::max do resto do arquivo.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "round_button.h"

#include "format_support.h"

#include "about_dialog.h"
#include "help_dialog.h"
#include "updater.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QDialog>
#include <QCollator>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDrag>
#include <QDirIterator>
#include <QApplication>
#include <QCoreApplication>
#include <QDate>
#include <QSaveFile>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QInputDialog>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QMenuBar>
#include <QMetaObject>
#include <QMimeData>
#include <QKeyEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QScreen>
#include <QShortcut>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QPixmap>
#include "test_hooks.h"
#include <QStandardPaths>
#include <QPushButton>
#include <QSlider>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QStringList>
#include <QTextStream>
#include <QTimer>

#include <cerrno>
#include <climits>
#include <QUrl>
#include <QWindow>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace {

// O Wayland não deixa o cliente posicionar janela: o compositor decide. Só tentamos
// salvar/restaurar posição onde isso existe de fato (X11/XWayland).
namespace {

/// Diário de geometria. Vai para um arquivo pequeno no diretório de dados porque o
/// sintoma "abre no centro" depende do ambiente do usuário (compositor, backend, ordem de
/// mapeamento) e não se reproduz aqui. Cap de 64 KB: o arquivo é rotacionado sozinho.
void geomLog(const QString& line) {
  const QString dir = wamp::paths::dataDir();
  if (dir.isEmpty()) return;
  QDir().mkpath(dir);
  QFile file(dir + QStringLiteral("/geometry.log"));
  if (file.size() > 64 * 1024) file.remove();
  if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) return;
  QTextStream out(&file);
  out << QDateTime::currentDateTime().toString(Qt::ISODate) << ' ' << line << '\n';
}

}  // namespace

bool windowPositionSupported() {
  const QString platform = QGuiApplication::platformName();
  return !platform.contains(QLatin1String("wayland"), Qt::CaseInsensitive);
}

/// Um monitor desligado ou uma resolução menor pode deixar o retângulo salvo fora da
/// área visível. Mantém a barra de título e pelo menos 80 px da largura na tela em que
/// a janela aparece; o resto (posição exata, multi-monitor) fica como o usuário deixou.
QRect keepOnScreen(const QRect& rect) {
  if (!rect.isValid()) return rect;
  QScreen* target = nullptr;
  qint64 bestArea = 0;
  for (QScreen* screen : QGuiApplication::screens()) {
    const QRect intersection = screen->availableGeometry().intersected(rect);
    const qint64 area =
        static_cast<qint64>(std::max(0, intersection.width())) * std::max(0, intersection.height());
    if (area > bestArea) {
      bestArea = area;
      target = screen;
    }
  }
  if (target == nullptr) target = QGuiApplication::primaryScreen();
  if (target == nullptr) return rect;
  const QRect available = target->availableGeometry();
  QRect out = rect;
  const int visibleWidth = std::min(80, std::max(1, out.width()));
  if (out.right() < available.left() + visibleWidth) out.moveLeft(available.left());
  if (out.left() > available.right() - visibleWidth + 1) {
    out.moveLeft(available.right() - visibleWidth - out.width() + 2);
  }
  if (out.top() < available.top() || out.top() > available.bottom() - 30) {
    out.moveTop(available.top());
  }
  return out;
}

using wamp::ui::isAudioFile;
using wamp::ui::isPlaylistFile;

/// Pasta vira os arquivos de áudio que estão dentro dela, recursivamente e em ordem
/// natural (CD1, CD2, CD10 — e não CD1, CD10, CD2). Arquivos passados direto ficam na
/// ordem em que vieram, e nada entra duas vezes.
QStringList expandAudioPaths(const QStringList& paths, int* folders, int* ignored) {
  QStringList result;
  QSet<QString> seen;
  QCollator collator;
  collator.setNumericMode(true);
  collator.setCaseSensitivity(Qt::CaseInsensitive);

  for (const QString& path : paths) {
    const QFileInfo info(path);
    if (!info.isDir()) {
      if (seen.contains(path)) continue;
      seen.insert(path);
      result << path;
      continue;
    }

    QStringList found;
    QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
      const QString file = it.next();
      if (isAudioFile(file)) {
        found << file;
      } else if (ignored != nullptr) {
        ++(*ignored);
      }
    }
    std::sort(found.begin(), found.end(), [&collator](const QString& a, const QString& b) {
      return collator.compare(a, b) < 0;
    });
    if (folders != nullptr) ++(*folders);
    for (const QString& file : found) {
      if (seen.contains(file)) continue;
      seen.insert(file);
      result << file;
    }
  }
  return result;
}

}  // namespace

namespace {

// Formatos próprios do arrasto interno. As URLs carregam os caminhos (é o que a playlist
// e os outros programas entendem); a lista de linhas diz *de onde* veio, para o alvo
// saber se está movendo dentro da própria lista ou recebendo de outra.
constexpr char kMimePlaylistRows[] = "application/x-amplia-playlist-rows";
constexpr char kMimeQueueRows[] = "application/x-amplia-queue-rows";
constexpr char kMimeSource[] = "application/x-amplia-source";

/// Quantas faixas a prévia da estação mostra (a fila nasce em blocos de 20).
constexpr int kPreviewRows = 200;

QString encodeRows(const QList<int>& rows) {
  QStringList parts;
  parts.reserve(rows.size());
  for (int row : rows) parts.append(QString::number(row));
  return parts.join(QLatin1Char(','));
}

QList<int> decodeRows(const QByteArray& raw) {
  QList<int> rows;
  const QStringList parts = QString::fromUtf8(raw).split(QLatin1Char(','), Qt::SkipEmptyParts);
  for (const QString& part : parts) {
    bool ok = false;
    const int row = part.toInt(&ok);
    if (ok && row >= 0) rows.append(row);
  }
  std::sort(rows.begin(), rows.end());
  return rows;
}

/// Mime de uma lista de faixas: caminhos como URL, as linhas de origem e quem está
/// arrastando. `source` vale "library", "playlist" ou "queue".
QMimeData* tracksMimeData(const QListWidget* view, const QList<QListWidgetItem*>& items,
                          const char* format, const char* source) {
  QStringList paths;
  QList<int> rows;
  for (QListWidgetItem* item : items) {
    if (item == nullptr) continue;
    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty()) continue;
    paths.append(path);
    rows.append(view->row(item));
  }
  if (paths.isEmpty()) return nullptr;
  auto* data = new QMimeData;
  QList<QUrl> urls;
  urls.reserve(paths.size());
  for (const QString& path : paths) urls.append(QUrl::fromLocalFile(path));
  data->setUrls(urls);
  data->setText(paths.join(QLatin1Char('\n')));
  data->setData(format, encodeRows(rows).toUtf8());
  data->setData(kMimeSource, source);
  return data;
}

/// A playlist arrasta URLs (dá para soltar na fila, na Biblioteca ou no gerenciador de
/// arquivos) e leva as linhas junto, para reordenar quando o alvo é ela mesma.
class PlaylistWidget final : public QListWidget {
 public:
  using QListWidget::QListWidget;

 protected:
  QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
    return tracksMimeData(this, items, kMimePlaylistRows, "playlist");
  }
};

/// A fila faz o mesmo com as próprias linhas: reordenar é mover dentro dela.
class QueueWidget final : public QListWidget {
 public:
  using QListWidget::QListWidget;

 protected:
  QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
    return tracksMimeData(this, items, kMimeQueueRows, "queue");
  }
};

}  // namespace

namespace {

// Arrasto vindo de compartilhamento aberto no gerenciador (smb://, sftp://…) chega como
// endereço, não como arquivo: o app não tem como abrir sem a pasta estar montada no
// sistema. Silêncio aqui faz o usuário concluir que o arrasto está quebrado.
// Aviso de arrasto vindo de rede: o KIO entrega um atalho (smb://, sftp://…), que
// não existe como caminho dentro do sandbox. Uma caixa com botão é mais clara que
// a barra de status, que some antes de a pessoa ler.
void warnAboutNetworkDrop(QWidget* parent, const QList<QUrl>& urls, int rejected) {
  if (parent == nullptr || rejected <= 0 || urls.isEmpty()) return;

  QStringList schemes;
  for (const QUrl& url : urls) {
    if (!url.toLocalFile().isEmpty() || url.scheme().isEmpty()) continue;
    if (!schemes.contains(url.scheme())) schemes << url.scheme();
  }
  if (schemes.isEmpty()) return;

  QStringList listed;
  for (const QString& scheme : schemes) listed << scheme + QStringLiteral("://");

  auto* box = new QMessageBox(parent);
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->setIcon(QMessageBox::Information);
  box->setWindowTitle(QStringLiteral("Amplia"));
  box->setText(QCoreApplication::translate("MainWindow", "%1 arquivo(s) vieram de um atalho de rede").arg(rejected));
  box->setInformativeText(
      QCoreApplication::translate("MainWindow",
          "Os endereços vieram por %1 — um atalho do ambiente, não um arquivo do "
          "disco. O Amplia abre caminhos do sistema, e o atalho de rede não existe "
          "dentro do sandbox do Flatpak.\n\n"
          "Para tocar: monte o compartilhamento (ou copie os arquivos para o disco) "
          "e arraste da pasta montada.")
          .arg(listed.join(QCoreApplication::translate("MainWindow", ", "))));
  box->addButton(QCoreApplication::translate("MainWindow", "Entendido"),
                 QMessageBox::AcceptRole);
  box->show();
  box->raise();
}

}  // namespace

#include "file_info_dialog.h"
#include "jump_dialog.h"
#include "confirm_dialog.h"
#include "batch_review_dialog.h"
#include "batch_analysis_dialog.h"
#include "unmeasured_dialog.h"
#include "batch_tag_dialog.h"
#include "library_window.h"
#include "playlist_delegate.h"
#include "preferences_dialog.h"
#include "translator.h"
#include "version.h"
#include "theme.h"
#include "theme_editor.h"
#include "theme_store.h"
#include "theme_store.h"

#include "wamp/metadata_scanner.h"
#include "wamp/tag_cache.h"
#include "wamp/player_engine.h"
#include "wamp/track_analysis.h"
#include "wamp/playlist.h"
#include "wamp/replay_gain.h"

namespace {

QString formatTime(std::int64_t ms) {
  if (ms < 0) ms = 0;
  const std::int64_t totalSeconds = ms / 1000;
  const std::int64_t minutes = totalSeconds / 60;
  const std::int64_t seconds = totalSeconds % 60;
  return QStringLiteral("%1:%2")
      .arg(minutes)
      .arg(seconds, 2, 10, QLatin1Char('0'));
}

/// Configuração: um INI em ~/.config/amplia/amplia.ini, como o Winamp fazia.
QString settingsFile() {
  const QString dir = wamp::paths::configDir();
  QDir().mkpath(dir);
  return wamp::paths::configFile();
}

QString baseName(const std::string& path) {
  return QFileInfo(QString::fromStdString(path)).fileName();
}

/// Altura que a lista ocupa embaixo enquanto o PL está ligado.
constexpr int kPlaylistHeight = 300;
/// Piso da janela compacta: display (120) + transporte + barra de status + margens.
constexpr int kCompactFloor = 274;

#if defined(Q_OS_WIN)
/// A janela frameless nasce com WS_POPUP; sem WS_THICKFRAME o Windows não entra no
/// redimensionamento nativo, mesmo devolvendo HTLEFT/HTRIGHT no WM_NCHITTEST. O
/// WS_THICKFRAME é acrescentado depois do handle existir; o WM_NCCALCSIZE devolve 0
/// para o cliente continuar ocupando a janela inteira (sem moldura nativa).
void applyFramelessResizeFrame(HWND hwnd) {
  if (hwnd == nullptr) return;
  const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
  const LONG_PTR wanted = style | WS_THICKFRAME;
  if (wanted == style) return;
  SetWindowLongPtrW(hwnd, GWL_STYLE, wanted);
  SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/// Retângulo externo real da janela, em coordenadas nativas. No Windows o Qt mistura
/// geometria do quadro com geometria do cliente em saveGeometry/restoreGeometry; para a
/// janela frameless isso deslocava a janela 31 px para baixo a cada abertura.
/// Usar o retângulo do próprio Win32 evita essa conversão.
QRect nativeWindowRect(HWND hwnd) {
  if (hwnd == nullptr) return {};
  RECT rect{};
  if (GetWindowRect(hwnd, &rect) == 0) return {};
  return QRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
}

/// Fração de pixel usada pelo Qt na tela do widget. Num DPI 200% o Win32 fala em
/// pixels físicos e o Qt fala em pixels lógicos; converter nos dois sentidos evita
/// gravar um retângulo físico e reaplicá-lo como se fosse lógico (janela e botões
/// mudavam de tamanho/posição ao reabrir em outro DPI).
qreal screenDprFor(const QWidget* widget) {
  if (widget != nullptr) {
    if (const QScreen* screen = widget->screen()) return screen->devicePixelRatio();
  }
  if (const QScreen* screen = QGuiApplication::primaryScreen()) {
    return screen->devicePixelRatio();
  }
  return 1.0;
}

QRect scaleRect(const QRect& rect, qreal factor) {
  if (!rect.isValid() || factor <= 0.0 || qFuzzyCompare(factor, 1.0)) return rect;
  return QRect(qRound(rect.x() * factor), qRound(rect.y() * factor),
               qRound(rect.width() * factor), qRound(rect.height() * factor));
}

QRect nativeToLogical(const QWidget* widget, const QRect& native) {
  return scaleRect(native, 1.0 / screenDprFor(widget));
}

void applyNativeWindowRect(QWidget* widget, const QRect& logical) {
  if (widget == nullptr || !logical.isValid()) return;
  const HWND hwnd = reinterpret_cast<HWND>(widget->winId());
  if (hwnd == nullptr) return;
  QScreen* target = QGuiApplication::screenAt(logical.center());
  const qreal dpr = target != nullptr ? target->devicePixelRatio() : screenDprFor(widget);
  const QRect native = scaleRect(logical, dpr);
  SetWindowPos(hwnd, nullptr, native.x(), native.y(), native.width(), native.height(),
               SWP_NOZORDER | SWP_NOACTIVATE);
}
#endif

/// Anúncio de "ouvindo agora" só depois de alguns segundos tocando: faixa que nem chegou a
/// tocar não aparece no perfil.
constexpr std::int64_t kNowPlayingDelayMs = 5000;


}  // namespace

MainWindow::MainWindow(QWidget* parent, bool restoreSession)
    : QMainWindow(parent),
      engine_(std::make_unique<wamp::PlayerEngine>()),
      playlist_(std::make_unique<wamp::Playlist>()) {
  restoreSession_ = restoreSession;
  sessionRestored_ = restoreSession;
  applyThemeFromSettings();
  setWindowTitle(QStringLiteral("Amplia"));
#if defined(Q_OS_WIN)
  // O chrome é desenhado pelo app (title_bar.cpp): sem a moldura do sistema, o
  // título/controles acompanham o tema como o resto da janela.
  setWindowFlag(Qt::FramelessWindowHint, true);
#endif
  setAcceptDrops(true);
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
                if (!pathQueue_.empty()) return true;
                if (!playlist_ || playlist_->empty()) return false;
                if (!playlist_->hasCurrent()) return true;
                return shuffle_ || !playlist_->isLast(playlist_->currentIndex());
              },
          .hasPrevious =
              [this] { return playlist_ && playlist_->hasCurrent() && playlist_->currentIndex() > 0; },
          .play =
              [this] {
                engine_->play();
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
      setPlaylistMode(mode);
      QTimer::singleShot(600, this, [this] {
        qInfo("teste modo=%s externa_visivel=%d painel_na_externa=%d pai_do_painel=%s painel_visivel=%d",
              qPrintable(playlistMode_),
              playlistWindow_ != nullptr && playlistWindow_->isVisible() ? 1 : 0,
              playlistPanel_ != nullptr && playlistPanel_->parentWidget() == playlistWindow_ ? 1 : 0,
              playlistPanel_ ? playlistPanel_->parentWidget()->metaObject()->className() : "-",
              playlistPanel_ && playlistPanel_->isVisible() ? 1 : 0);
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
  connect(analysisTimer, &QTimer::timeout, this, &MainWindow::saveTrackAnalysis);
  analysisTimer->start();

  if (libraryReopen_) {
    QSettings settings(wamp::ui::settingsFileForTests(), QSettings::IniFormat);
    if (settings.value(QStringLiteral("library/visible"), false).toBool()) {
      QTimer::singleShot(300, this, [this] { openLibrary(); });
    }
  }
  if (QSettings(settingsFile(), QSettings::IniFormat)
          .value(QStringLiteral("ui/queueVisible"), false)
          .toBool() &&
      queuePanel_ != nullptr) {
    queuePanelUserHidden_ = false;
    queuePanel_->setVisible(true);
    refreshQueuePanel();
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_QUEUE")) {
    QTimer::singleShot(1200, this, [this] {
      QStringList paths;
      for (int i = 0; i < std::min(3, list_->count()); ++i) {
        if (QListWidgetItem* item = list_->item(i)) {
          paths.append(item->data(Qt::UserRole).toString());
        }
      }
      enqueuePaths(paths, 0);
      qInfo("amplia: teste fila com %zu item(s)", pathQueue_.size());
      if (queuePanel_ != nullptr) queuePanel_->setVisible(true);
      refreshQueuePanel();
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
        if (library_ != nullptr) refreshLibrary();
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
    QTimer::singleShot(0, this, [this] { openLibrary(); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_LIBRARY_RESCAN")) {
    QTimer::singleShot(200, this, [this] { rescanLibrary(); });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_GRAB_LIBRARY")) {
    const QString target = qEnvironmentVariable("AMPLIA_GRAB_LIBRARY");
    const int libraryDelay = AMPLIA_TEST_HOOK("AMPLIA_GRAB_DELAY_MS")
                                 ? qEnvironmentVariableIntValue("AMPLIA_GRAB_DELAY_MS")
                                 : 4000;
    QTimer::singleShot(libraryDelay, this, [this, target] {
      if (!library_) return;
      library_->grab().save(target);
      qInfo("amplia: biblioteca %dx%d visivel=%d", library_->width(), library_->height(),
            library_->isVisible() ? 1 : 0);
    });
  }

  if (AMPLIA_TEST_HOOK("AMPLIA_GRAB_PLAYLIST")) {
    const QString target = qEnvironmentVariable("AMPLIA_GRAB_PLAYLIST");
    QTimer::singleShot(3000, this, [this, target] {
      if (playlistIntegrated()) {
        if (playlistPanel_ == nullptr) return;
        playlistPanel_->grab().save(target);
        qInfo("amplia: playlist integrada %dx%d visivel=%d", playlistPanel_->width(),
              playlistPanel_->height(), playlistPanel_->isVisible() ? 1 : 0);
        return;
      }
      if (playlistWindow_ == nullptr) return;
      playlistWindow_->grab().save(target);
      qInfo("amplia: playlist %dx%d visivel=%d", playlistWindow_->width(),
            playlistWindow_->height(), playlistWindow_->isVisible() ? 1 : 0);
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
    QTimer::singleShot(1500, this, [this] { startRadioStation(QString()); });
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
      refreshLibrary();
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
      refreshLibrary();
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
      markTrackDoNotMeasure(path);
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
      if (library_ != nullptr) library_->showMeasurementInfo();
    });
  }
  // Ganchos de teste do que não se consegue clicar por automação neste ambiente (o KWin
  // descarta os botões do dispositivo virtual do ydotool): entregam o **mesmo** evento pelo
  // filtro da janela, então exercitam o caminho real do Alt+clique e do arrasto do divisor.
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_ALTCLICK")) {
    const int row = qEnvironmentVariableIntValue("AMPLIA_TEST_ALTCLICK");
    QTimer::singleShot(1500, this, [this, row] {
      if (list_ == nullptr || row < 0 || row >= list_->count()) return;
      QListWidgetItem* item = list_->item(row);
      list_->scrollToItem(item);
      for (int pass = 0; pass < 2; ++pass) {
        const QPoint pos = list_->visualItemRect(item).center();
        QMouseEvent press(QEvent::MouseButtonPress, pos, list_->viewport()->mapToGlobal(pos),
                          Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
        QApplication::sendEvent(list_->viewport(), &press);
        qInfo("amplia: alt+clique de teste %d/2 na linha %d — fila agora com %d",
              pass + 1, row, static_cast<int>(pathQueue_.size()));
      }
    });
  }
  if (AMPLIA_TEST_HOOK("AMPLIA_TEST_QUEUE_ALTCLICK")) {
    QTimer::singleShot(1700, this, [this] {
      if (queueList_ == nullptr || queueList_->count() == 0) {
        qInfo("amplia: fila vazia — nada a tirar");
        return;
      }
      const int before = static_cast<int>(pathQueue_.size());
      QListWidgetItem* item = queueList_->item(0);
      const QPoint pos = queueList_->visualItemRect(item).center();
      QMouseEvent press(QEvent::MouseButtonPress, pos, queueList_->viewport()->mapToGlobal(pos),
                        Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
      QApplication::sendEvent(queueList_->viewport(), &press);
      qInfo("amplia: alt+clique na fila — %d -> %d", before, static_cast<int>(pathQueue_.size()));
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
    setPlaylistFontSize(playlistFontPx_ + 1);
    saveSettings();
  };
  const auto smallerFont = [this] {
    setPlaylistFontSize(playlistFontPx_ - 1);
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
    if (library_ != nullptr && library_->isVisible()) {
      library_->hide();
      return;
    }
    openLibrary();
  });
  sideButtons->addWidget(mlButton_);

  playlistButton_ = roundButton(nullptr, 28);
  playlistButton_->setText(QStringLiteral("PL"));
  playlistButton_->setCheckable(true);
  playlistButton_->setFixedSize(28, 28);
  playlistButton_->setCursor(Qt::PointingHandCursor);
  playlistButton_->setToolTip(tr("Mostrar / ocultar a playlist"));
  connect(playlistButton_, &QPushButton::toggled, this, &MainWindow::setPlaylistVisible);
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
      engine_->play();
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
  playlistWindow_ = new QWidget(this, Qt::Tool);
  playlistWindow_->setWindowTitle(QStringLiteral("Playlist"));
  playlistWindow_->resize(440, 400);
  // No Wayland o papel "tool" sozinho não basta para o KWin tirar a janela da barra de
  // tarefas: o que marca a subordinação é o xdg_toplevel.set_parent, que o Qt só envia se
  // a janela-mãe já tiver handle quando esta é criada. Por isso o handle da playlist é
  // criado tarde, em setPlaylistVisible() — nunca aqui, durante o construtor.
  auto* windowLayout = new QVBoxLayout(playlistWindow_);
  windowLayout->setContentsMargins(8, 8, 8, 8);
  windowLayout->setSpacing(0);

  playlistPanel_ = new QWidget();
  // Sem altura fixa: quem absorve o espaço quando a janela é esticada é a lista. O
  // tamanho é controlado pelo resize (compacto + kPlaylistHeight) e pela altura
  // compacta limitada ao bloco natural. Altura fixa aqui virava vão em branco.
  playlistPanel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

  {
    // Teclas do Playlist Editor: Espaço mostra a faixa que está tocando; Ctrl+A
    // seleciona tudo. Ficam presas ao painel, não à janela: assim seguem a lista quando
    // ela muda de dono (integrada ↔ janela própria) e só valem com o foco dentro da lista.
    auto* showPlaying = new QAction(playlistPanel_);
    // Sem atalho no QAction: as teclas são tratadas no eventFilter da lista
    // (ShortcutOverride), senão brigam com os atalhos da janela principal.
    showPlaying->setText(tr("Ir para a faixa tocando"));
    connect(showPlaying, &QAction::triggered, this, [this] {
      if (list_ == nullptr || !playlist_->hasCurrent()) return;
      const int row = static_cast<int>(playlist_->currentIndex());
      if (QListWidgetItem* item = list_->item(row)) list_->scrollToItem(item);
    });
    playlistPanel_->addAction(showPlaying);

    auto* selectAll = new QAction(playlistPanel_);
    selectAll->setText(tr("Selecionar tudo"));
    connect(selectAll, &QAction::triggered, this, [this] {
      if (list_ == nullptr) return;
      list_->selectAll();
    });
    playlistPanel_->addAction(selectAll);
  }
  auto* panelLayout = new QVBoxLayout(playlistPanel_);
  panelLayout->setContentsMargins(0, 0, 0, 0);
  panelLayout->setSpacing(4);

  // Arrastar de qualquer ponto: quando ligado, um clique no painel do display ou no
  // fundo da janela inicia o movimento de sistema (no Wayland, startSystemMove é o
  // único caminho — o cliente não escolhe posição sozinho).
  display_->installEventFilter(this);
  central->installEventFilter(this);

  list_ = new PlaylistWidget(playlistPanel_);
  setPlaylistFontSize(playlistFontPx_);
  delegate_ = new PlaylistDelegate(list_);
  list_->setItemDelegate(delegate_);
  list_->setUniformItemSizes(true);
  list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  list_->setAcceptDrops(true);  // o drop é tratado pelo eventFilter da viewport
  list_->viewport()->setAcceptDrops(true);
  // Arrastar linhas: reordenar dentro da lista e mandar faixas para a fila. O modo
  // DragDrop (em vez de NoDragDrop) é o que troca o cursor de "proibido" pelo de mover.
  list_->setDragEnabled(true);
  list_->setDragDropMode(QAbstractItemView::DragDrop);
  list_->setDefaultDropAction(Qt::MoveAction);
  list_->setDropIndicatorShown(true);
  // Alt+clique esquerdo enfileira (como o JTFE do Winamp); clique direito abre o menu.
  list_->viewport()->installEventFilter(this);
  // Enter toca a selecionada, Delete remove — atalhos da lista do Winamp.
  list_->installEventFilter(this);
  connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
    playIndex(static_cast<std::size_t>(list_->row(item)));
  });
  // A altura da lista e a da fila são do usuário: um divisor vertical entre as duas, com
  // cinco faixas visíveis de cada lado como piso. Antes a fila tinha altura fixa (96 px) e
  // só nove das dezenove linhas apareciam.
  split_ = new QSplitter(Qt::Vertical, playlistPanel_);
  split_->setChildrenCollapsible(false);
  split_->setHandleWidth(6);
  split_->addWidget(list_);
  split_->setStretchFactor(0, 1);
  split_->setStretchFactor(1, 0);
  panelLayout->addWidget(split_, 1);

  // Fila própria: fica abaixo da lista, escondida quando vazia. É a única lista de "o que
  // toca depois" — as marcas numéricas antigas na playlist foram aposentadas (D-117).
  queuePanel_ = new QWidget(playlistPanel_);
  auto* queueLayout = new QVBoxLayout(queuePanel_);
  queueLayout->setContentsMargins(0, 4, 0, 0);
  queueLayout->setSpacing(2);
  queueHeader_ = new QLabel(tr("Na fila (0)"), queuePanel_);
  queueHeader_->setObjectName(QStringLiteral("queueHeader"));
  queueHeader_->setStyleSheet(QStringLiteral("color: %1;").arg(wamp::ui::activeTheme().windowText.name()));
  queueLayout->addWidget(queueHeader_);

  queueList_ = new QueueWidget(queuePanel_);
  queueList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  queueList_->setSelectionMode(QAbstractItemView::SingleSelection);
  // Sem teto: a altura quem decide é o divisor. O piso de cinco linhas garante que dá para
  // ler e rolar a fila sem arrastar nada primeiro.
  const int rowHeight = std::max(18, list_->fontMetrics().height() + 8);
  queueList_->setMinimumHeight(rowHeight * 5);
  list_->setMinimumHeight(rowHeight * 5);
  queueList_->setDragEnabled(true);
  queueList_->setAcceptDrops(true);
  queueList_->viewport()->setAcceptDrops(true);
  queueList_->setDragDropMode(QAbstractItemView::DragDrop);
  queueList_->setDefaultDropAction(Qt::MoveAction);
  queueList_->setDropIndicatorShown(true);
  // Mesmo desenho da lista de cima: fonte e cor do texto vêm do tema, sem cor própria.
  queueList_->setFont(list_->font());
  queueDelegate_ = new PlaylistDelegate(queueList_);
  queueList_->setItemDelegate(queueDelegate_);
  queueList_->setStyleSheet(QStringLiteral("QListWidget { background: %1; border: none; }")
                                .arg(wamp::ui::activeTheme().listBg.name()));
  queueList_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(queueList_, &QListWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
    const QModelIndex index = queueList_->indexAt(pos);
    if (!index.isValid()) return;
    QMenu menu(queueList_);
    QAction* tagInfo = menu.addAction(tr("Ver tag (Alt+3)"));
    QAction* tagRefresh = menu.addAction(tr("Atualizar tag"));
    menu.addSeparator();
    QAction* remove = menu.addAction(tr("Remover da fila"));
    QAction* chosen = menu.exec(queueList_->viewport()->mapToGlobal(pos));
    if (chosen == nullptr) return;
    const std::size_t row = static_cast<std::size_t>(index.row());
    const QString path =
        row < pathQueue_.size() ? QString::fromStdString(pathQueue_[row].path) : QString();
    if (chosen == tagInfo) {
      openFileInfoFor(path);
    } else if (chosen == tagRefresh) {
      refreshTags({path});
    } else if (chosen == remove) {
      rejectQueuedItem(row);
    }
  });
  queueList_->installEventFilter(this);
  // O drop chega na **viewport** da lista (o QAbstractScrollArea engole o evento), então ela
  // precisa do filtro também — sem isso o arrasto caía na playlist, que é o pai.
  queueList_->viewport()->installEventFilter(this);
  // A fila também recebe arrasto: soltar aqui enfileira com origem "BIBLIOTECA".
  queueList_->setAcceptDrops(true);
  queueList_->viewport()->setAcceptDrops(true);
  queueLayout->addWidget(queueList_);
  queuePanel_->hide();
  queuePanelUserHidden_ = true;
  split_->addWidget(queuePanel_);
  queuePanel_->setMinimumHeight(rowHeight * 5 + queueHeader_->sizeHint().height() + 8);
  connect(split_, &QSplitter::splitterMoved, this, [this] { scheduleSettingsSave(); });

  // Ações com atalho vivem num lugar só: dois QAction com o mesmo atalho fariam o Qt
  // reclamar de atalho ambíguo. Topo e rodapé apontam para as mesmas instâncias.
  actNewPlaylist_ = new QAction(tr("Nova playlist"), this);
  actNewPlaylist_->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
  connect(actNewPlaylist_, &QAction::triggered, this, &MainWindow::newPlaylist);

  actOpenPlaylist_ = new QAction(tr("Abrir playlist\u2026"), this);
  actOpenPlaylist_->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
  connect(actOpenPlaylist_, &QAction::triggered, this, &MainWindow::loadPlaylistDialog);

  actAddFiles_ = new QAction(tr("Adicionar arquivo(s)\u2026"), this);
  actAddFiles_->setShortcut(QKeySequence(QStringLiteral("L")));
  connect(actAddFiles_, &QAction::triggered, this, &MainWindow::addFilesDialog);

  actAddFolder_ = new QAction(tr("Adicionar pasta\u2026"), this);
  actAddFolder_->setShortcut(QKeySequence(QStringLiteral("Shift+L")));
  connect(actAddFolder_, &QAction::triggered, this, &MainWindow::addFolderDialog);

  actSavePlaylist_ = new QAction(tr("Salvar playlist\u2026"), this);
  actSavePlaylist_->setShortcut(QKeySequence(QStringLiteral("Ctrl+S")));
  connect(actSavePlaylist_, &QAction::triggered, this, &MainWindow::savePlaylistDialog);

  auto* panelButtons = new QHBoxLayout();
  panelButtons->setSpacing(4);

  // Três menus no rodapé, como o Playlist Editor do Winamp: Arquivo, Playlist e Ordenar.
  // As ações são as mesmas do menu do topo (mesmos atalhos), criadas uma vez só.
  auto* fileButton = new QPushButton(tr("Arquivo \u25be"), playlistPanel_);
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

  auto* listButton = new QPushButton(tr("Playlist \u25be"), playlistPanel_);
  auto* listMenu = new QMenu(listButton);
  listMenu->addAction(tr("Selecionar tudo"), QKeySequence(QStringLiteral("Ctrl+Alt+A")),
                      this, &MainWindow::selectAllItems);
  listMenu->addAction(tr("Selecionar nada"), QKeySequence(QStringLiteral("Ctrl+Alt+D")),
                      this, &MainWindow::selectNone);
  listMenu->addAction(tr("Inverter seleção"), QKeySequence(QStringLiteral("Ctrl+I")),
                      this, &MainWindow::invertSelection);
  listMenu->addSeparator();
  listMenu->addAction(tr("Remover selecionada"), QKeySequence(QKeySequence::Delete),
                      this, &MainWindow::removeSelected);
  listMenu->addAction(tr("Manter só a seleção"), QKeySequence(QStringLiteral("Ctrl+Delete")),
                      this, &MainWindow::cropSelected);
  listMenu->addAction(tr("Limpar playlist"), QKeySequence(QStringLiteral("Ctrl+Shift+Delete")),
                      this, &MainWindow::clearPlaylist);
  listMenu->addSeparator();
  listMenu->addAction(tr("Ir para a faixa…"), QKeySequence(Qt::Key_Comma), this,
                      &MainWindow::openJumpToFile);
  listMenu->addAction(tr("Informações do arquivo"), QKeySequence(QStringLiteral("Alt+3")),
                      this, &MainWindow::openFileInfo);
  listMenu->addAction(tr("Remover arquivos inexistentes"),
                      QKeySequence(QStringLiteral("Alt+Delete")), this, &MainWindow::removeMissing);
  listMenu->addSeparator();
  showPathAction_ = listMenu->addAction(tr("Mostrar caminho completo"));
  showPathAction_->setCheckable(true);
  showPathAction_->setChecked(showPath_);
  connect(showPathAction_, &QAction::triggered, this, [this](bool on) {
    showPath_ = on;
    rebuildPlaylist();
    saveSettings();
  });
  listButton->setMenu(listMenu);
  panelButtons->addWidget(listButton);

  auto* sortButton = new QPushButton(tr("Ordenar \u25be"), playlistPanel_);
  auto* sortMenu = new QMenu(sortButton);
  sortMenu->addAction(tr("Por título"), QKeySequence(QStringLiteral("Ctrl+Shift+1")), this,
                      [this] { sortPlaylist(0); });
  sortMenu->addAction(tr("Por nome de arquivo"),
                      QKeySequence(QStringLiteral("Ctrl+Shift+2")), this, [this] { sortPlaylist(1); });
  sortMenu->addAction(tr("Por caminho"), QKeySequence(QStringLiteral("Ctrl+Shift+3")), this,
                      [this] { sortPlaylist(2); });
  sortMenu->addSeparator();
  sortMenu->addAction(tr("Inverter lista"), QKeySequence(QStringLiteral("Ctrl+R")), this,
                      &MainWindow::reverseList);
  sortMenu->addAction(tr("Embaralhar lista"),
                      QKeySequence(QStringLiteral("Ctrl+Shift+R")), this, &MainWindow::shuffleList);
  sortButton->setMenu(sortMenu);
  panelButtons->addWidget(sortButton);

  // Ações dentro de um QMenu preso a um botão não registram o atalho na janela: o menu
  // só existe enquanto está aberto. Registrar no widget faz o atalho valer sempre.
  for (QMenu* menu : {footerFileMenu, listMenu, sortMenu}) {
    for (QAction* action : menu->actions()) {
      // As ações compartilhadas com o menu do topo já vivem na janela; registrar de novo
      // daria atalho ambíguo. Só as criadas aqui dentro precisam do registro.
      if (action->parent() != this && !action->shortcut().isEmpty()) addAction(action);
    }
  }

  auto* queueButton = new QPushButton(tr("Enfileirar"), playlistPanel_);
  queueButton->setToolTip(tr("Toca a seleção antes de seguir a ordem (ou Alt+clique)"));
  connect(queueButton, &QPushButton::clicked, this, &MainWindow::queueSelected);
  panelButtons->addWidget(queueButton);

  queueToggle_ = new QPushButton(tr("Fila (0) ⌄"), playlistPanel_);
  queueToggle_->setToolTip(tr("Ver ou esconder a fila (Ctrl+Shift+Q)"));
  connect(queueToggle_, &QPushButton::clicked, this, &MainWindow::toggleQueuePanel);
  panelButtons->addWidget(queueToggle_);

  panelButtons->addStretch(1);
  panelLayout->addLayout(panelButtons);

  auto* queueShortcut = new QAction(this);
  queueShortcut->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Q")));
  connect(queueShortcut, &QAction::triggered, this, &MainWindow::toggleQueuePanel);
  addAction(queueShortcut);

  setCentralWidget(central);

  engine_->setVolume(0.8f);

  // A playlist mora na mesma janela. No Wayland o cliente não posiciona janelas, então
  // "acoplar" só existe como janela única: a lista entra embaixo, a janela cresce para
  // baixo (o canto superior esquerdo é do compositor e não se mexe) e volta ao tamanho
  // compacto ao fechar.
  playlistWindow_->installEventFilter(this);
  playlistWindow_->hide();
  applyPlaylistMode();
}

void MainWindow::applyThemeFromSettings() {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  const QString id =
      settings.value(QStringLiteral("appearance/theme"), QStringLiteral("grafite")).toString();
  savedThemes_ = wamp::ui::loadSavedThemes();
  const wamp::ui::Theme* saved = nullptr;
  for (const wamp::ui::Theme& theme : savedThemes_) {
    if (theme.id == id) saved = &theme;
  }
  if (saved != nullptr) {
    // Tema vindo de CSV: a paleta já está derivada, aplica direto.
    wamp::ui::setActiveTheme(*saved);
  } else if (id == QLatin1String("personalizado")) {
    wamp::ui::setActiveTheme(wamp::ui::makeCustom(customBackground(), customAccent(),
                                                  customSecondary(), customButtons(),
                                                  customContrast()));
  } else {
    wamp::ui::setActiveTheme(id);
  }
  qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
  if (titleBar_ != nullptr) titleBar_->applyTheme();
  syncThemeChecks();
}

QColor MainWindow::customBackground() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customBg"),
                               QStringLiteral("#232323")).toString());
}

QColor MainWindow::customAccent() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customAccent"),
                               QStringLiteral("#e0b050")).toString());
}

QColor MainWindow::customLevel(int index) const {
  static const char* const kKeys[4] = {"appearance/levelLow", "appearance/levelMid",
                                       "appearance/levelHigh", "appearance/levelPeak"};
  static const char* const kDefaults[4] = {"#3fbf5f", "#d8c93a", "#e08a2e", "#d94a3d"};
  const int slot = std::clamp(index, 0, 3);
  QSettings settings(settingsFile(), QSettings::IniFormat);
  const QColor color(settings.value(QString::fromLatin1(kKeys[slot]),
                                    QString::fromLatin1(kDefaults[slot]))
                         .toString());
  return color.isValid() ? color : QColor(QString::fromLatin1(kDefaults[slot]));
}

bool MainWindow::customLevelColorsEnabled() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return settings.value(QStringLiteral("appearance/levelColors"), true).toBool();
}

QColor MainWindow::customSecondary() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customSecondary"),
                               QStringLiteral("#d8d8d8")).toString());
}

QColor MainWindow::customButtons() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customButtons"),
                               QStringLiteral("#3a3a3a")).toString());
}

int MainWindow::customContrast() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return settings.value(QStringLiteral("appearance/customContrast"), 100).toInt();
}

void MainWindow::setTheme(const QString& id) {
  if (id == QLatin1String("personalizado")) {
    wamp::ui::setActiveTheme(wamp::ui::makeCustom(customBackground(), customAccent(),
                                                  customSecondary(), customButtons(),
                                                  customContrast()));
  } else {
    wamp::ui::setActiveTheme(id);
  }
  qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("appearance/theme"), id);
  settings.sync();
  // Widgets que se pintam à mão (display, lista, botões redondos, curva do EQ) não
  // dependem do stylesheet: precisam de um update para ler a paleta nova.
  for (QWidget* widget : QApplication::allWidgets()) widget->update();
  syncThemeChecks();
}

void MainWindow::saveCurrentThemeAs() {
  // O editor guarda a paleta em "Personalizado"; para compartilhar (ou exportar em CSV) ela
  // precisa de nome e de arquivo próprio.
  const wamp::ui::Theme current = wamp::ui::activeTheme();
  const QColor background = current.customBackground.isValid() ? current.customBackground
                                                                : current.windowBg;
  const QColor accent =
      current.customAccent.isValid() ? current.customAccent : current.displayLit;
  const QColor secondary =
      current.customSecondary.isValid() ? current.customSecondary : current.windowText;
  const QColor buttons = current.customButtons.isValid() ? current.customButtons : current.controlBg;
  const int contrast = current.customContrast > 0 ? current.customContrast : 100;

  bool ok = false;
  const QString name = QInputDialog::getText(this, tr("Salvar tema"),
                                             tr("Nome do tema:"), QLineEdit::Normal,
                                             current.name, &ok)
                           .trimmed();
  if (!ok || name.isEmpty()) return;

  wamp::ui::Theme saved = wamp::ui::makeCustom(background, accent, secondary, buttons, contrast);
  saved.name = name;
  saved.id = wamp::ui::themeSlug(name);
  if (wamp::ui::loadSavedThemes().size() >= wamp::ui::kMaxSavedThemes) {
    QMessageBox::information(
        this, tr("Salvar tema"),
        tr("Limite de %1 temas personalizados atingido. Apague algum antes.")
            .arg(wamp::ui::kMaxSavedThemes));
    return;
  }
  QString error;
  if (!wamp::ui::saveThemeFile(saved, &error)) {
    QMessageBox::warning(this, tr("Salvar tema"), error);
    return;
  }
  savedThemes_ = wamp::ui::loadSavedThemes();
  refreshThemeDialog();
  statusBar()->showMessage(tr("Tema \"%1\" salvo").arg(name), 5000);
}

void MainWindow::importThemes() {
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Importar temas"), QDir::homePath(), tr("CSV (*.csv)"));
  if (path.isEmpty()) return;

  QStringList warnings;
  QString error;
  const int count = wamp::ui::importThemesCsv(path, &warnings, &error);
  if (count < 0) {
    QMessageBox::warning(this, tr("Importar temas"), error);
    return;
  }
  savedThemes_ = wamp::ui::loadSavedThemes();
  refreshThemeDialog();
  QString message = tr("%1 tema(s) importado(s).").arg(count);
  if (!warnings.isEmpty()) {
    message += QStringLiteral("\n\n") + warnings.join(QLatin1Char('\n'));
  }
  QMessageBox::information(this, tr("Importar temas"), message);
}

void MainWindow::exportThemes() {
  if (savedThemes_.isEmpty()) {
    QMessageBox::information(this, tr("Exportar temas"),
                             tr("Não há temas personalizados salvos ainda."));
    return;
  }
  const QString path = QFileDialog::getSaveFileName(
      this, tr("Exportar temas"), QDir::homePath() + QStringLiteral("/temas-amplia.csv"),
      tr("CSV (*.csv)"));
  if (path.isEmpty()) return;
  QString error;
  if (!wamp::ui::exportThemesCsv(path, &error)) {
    QMessageBox::warning(this, tr("Exportar temas"), error);
    return;
  }
  statusBar()->showMessage(tr("%1 tema(s) exportado(s) em %2")
                               .arg(savedThemes_.size())
                               .arg(path),
                           6000);
}

void MainWindow::syncThemeChecks() {
  if (themeDialog_ == nullptr) return;
  themeDialog_->setThemes(savedThemes_, wamp::ui::activeTheme().id);
}

void MainWindow::refreshThemeDialog() {
  if (themeDialog_ == nullptr) return;
  savedThemes_ = wamp::ui::loadSavedThemes();
  themeDialog_->setThemes(savedThemes_, wamp::ui::activeTheme().id);
}

void MainWindow::applyThemeById(const QString& id) {
  for (const wamp::ui::Theme& theme : wamp::ui::allThemes()) {
    if (theme.id != id) continue;
    setTheme(id);
    if (themeDialog_ != nullptr) {
      themeDialog_->setColors(theme.windowBg, theme.accent, theme.windowText, theme.controlBg,
                              themeDialog_->contrastPercent());
      themeDialog_->setLevelColors(theme.levelLow, theme.levelMid, theme.levelHigh,
                                   theme.levelPeak, theme.levelColors);
    }
    return;
  }
  for (const wamp::ui::Theme& theme : savedThemes_) {
    if (theme.id != id) continue;
    // Tema salvo em disco: a paleta já está derivada, aplica direto.
    wamp::ui::setActiveTheme(theme);
    qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
    QSettings settings(settingsFile(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("appearance/theme"), id);
    for (QWidget* widget : QApplication::allWidgets()) widget->update();
    if (themeDialog_ != nullptr) {
      themeDialog_->setColors(theme.customBackground, theme.customAccent, theme.customSecondary,
                              theme.customButtons, theme.customContrast);
      themeDialog_->setLevelColors(theme.levelLow, theme.levelMid, theme.levelHigh,
                                   theme.levelPeak, theme.levelColors);
    }
    return;
  }
  if (id == QLatin1String("personalizado")) {
    applyCustomTheme(customBackground(), customAccent(), customSecondary(), customButtons(),
                     customContrast());
    if (themeDialog_ != nullptr) {
      themeDialog_->setColors(customBackground(), customAccent(), customSecondary(),
                              customButtons(), customContrast());
      themeDialog_->setLevelColors(customLevel(0), customLevel(1), customLevel(2), customLevel(3),
                                   customLevelColorsEnabled());
    }
  }
}

void MainWindow::applyCustomTheme(const QColor& background, const QColor& accent,
                                  const QColor& secondary, const QColor& buttons,
                                  int contrastPercent, const QColor& levelLow,
                                  const QColor& levelMid, const QColor& levelHigh,
                                  const QColor& levelPeak, bool levelColors) {
  wamp::ui::Theme theme =
      wamp::ui::makeCustom(background, accent, secondary, buttons, contrastPercent);
  // As quatro cores de nível não são derivadas das bases: verde/amarelo/laranja/vermelho
  // significam nível, e a base não tem essa informação. Vêm do diálogo ou das salvas.
  theme.levelLow = levelLow.isValid() ? levelLow : customLevel(0);
  theme.levelMid = levelMid.isValid() ? levelMid : customLevel(1);
  theme.levelHigh = levelHigh.isValid() ? levelHigh : customLevel(2);
  theme.levelPeak = levelPeak.isValid() ? levelPeak : customLevel(3);
  theme.levelColors = levelColors;
  wamp::ui::setActiveTheme(theme);
  qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
  for (QWidget* widget : QApplication::allWidgets()) widget->update();
}

void MainWindow::saveCustomTheme(const QColor& background, const QColor& accent,
                                 const QColor& secondary, const QColor& buttons,
                                 int contrastPercent, const QColor& levelLow,
                                 const QColor& levelMid, const QColor& levelHigh,
                                 const QColor& levelPeak, bool levelColors) {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("appearance/customBg"), background.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customAccent"), accent.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customSecondary"),
                    secondary.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customButtons"), buttons.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customContrast"), contrastPercent);
  const QColor levels[4] = {levelLow.isValid() ? levelLow : customLevel(0),
                            levelMid.isValid() ? levelMid : customLevel(1),
                            levelHigh.isValid() ? levelHigh : customLevel(2),
                            levelPeak.isValid() ? levelPeak : customLevel(3)};
  const char* const kKeys[4] = {"appearance/levelLow", "appearance/levelMid",
                                "appearance/levelHigh", "appearance/levelPeak"};
  for (int i = 0; i < 4; ++i) {
    settings.setValue(QString::fromLatin1(kKeys[i]), levels[i].name(QColor::HexRgb));
  }
  settings.setValue(QStringLiteral("appearance/levelColors"), levelColors);
  settings.setValue(QStringLiteral("appearance/theme"), QStringLiteral("personalizado"));
  settings.sync();
  syncThemeChecks();
}

void MainWindow::openThemeDialog() {
  if (themeDialog_ != nullptr) {
    themeDialog_->raise();
    themeDialog_->activateWindow();
    return;
  }

  themeBeforeEditor_ = wamp::ui::activeTheme();
  savedThemes_ = wamp::ui::loadSavedThemes();
  auto* dialog = new ThemeDialog(customBackground(), customAccent(), customSecondary(),
                                 customButtons(), customContrast(), this);
  // Não modal de propósito: com diálogo modal o KWin aplica o efeito "Dialog Parent" e
  // escurece a janela de trás — impossível julgar cor assim. Sem modalidade, o player
  // continua tocando, as barras animam e o transporte responde.
  dialog->setModal(false);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setMinimumSize(680, 420);
  themeDialog_ = dialog;
  dialog->setThemes(savedThemes_, wamp::ui::activeTheme().id);
  dialog->setLevelColors(customLevel(0), customLevel(1), customLevel(2), customLevel(3),
                         customLevelColorsEnabled());

  connect(dialog, &ThemeDialog::themeChosen, this, [this](const QString& id) {
    applyThemeById(id);
  });
  connect(dialog, &ThemeDialog::previewChanged, this, [this, dialog] {
    applyCustomTheme(dialog->background(), dialog->accent(), dialog->secondary(), dialog->buttons(),
                     dialog->contrastPercent(), dialog->levelLow(), dialog->levelMid(),
                     dialog->levelHigh(), dialog->levelPeak(), dialog->levelColorsEnabled());
  });
  connect(dialog, &ThemeDialog::revertRequested, this, [this] {
    wamp::ui::setActiveTheme(themeBeforeEditor_);
    qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
    for (QWidget* widget : QApplication::allWidgets()) widget->update();
    syncThemeChecks();
  });
  connect(dialog, &ThemeDialog::saveAsRequested, this, [this] {
    saveCurrentThemeAs();
    refreshThemeDialog();
  });
  connect(dialog, &ThemeDialog::importRequested, this, [this] {
    importThemes();
    refreshThemeDialog();
  });
  connect(dialog, &ThemeDialog::exportRequested, this, [this] { exportThemes(); });
  connect(dialog, &ThemeDialog::sampleRequested, this, [this] { saveThemeSample(); });
  connect(dialog, &ThemeDialog::deleteRequested, this, [this, dialog](const QString& id) {
    const auto answer = QMessageBox::question(
        dialog, tr("Excluir tema"),
        tr("Excluir o tema \"%1\"? O arquivo CSV será apagado.")
            .arg(id),
        QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes) return;
    QString error;
    wamp::ui::removeThemeFile(id, &error);
    refreshThemeDialog();
  });
  connect(dialog, &QDialog::finished, this, [this, dialog] {
    themeDialog_ = nullptr;
    // Sem OK/Cancelar: tudo aplica na hora. Fechar mantém o que está na tela e grava a
    // paleta editada como "Personalizado" se ela foi mexida.
    if (wamp::ui::activeTheme().id == QLatin1String("personalizado")) {
      saveCustomTheme(dialog->background(), dialog->accent(), dialog->secondary(),
                      dialog->buttons(), dialog->contrastPercent(), dialog->levelLow(),
                      dialog->levelMid(), dialog->levelHigh(), dialog->levelPeak(),
                      dialog->levelColorsEnabled());
    }
  });

  dialog->show();
  dialog->raise();
  dialog->activateWindow();
}

void MainWindow::saveThemeSample() {
  const QString path = QFileDialog::getSaveFileName(
      this, tr("Modelo de CSV"), QDir::homePath() + QStringLiteral("/temas-amplia.csv"),
      tr("CSV (*.csv)"));
  if (path.isEmpty()) return;
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    statusBar()->showMessage(tr("Não foi possível gravar: %1").arg(file.errorString()), 6000);
    return;
  }
  file.write(wamp::ui::themeCsvSample().toUtf8());
  file.close();
  statusBar()->showMessage(tr("Modelo gravado em %1").arg(path), 6000);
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
  connect(actLibrary_, &QAction::triggered, this, &MainWindow::openLibrary);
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
  stopAfterAction_->setShortcut(QKeySequence(QStringLiteral("Shift+R")));
  connect(stopAfterAction_, &QAction::toggled, this, [this](bool on) {
    stopAfterCurrent_ = on;
    updateNextUp();
    statusBar()->showMessage(on ? tr("Vou parar no fim desta faixa")
                                : tr("Sigo para a próxima"), 2500);
  });
  playMenu->addAction(stopAfterAction_);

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
    for (const auto& path : playlist_->items()) paths.append(QString::fromStdString(path));
    if (paths.isEmpty()) {
      statusBar()->showMessage(tr("A playlist está vazia — nada para buscar em lote."));
      return;
    }
    wamp::ui::BatchTagDialog dialog(cache_.get(), paths, this);
    dialog.exec();
    refreshLibrary();
  });
  tagsMenu->addAction(tagsBatch);

  auto* tagsResume = new QAction(tr("Continuar revisão…"), this);
  connect(tagsResume, &QAction::triggered, this, [this] {
    if (cache_ == nullptr) return;
    wamp::ui::BatchReviewDialog dialog(cache_.get(), this);
    dialog.exec();
    refreshLibrary();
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
    if (engine_->state() != wamp::PlaybackState::Playing) engine_->play();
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
}

void MainWindow::openFileDialog() {
  playlistDirty_ = true;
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
  if (!paths.isEmpty()) addPaths(paths);
}

void MainWindow::loadPlaylistDialog() {
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Abrir playlist"), QString(),
      tr("Playlists (*.m3u *.m3u8 *.pls *.b4s *.wpl);;Todos os arquivos (*)"));
  if (path.isEmpty()) return;

  std::string error;
  if (!appendPlaylistFile(path, &error)) {
    showError(QString::fromStdString(error));
    return;
  }
  setPlaylistVisible(true);
  updateNextUp();
  statusBar()->showMessage(
      tr("%1 faixas carregadas de %2").arg(playlist_->size()).arg(QFileInfo(path).fileName()),
      4000);
}

void MainWindow::savePlaylistDialog() {
  const QString path = QFileDialog::getSaveFileName(
      this, tr("Salvar playlist"), QStringLiteral("wamp.m3u"),
      tr("Playlist (*.m3u *.pls *.b4s *.wpl)"));
  if (path.isEmpty()) return;

  // Sem extensão conhecida, grava no .m3u: é o formato que qualquer player abre.
  QString target = path;
  const QString suffix = QFileInfo(target).suffix().toLower();
  if (suffix != QLatin1String("m3u") && suffix != QLatin1String("m3u8") &&
      suffix != QLatin1String("pls") && suffix != QLatin1String("b4s") &&
      suffix != QLatin1String("wpl")) {
    target += QStringLiteral(".m3u");
  }

  std::string error;
  if (!playlist_->savePlaylist(target.toStdString(), &error)) {
    showError(QString::fromStdString(error));
    return;
  }
  statusBar()->showMessage(tr("Playlist salva em ") + QFileInfo(target).fileName(),
                           4000);
}

bool MainWindow::appendPlaylistFile(const QString& path, std::string* error) {
  std::vector<std::string> entries;
  if (!wamp::loadPlaylistFile(path.toStdString(), &entries, error)) return false;
  const std::vector<std::string> missing = missesFor(entries);
  playlist_->addAll(entries);
  playlistDirty_ = true;
  metadataTotal_ += missing.size();
  scanner_->enqueueAll(missing);
  updateMetadataStatus();
  rebuildPlaylist();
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
  setPlaylistVisible(true);
  // Abrir uma lista pela linha de comando toca a primeira faixa, como abrir um arquivo.
  if (!playlist_->hasCurrent() && !playlist_->empty()) {
    playlist_->setCurrent(0);
    openPath(QString::fromStdString(playlist_->at(0)), true);
  }
}

void MainWindow::addFiles(const QStringList& paths) { addPaths(paths); }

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
  for (std::size_t i = 0; i < playlist_->size(); ++i) {
    if (playlist_->at(i) == native) {
      index = i;
      break;
    }
  }
  const bool onPlaylist = index != wamp::Playlist::kNone;
  if (!onPlaylist && addToPlaylist) {
    index = playlist_->add(native);
    playlist_->setCurrent(index);
    if (shuffle_) playlist_->noteShufflePlay(index);
  } else if (onPlaylist) {
    playlist_->setCurrent(index);
    if (shuffle_) playlist_->noteShufflePlay(index);
  } else {
    // Fora da playlist: nenhuma linha fica marcada — quem manda aqui é a fila.
    playlist_->setCurrent(wamp::Playlist::kNone);
  }
  wamp::TrackInfo cached;
  if (!cachedInfo(native, &cached)) scanner_->enqueue(native);
  rebuildPlaylist();

  const wamp::TrackInfo track = engine_->track();
  if (!track.path.empty()) {
    // A faixa que toca já tem tags do decoder: semeia o cache para a linha aparecer
    // completa na hora, sem esperar a fila.
    metadata_[track.path] = track;
    setMissing(track.path, false);
    if (cache_) cache_->store(track);
    updateArtwork(track);
    QListWidgetItem* row = (index != wamp::Playlist::kNone)
                               ? list_->item(static_cast<int>(index))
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
  if (library_ != nullptr && library_->stationActive()) refreshLibrary();
  updateNextUp();
  refresh();
  return true;
}

void MainWindow::addPaths(const QStringList& paths) {
  // Playlist dentro do que foi solto/aberto é lida como lista, não como áudio.
  QStringList playlists;
  QStringList plain;
  QStringList unsupported;
  for (const QString& path : paths) {
    const QFileInfo info(path);
    if (info.isFile() && isPlaylistFile(path)) playlists.append(path);
    else if (info.isFile() && !isAudioFile(path)) unsupported.append(path);
    else plain.append(path);
  }

  // Um arquivo solto pode ser áudio num contêiner fora da lista: pergunta ao FFmpeg.
  // Em lote isso custaria uma abertura por arquivo — aí a lista branca resolve.
  if (unsupported.size() == 1 && paths.size() == 1 &&
      wamp::probeAudioOnly(unsupported.front().toStdString())) {
    plain.append(unsupported.takeFirst());
  }
  int playlistFailures = 0;
  for (const QString& file : playlists) {
    std::string error;
    if (!appendPlaylistFile(file, &error)) {
      ++playlistFailures;
      statusBar()->showMessage(QString::fromStdString(error), 6000);
    }
  }

  // Pastas são varridas antes de entrar na lista: um item de pasta não tem o que tocar.
  int folders = 0;
  int ignored = 0;
  const QStringList files = expandAudioPaths(plain, &folders, &ignored);
  if (files.isEmpty()) {
    if (!playlists.isEmpty()) {
      if (playlistFailures == 0) setPlaylistVisible(true);
      return;
    }
    if (!unsupported.isEmpty()) {
      // Arrastar 200 arquivos não pode virar 200 avisos: em lote, filtra em silêncio.
      if (paths.size() == 1) {
        warnUnsupportedPath(unsupported.front());
      } else {
        statusBar()->showMessage(
            tr("%1 arquivo(s) não suportado(s) ignorado(s)").arg(unsupported.size()),
            6000);
      }
      return;
    }
    statusBar()->showMessage(
        folders > 0 ? tr("Nenhum arquivo de áudio nesta(s) pasta(s)")
                    : tr("Nada para adicionar"),
        6000);
    return;
  }

  std::vector<std::string> native;
  native.reserve(static_cast<std::size_t>(files.size()));
  for (const QString& path : files) native.push_back(path.toStdString());

  const std::vector<std::string> missing = missesFor(native);
  const std::size_t first = playlist_->addAll(native);
  playlistDirty_ = true;
  metadataTotal_ += missing.size();
  scanner_->enqueueAll(missing);
  updateMetadataStatus();
  rebuildPlaylist();
  startReading();

  // Ao importar mais de uma faixa, mostra a lista: é onde o usuário vai rearrumar.
  if (!playlistAutoShown_ && playlist_->size() > 1) {
    playlistAutoShown_ = true;
    setPlaylistVisible(true);
  }

  // Organizar a lista não deve começar a tocar: a primeira faixa só é carregada,
  // em pausa, para a janela já mostrar o que foi adicionado.
  QString note;
  if (folders > 0) {
    note = tr("%1 arquivo(s) de %2 pasta(s)").arg(files.size()).arg(folders);
  }
  ignored += unsupported.size();
  if (ignored > 0) {
    if (!note.isEmpty()) note += tr(" • ");
    note += tr("%1 ignorado(s)").arg(ignored);
  }

  if (first != wamp::Playlist::kNone && engine_->state() != wamp::PlaybackState::Playing &&
      !playlist_->hasCurrent()) {
    playlist_->setCurrent(first);
    openPath(QString::fromStdString(playlist_->at(first)), false);
    list_->setCurrentRow(static_cast<int>(first));
    const QString loaded = tr("Faixa carregada em pausa — Play para ouvir");
    statusBar()->showMessage(note.isEmpty() ? loaded : loaded + tr(" • ") + note, 6000);
  } else if (!note.isEmpty()) {
    statusBar()->showMessage(note, 6000);
  }
}

void MainWindow::openJumpToFile() {
  if (QApplication::activeModalWidget() != nullptr) return;  // não rouba foco de diálogo

  if (jumpDialog_ != nullptr) {
    jumpDialog_->raise();
    jumpDialog_->activateWindow();
    return;
  }
  if (playlist_->empty()) {
    statusBar()->showMessage(tr("A playlist está vazia"), 3000);
    return;
  }

  QVector<wamp::ui::JumpEntry> entries;
  entries.reserve(static_cast<int>(playlist_->size()));
  for (const std::string& path : playlist_->items()) {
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
  for (std::size_t i = 0; i < playlist_->size(); ++i) {
    if (playlist_->at(i) != native) continue;
    playIndex(i);
    return;
  }
}

void MainWindow::jumpQueue(const QString& path) {
  const std::string native = path.toStdString();
  for (std::size_t i = 0; i < playlist_->size(); ++i) {
    if (playlist_->at(i) != native) continue;
    enqueuePaths({path}, 0);
    updateNextUp();
    statusBar()->showMessage(tr("Enfileirada: %1").arg(baseName(native)), 3000);
    return;
  }
}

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
  if (playlist_->empty()) {
    statusBar()->showMessage(tr("Nada para mostrar: a playlist está vazia"), 3000);
    return;
  }
  std::size_t index = playlist_->hasCurrent() ? playlist_->currentIndex() : 0;
  if (QListWidgetItem* item = list_->currentItem(); item != nullptr && list_->currentRow() >= 0) {
    index = static_cast<std::size_t>(list_->currentRow());
  }
  openFileInfoAt(playlist_->items(), index);
}

void MainWindow::openFileInfoFor(const QString& path) {
  if (path.isEmpty()) return;
  const std::string native = path.toStdString();
  // Faixa que já está na playlist abre com << e >> andando por ela; faixa só da Biblioteca
  // abre sozinha, sem inventar uma playlist.
  std::vector<std::string> items = playlist_->items();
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
            markTrackDoNotMeasure(path);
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

  const bool current = playlist_->hasCurrent() && playlist_->at(playlist_->currentIndex()) == native;
  for (int row = 0; row < list_->count(); ++row) {
    QListWidgetItem* item = list_->item(row);
    if (item->data(Qt::UserRole).toString() != path) continue;
    item->setText(rowLabel(native, current));
  }
  if (current) {
    updateWindowTitle();
  }
  updateTray();
  statusBar()->showMessage(tr("Tags salvas"), 3000);
}

void MainWindow::newPlaylist() {
  if (playlist_->empty()) {
    statusBar()->showMessage(tr("A playlist já está vazia"), 3000);
    return;
  }
  const auto answer = QMessageBox::question(
      this, tr("Nova playlist"),
      QStringLiteral("Começar uma playlist nova? As %1 faixas atuais saem da lista "
                     "(os arquivos continuam no disco).")
          .arg(playlist_->size()),
      QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
  if (answer != QMessageBox::Yes) return;

  playlist_->clear();
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  statusBar()->showMessage(tr("Playlist nova"), 3000);
}

void MainWindow::addFolderDialog() {
  const QString dir = QFileDialog::getExistingDirectory(
      this, tr("Adicionar pasta"), QDir::homePath());
  if (dir.isEmpty()) return;
  addPaths(QStringList{dir});
}

void MainWindow::selectAllItems() {
  if (list_->count() == 0) return;
  list_->selectAll();
}

void MainWindow::selectNone() { list_->clearSelection(); }

void MainWindow::invertSelection() {
  const QList<QListWidgetItem*> selected = list_->selectedItems();
  const bool allSelected = selected.size() == list_->count();
  list_->clearSelection();
  if (allSelected) return;
  for (int row = 0; row < list_->count(); ++row) {
    QListWidgetItem* item = list_->item(row);
    if (!selected.contains(item)) item->setSelected(true);
  }
}

void MainWindow::cropSelected() {
  const QList<QListWidgetItem*> selected = list_->selectedItems();
  if (selected.isEmpty()) {
    statusBar()->showMessage(tr("Nada selecionado para manter"), 3000);
    return;
  }
  std::vector<std::string> keep;
  keep.reserve(static_cast<std::size_t>(selected.size()));
  for (int row = 0; row < list_->count(); ++row) {
    if (!list_->item(row)->isSelected()) continue;
    keep.push_back(playlist_->at(static_cast<std::size_t>(row)));
  }

  const std::string currentPath =
      playlist_->hasCurrent() ? playlist_->at(playlist_->currentIndex()) : std::string();
  auto position = [&keep](const std::string& path) {
    const auto it = std::find(keep.begin(), keep.end(), path);
    return it == keep.end() ? wamp::Playlist::kNone
                            : static_cast<std::size_t>(it - keep.begin());
  };
  playlist_->setItems(std::move(keep), position(currentPath));
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  statusBar()->showMessage(tr("Só a seleção ficou na playlist"), 3000);
}

void MainWindow::clearPlaylist() {
  if (playlist_->empty()) return;
  const auto answer = QMessageBox::question(
      this, tr("Limpar playlist"),
      tr("Remover as %1 faixas da playlist? (os arquivos não são apagados)")
          .arg(playlist_->size()),
      QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
  if (answer != QMessageBox::Yes) return;

  playlist_->clear();
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  statusBar()->showMessage(tr("Playlist limpa"), 3000);
}

void MainWindow::removeMissing() {
  const std::size_t removed = playlist_->removeMissingFiles();
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  if (removed == 0) {
    statusBar()->showMessage(tr("Todas as faixas existem no disco"), 4000);
  } else {
    statusBar()->showMessage(
        tr("%1 faixa(s) fora do disco removida(s) da lista").arg(removed), 5000);
  }
}

bool MainWindow::metadataReady() {
  if (scanner_ && scanner_->pending() > 0) {
    statusBar()->showMessage(
        tr("Aguarde a leitura das tags terminar para ordenar"), 5000);
    return false;
  }
  return true;
}

void MainWindow::sortPlaylist(int mode) {
  if (!metadataReady() || playlist_->size() < 2) return;

  const std::string currentPath =
      playlist_->hasCurrent() ? playlist_->at(playlist_->currentIndex()) : std::string();

  QCollator collator;
  collator.setNumericMode(true);
  collator.setCaseSensitivity(Qt::CaseInsensitive);

  auto keyFor = [this, mode](const std::string& path) -> QString {
    if (mode == 0) {
      const auto it = metadata_.find(path);
      if (it != metadata_.end() && !it->second.title.empty()) {
        return QString::fromStdString(it->second.title);
      }
      return QFileInfo(QString::fromStdString(path)).fileName();
    }
    if (mode == 1) return QFileInfo(QString::fromStdString(path)).fileName();
    return QString::fromStdString(path);
  };

  std::vector<std::string> items = playlist_->items();
  std::stable_sort(items.begin(), items.end(), [&](const std::string& a, const std::string& b) {
    const int order = collator.compare(keyFor(a), keyFor(b));
    if (order != 0) return order < 0;
    return collator.compare(QString::fromStdString(a), QString::fromStdString(b)) < 0;
  });

  std::size_t current = wamp::Playlist::kNone;
  if (!currentPath.empty()) {
    const auto it = std::find(items.begin(), items.end(), currentPath);
    if (it != items.end()) current = static_cast<std::size_t>(it - items.begin());
  }
  playlist_->setItems(std::move(items), current);
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  statusBar()->showMessage(tr("Playlist ordenada"), 3000);
}

void MainWindow::reverseList() {
  if (playlist_->size() < 2) return;
  playlist_->reverseOrder();
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  statusBar()->showMessage(tr("Ordem invertida"), 3000);
}

void MainWindow::shuffleList() {
  if (playlist_->size() < 2) return;
  playlist_->shuffleOrder();
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  statusBar()->showMessage(tr("Lista embaralhada"), 3000);
}

void MainWindow::playIndex(std::size_t index) {
  const std::size_t total = playlist_->size();
  if (index >= total) return;
  recordSkipIfEarly(index);
  // Pula as que não existem: no máximo uma volta na lista, para não girar para sempre.
  for (std::size_t tentativa = 0; tentativa < total; ++tentativa) {
    const std::size_t atual = (index + tentativa) % total;
    playlist_->setCurrent(atual);
    if (openPath(QString::fromStdString(playlist_->at(atual)))) {
      list_->setCurrentRow(static_cast<int>(atual));
      return;
    }
  }
  statusBar()->showMessage(tr("Nenhuma faixa desta lista pôde ser aberta"), 6000);
}

void MainWindow::playNext() {
  // A fila toca antes da playlist — e vale mesmo sem faixa atual (playlist vazia).
  while (!pathQueue_.empty()) {
    const QString next = QString::fromStdString(pathQueue_.front().path);
    pathQueue_.erase(pathQueue_.begin());
    refreshQueuePanel();
    maybeReplenishStation();
    if (openPath(next, true, false)) return;
    // Arquivo ausente: tenta a próxima da fila antes de cair na playlist.
  }
  if (!shuffle_ && playlist_->hasCurrent() && playlist_->isLast(playlist_->currentIndex())) {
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
  if (!pathQueue_.empty()) {
    nextUpPath_ = pathQueue_.front().path;
    nextUpFromQueue_ = true;
    engine_->setNextTrack(nextUpPath_);
    return;
  }

  if (playlist_->empty() || !playlist_->hasCurrent()) {
    engine_->setNextTrack(std::string());
    return;
  }

  const std::size_t index = nextTrackIndex();
  if (index != wamp::Playlist::kNone && index < playlist_->size()) {
    nextUpPath_ = playlist_->at(index);
    engine_->setNextTrack(nextUpPath_);
  } else {
    engine_->setNextTrack(std::string());
  }
}

void MainWindow::applyGaplessTrackChange(const QString& path) {
  const std::string native = path.toStdString();
  if (nextUpFromQueue_ && !pathQueue_.empty() && pathQueue_.front().path == native) {
    pathQueue_.erase(pathQueue_.begin());
    refreshQueuePanel();
    maybeReplenishStation();
  }

  std::size_t index = wamp::Playlist::kNone;
  for (std::size_t i = 0; i < playlist_->size(); ++i) {
    if (playlist_->at(i) == native) {
      index = i;
      break;
    }
  }
  if (index == wamp::Playlist::kNone) {
    // Faixa que não é da playlist (fila, rádio, arquivo avulso) emendada pelo gapless: não
    // entra na lista. Era o último furo do D-160 — a estação engordava a playlist sem que
    // ninguém a ouvisse pela lista (visto em 11/12: "AURORA - All Is Soft Inside" no fim).
    playlist_->setCurrent(wamp::Playlist::kNone);
    rebuildPlaylist();
    list_->clearSelection();
  } else {
    playlist_->setCurrent(index);
    rebuildPlaylist();
    list_->scrollToItem(list_->item(static_cast<int>(index)));
  }

  const wamp::TrackInfo track = engine_->track();
  if (!track.path.empty()) {
    metadata_[track.path] = track;
    setMissing(track.path, false);
    if (cache_) cache_->store(track);
    updateArtwork(track);
    beginScrobble(track);
  }
  scanner_->enqueue(native);
  updateNextUp();
  applyReplayGain(engine_->track());
  refresh();
}

std::size_t MainWindow::nextTrackIndex() {
  if (playlist_->empty()) return wamp::Playlist::kNone;
  // Sem sorteio e sem repetição, a última faixa é o fim: `nextIndex()` daria a volta.
  if (!shuffle_ && repeatMode_ == 0 && playlist_->isLast(playlist_->currentIndex())) {
    return wamp::Playlist::kNone;
  }
  if (shuffle_) return playlist_->shuffledNextIndex(shuffleLevel_);
  return playlist_->nextIndex();
}

void MainWindow::toggleTimeMode() {
  remaining_ = !remaining_;
  if (display_ != nullptr) display_->setShowRemaining(remaining_);
  saveSettings();
}

void MainWindow::setPlaylistFontSize(int px) {
  playlistFontPx_ = std::clamp(px, 9, 22);
  if (list_ == nullptr) return;
  QFont font = list_->font();
  font.setFamily(QStringLiteral("monospace"));
  font.setStyleHint(QFont::Monospace);
  font.setPixelSize(playlistFontPx_);
  list_->setFont(font);
  if (delegate_ != nullptr) rebuildPlaylist();
}

void MainWindow::jumpTracks(int delta) {
  if (playlist_ == nullptr || playlist_->empty()) return;
  const int size = static_cast<int>(playlist_->size());
  int current = playlist_->hasCurrent() ? static_cast<int>(playlist_->currentIndex()) : -1;
  int target = std::clamp(current + delta, 0, size - 1);
  playIndex(static_cast<std::size_t>(target));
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
  playlist_->add(path);
  playlistDirty_ = true;
  const std::size_t index = playlist_->size() - 1;
  playlist_->setCurrent(index);
  rebuildPlaylist();
  openPath(trimmed);
  statusBar()->showMessage(tr("Abrindo %1").arg(trimmed), 4000);
}

void MainWindow::focusPlaylist() {
  setPlaylistVisible(true);
}

void MainWindow::focusEqualizer() {
  openEqualizer();
}

void MainWindow::cycleWindows() {
  QList<QWidget*> windows;
  windows << this;
  if (!playlistIntegrated() && playlistWindow_ != nullptr && playlistWindow_->isVisible()) {
    windows << playlistWindow_;
  }
  if (eqDialog_ != nullptr && eqDialog_->isVisible()) windows << eqDialog_.get();
  if (windows.size() < 2) return;
  QWidget* active = QApplication::activeWindow();
  const int index = windows.indexOf(active);
  QWidget* next = windows[(index + 1) % windows.size()];
  next->raise();
  next->activateWindow();
}

void MainWindow::applyEasyMove(bool on) {
  easyMove_ = on;
  statusBar()->showMessage(on ? tr("Arrastar de qualquer ponto ligado")
                              : tr("Arrastar de qualquer ponto desligado"), 2500);
  saveSettings();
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
  if (shuffle_) playlist_->resetShuffle();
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

void MainWindow::buildTray() {
  if (AMPLIA_TEST_HOOK("AMPLIA_NO_TRAY")) {
    qInfo("amplia: agente desligado por AMPLIA_NO_TRAY");
    return;
  }
  if (!QSystemTrayIcon::isSystemTrayAvailable()) {
    // Sem observador de bandeja na sessão (SNI): o agente simplesmente não existe.
    qInfo("amplia: sem bandeja neste ambiente; o agente não foi criado");
    return;
  }

  QIcon icon = QIcon::fromTheme(QStringLiteral("io.github.cassiofiorin.Amplia"));
  if (icon.isNull()) icon = windowIcon();
  if (icon.isNull()) icon = QApplication::windowIcon();

  tray_ = std::make_unique<QSystemTrayIcon>(icon, this);
  tray_->setToolTip(QStringLiteral("Amplia"));

  trayMenu_ = std::make_unique<QMenu>();
  trayShowAction_ = trayMenu_->addAction(tr("Mostrar janela"));
  connect(trayShowAction_, &QAction::triggered, this, [this] {
    if (isVisible()) {
      hide();
    } else {
      show();
      raise();
      activateWindow();
    }
    updateTray();
  });

  trayMenu_->addSeparator();
  trayPlayAction_ = trayMenu_->addAction(tr("Reproduzir"));
  connect(trayPlayAction_, &QAction::triggered, this, &MainWindow::togglePlayPause);
  trayPrevAction_ = trayMenu_->addAction(tr("Anterior"));
  connect(trayPrevAction_, &QAction::triggered, this, &MainWindow::playPrevious);
  trayNextAction_ = trayMenu_->addAction(tr("Próxima"));
  connect(trayNextAction_, &QAction::triggered, this, &MainWindow::playNext);

  trayMenu_->addSeparator();
  trayShuffleAction_ = trayMenu_->addAction(tr("Aleatório"));
  trayShuffleAction_->setCheckable(true);
  connect(trayShuffleAction_, &QAction::toggled, this, [this](bool on) {
    if (on == shuffle_) return;
    toggleShuffle();
  });
  trayRepeatAction_ = trayMenu_->addAction(tr("Repetir"));
  trayRepeatAction_->setCheckable(true);
  connect(trayRepeatAction_, &QAction::toggled, this, [this](bool on) {
    if (on == repeatActive()) return;
    setRepeatMode(on ? 1 : 0);
  });

  trayMenu_->addSeparator();
  auto* quitAction = trayMenu_->addAction(QStringLiteral("Sair"));
  connect(quitAction, &QAction::triggered, this, [this] {
    quitting_ = true;
    close();
  });

  // O menu pode ficar minutos sem ser aberto: sincroniza na abertura, senão ele mostra o
  // aleatório/repetir de quando foi montado.
  connect(trayMenu_.get(), &QMenu::aboutToShow, this, [this] { updateTray(); });
  tray_->setContextMenu(trayMenu_.get());
  connect(tray_.get(), &QSystemTrayIcon::activated, this,
          [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger) {
              if (isVisible()) {
                hide();
              } else {
                show();
                raise();
                activateWindow();
              }
              updateTray();
            } else if (reason == QSystemTrayIcon::MiddleClick) {
              togglePlayPause();
            }
          });
  tray_->show();
  updateTray();
}

void MainWindow::updateTray() {
  if (tray_ == nullptr) return;
  const wamp::TrackInfo track = engine_->track();
  const wamp::PlaybackState state = engine_->state();
  const bool playing = state == wamp::PlaybackState::Playing;

  if (track.path.empty()) {
    tray_->setToolTip(QStringLiteral("Amplia"));
  } else {
    tray_->setToolTip(tr("%1\nAmplia — %2")
                          .arg(QString::fromStdString(track.displayTitle()),
                               playing ? QStringLiteral("tocando") : tr("em pausa")));
  }

  if (trayPlayAction_ != nullptr) {
    trayPlayAction_->setText(playing ? tr("Pausar") : tr("Reproduzir"));
  }
  if (trayShowAction_ != nullptr) {
    trayShowAction_->setText(isVisible() ? tr("Ocultar janela")
                                         : tr("Mostrar janela"));
  }
  if (trayShuffleAction_ != nullptr && trayShuffleAction_->isChecked() != shuffle_) {
    QSignalBlocker block(trayShuffleAction_);
    trayShuffleAction_->setChecked(shuffle_);
  }
  if (trayRepeatAction_ != nullptr && trayRepeatAction_->isChecked() != repeatActive()) {
    QSignalBlocker block(trayRepeatAction_);
    trayRepeatAction_->setChecked(repeatActive());
  }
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

void MainWindow::applyVisualSettings() {
  if (visualTimer_ == nullptr) return;
  visualTimer_->setInterval(1000 / std::max(10, std::min(60, visualFps_)));
  if (visualEnabled_) {
    visualTimer_->start();
  } else {
    visualTimer_->stop();
    display_->setVisual(wamp::AudioAnalyzer::Frame{});
  }
}

void MainWindow::calibrateVisual(PreferencesDialog* dialog) {
  if (display_ == nullptr) return;

  // Mede o custo real de desenhar o painel: alimenta um analisador local com um tom e
  // desenha o painel de verdade num pixmap, quadro a quadro. O primeiro segundo é descartado
  // (cache de fonte e primeira pintura não representam o regime).
  constexpr double kSeconds = 10.0;
  constexpr double kWarmup = 1.0;

  QProgressDialog progress(tr("Calibrando o visualizador…"), tr("Cancelar"),
                           0, 100, this);
  progress.setWindowTitle(tr("Calibração"));
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  progress.setValue(0);

  wamp::AudioAnalyzer analyzer;
  std::vector<float> chunk(1024 * 2);
  QPixmap target(display_->size());
  QElapsedTimer wall;
  wall.start();
  std::vector<double> costs;
  double phase = 0.0;
  bool cancelled = false;

  while (true) {
    const double elapsed = wall.nsecsElapsed() / 1e9;
    if (elapsed >= kSeconds) break;
    if (progress.wasCanceled()) {
      cancelled = true;
      break;
    }
    progress.setValue(static_cast<int>(elapsed / kSeconds * 100.0));
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

    for (std::size_t i = 0; i < chunk.size() / 2; ++i) {
      const float sample = static_cast<float>(std::sin(phase));
      phase += 2.0 * M_PI * 1000.0 / 48000.0;
      chunk[i * 2] = sample;
      chunk[i * 2 + 1] = sample * 0.7f;
    }
    analyzer.push(chunk.data(), 1024, 2);
    display_->setVisual(analyzer.analyze(1.0 / std::max(10, visualFps_), 0));

    QElapsedTimer frame;
    frame.start();
    target.fill(Qt::transparent);
    display_->render(&target);
    const double ms = frame.nsecsElapsed() / 1e6;
    if (elapsed >= kWarmup) costs.push_back(ms);
  }
  display_->setVisual(wamp::AudioAnalyzer::Frame{});
  progress.close();

  if (cancelled || costs.empty()) {
    if (dialog != nullptr) dialog->setCalibrationResult(visualFps_, 0.0);
    return;
  }

  std::sort(costs.begin(), costs.end());
  const double p95 = costs[static_cast<std::size_t>(0.95 * (costs.size() - 1))];
  // 40% de folga: o desenho pode ocupar no máximo 60% do orçamento de um quadro.
  const int fps = std::clamp(static_cast<int>(std::floor(600.0 / std::max(0.05, p95))), 10, 60);
  const double cpu = p95 * fps / 10.0;
  if (AMPLIA_TEST_HOOK("AMPLIA_CALIBRATE_LOG")) {
    qInfo("calibracao: p95=%.2f ms fps=%d cpu=%.1f%% (%zu amostras)", p95, fps, cpu, costs.size());
  }
  if (dialog != nullptr) dialog->setCalibrationResult(fps, p95);
}

void MainWindow::updateVisual() {
  if (engine_ == nullptr || display_ == nullptr) return;
  if (!visualEnabled_ || !isVisible() || isMinimized()) {
    visualLast_ = std::chrono::steady_clock::now();
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  const double dt = std::chrono::duration<double>(now - visualLast_).count();
  visualLast_ = now;
  const wamp::PlaybackState state = engine_->state();

  if (state == wamp::PlaybackState::Playing) {
    const std::int64_t latency = engine_->analyzerLatencyFrames();
    lastVisual_ = engine_->analyzer().analyze(dt, latency);
    haveVisual_ = true;
    display_->setVisual(lastVisual_);
    if (qEnvironmentVariableIsSet("AMPLIA_VISUAL_LOG")) {
      static int tick = 0;
      if (++tick % 20 == 0) {
        qInfo("visual: atraso=%lld frames (%.0f ms)", static_cast<long long>(latency),
              latency * 1000.0 / 48000.0);
      }
    }
    return;
  }

  // Pausa: congela o quadro. A música vai continuar dali a instantes, e um decaimento daria
  // a impressão falsa de que a faixa acabou.
  if (state == wamp::PlaybackState::Paused) {
    display_->setVisual(haveVisual_ ? lastVisual_ : wamp::AudioAnalyzer::Frame{});
    return;
  }

  // Stop (ou fim da faixa): desvanece o quadro em ~0,25 s. Corte seco parece pane; a queda
  // suave é a transição real de um VU analógico.
  if (!haveVisual_) {
    display_->setVisual(wamp::AudioAnalyzer::Frame{});
    return;
  }
  const auto fall = static_cast<float>(std::exp(-std::max(0.0, dt) / 0.25));
  float loudest = 0.0f;
  for (std::size_t i = 0; i < lastVisual_.bands.size(); ++i) {
    lastVisual_.bands[i] *= fall;
    lastVisual_.peaks[i] *= fall;
    loudest = std::max(loudest, lastVisual_.bands[i]);
  }
  lastVisual_.levelL *= fall;
  lastVisual_.levelR *= fall;
  lastVisual_.peakL *= fall;
  lastVisual_.peakR *= fall;
  if (loudest < 0.01f && lastVisual_.levelL < 0.01f && lastVisual_.levelR < 0.01f) {
    haveVisual_ = false;
    display_->setVisual(wamp::AudioAnalyzer::Frame{});
  } else {
    display_->setVisual(lastVisual_);
  }
}

void MainWindow::applyEqualizer() {
  if (!eqDialog_) return;
  engine_->setEqualizerEnabled(eqDialog_->enabled());
  engine_->setEqualizerBands(eqDialog_->bands());
  engine_->setEqualizerPreamp(eqDialog_->preamp());
  // Arrastar um slider dispara muitos valores: grava a INI só quando a mão para.
  if (eqSaveTimer_ != nullptr) eqSaveTimer_->start();
}

void MainWindow::loadEqualizer() {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  replayGainMode_ = std::clamp(settings.value(QStringLiteral("replaygain/mode"), 0).toInt(), 0, 2);
  visualEnabled_ = settings.value(QStringLiteral("visual/enabled"), true).toBool();
  visualFps_ = std::clamp(settings.value(QStringLiteral("visual/fps"), 15).toInt(), 10, 60);
  visualCostP95Ms_ = settings.value(QStringLiteral("visual/fpsCostP95Ms"), 0.0).toDouble();
  visualCpuPercent_ = settings.value(QStringLiteral("visual/fpsCpuPercent"), 0.0).toDouble();
  const bool enabled = settings.value(QStringLiteral("eq/enabled"), false).toBool();
  const double preamp = settings.value(QStringLiteral("eq/preamp"), 0.0).toDouble();
  std::array<double, wamp::Equalizer::kBands> bands{};
  for (int band = 0; band < wamp::Equalizer::kBands; ++band) {
    bands[static_cast<std::size_t>(band)] =
        settings.value(QStringLiteral("eq/band%1").arg(band), 0.0).toDouble();
  }
  engine_->setEqualizerEnabled(enabled);
  engine_->setEqualizerBands(bands);
  engine_->setEqualizerPreamp(preamp);
  applyVisualSettings();
}

void MainWindow::saveEqualizer() {
  if (!eqDialog_) return;
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("eq/enabled"), eqDialog_->enabled());
  settings.setValue(QStringLiteral("eq/preamp"), eqDialog_->preamp());
  settings.setValue(QStringLiteral("eq/name"), eqDialog_->presetName());
  const std::array<double, wamp::Equalizer::kBands> bands = eqDialog_->bands();
  for (int band = 0; band < wamp::Equalizer::kBands; ++band) {
    settings.setValue(QStringLiteral("eq/band%1").arg(band), bands[static_cast<std::size_t>(band)]);
  }
  settings.sync();
}

void MainWindow::exportSharedAnalyses() {
  if (cache_ == nullptr) return;
  // Escopo: a biblioteca inteira, ou o artista que estiver filtrado na Biblioteca. O filtro é
  // o que o usuário já vê na tela — pedir para digitar de novo o mesmo nome seria hostil.
  QString artist;
  if (library_ != nullptr && !library_->artistFilter().isEmpty()) {
    const auto answer = QMessageBox::question(
        this, tr("Exportar análises"),
        tr("Exportar só as faixas de %1, ou a biblioteca inteira?").arg(library_->artistFilter()),
        tr("Só este artista"), tr("Biblioteca inteira"), QString(), 1);
    if (answer == 0) artist = library_->artistFilter();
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
  refreshLibrary();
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
  refreshLibrary();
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
  refreshLibrary();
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
    if (library_ != nullptr) library_->setAnalysisRunning(true);
    refreshLibrary();
  });
  connect(dialog, &wamp::ui::BatchAnalysisDialog::finished, this, [this](int, int, int) {
    analysisRunning_ = false;
    if (library_ != nullptr) library_->setAnalysisRunning(false);
    refreshLibrary();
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
                           playlistMode_, xwaylandOn, libraryReopen_, scrobble,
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
  libraryReopen_ = dialog.libraryReopen();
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

  if (dialog.playlistMode() != playlistMode_) setPlaylistMode(dialog.playlistMode());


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
  playlist_->resetShuffle();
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

void MainWindow::playPrevious() {
  if (playlist_->empty()) return;
  if (engine_->positionMs() > 3000) {
    engine_->seek(0);
    return;
  }
  if (shuffle_) {
    // Com sorteio ligado, "anterior" anda no que você ouviu, não na ordem da lista — que é
    // justamente o que o sorteio embaralhou.
    const std::size_t previous = playlist_->shuffledPreviousIndex();
    if (previous != wamp::Playlist::kNone) {
      playlist_->dropLastShufflePlay();
      playIndex(previous);
      return;
    }
  }
  playIndex(playlist_->previousIndex());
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
  if (!pathQueue_.empty()) {
    const std::string next = pathQueue_.front().path;
    pathQueue_.erase(pathQueue_.begin());
    nextUpFromQueue_ = false;
    refreshQueuePanel();
    maybeReplenishStation();
    if (openPath(QString::fromStdString(next), true, false)) return;
  }
  if (playlist_->empty()) return;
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
      if (!pathQueue_.empty()) pathQueue_.erase(pathQueue_.begin());
      nextUpFromQueue_ = false;
      refreshQueuePanel();
      maybeReplenishStation();
    }
    if (!openPath(next, true, !fromQueue)) {
      // Faixa da fila/nova não abriu (arquivo ausente): segue adiante pela lista.
      playIndex(nextTrackIndex());
    }
    return;
  }
  statusBar()->showMessage(tr("Fim da playlist"), 3000);
}

void MainWindow::toggleQueue(int row) {
  if (row < 0 || static_cast<std::size_t>(row) >= playlist_->size()) return;
  const std::string path = playlist_->at(static_cast<std::size_t>(row));
  // Mesma tecla, dois sentidos: quem já está na fila sai dela.
  for (auto it = pathQueue_.begin(); it != pathQueue_.end(); ++it) {
    if (it->path == path) {
      pathQueue_.erase(it);
      refreshQueuePanel();
      maybeReplenishStation();
      updateNextUp();
      statusBar()->showMessage(tr("Tirada da fila"), 2000);
      return;
    }
  }
  enqueuePaths({QString::fromStdString(path)}, 0);
  updateNextUp();
}

void MainWindow::removeDuplicatePlaylistRows() {
  // Conta antes de mexer: a confirmação precisa do número, e depois da limpeza ele não existe.
  std::set<std::string> seen;
  std::size_t repeats = 0;
  for (const std::string& path : playlist_->items()) {
    if (!seen.insert(path).second) ++repeats;
  }
  if (repeats == 0) {
    statusBar()->showMessage(tr("Nenhuma faixa repetida na playlist"), 4000);
    return;
  }
  QMessageBox box(this);
  box.setIcon(QMessageBox::Question);
  box.setWindowTitle(tr("Remover faixas repetidas"));
  box.setText(tr("%1 linha(s) repetida(s) serão removidas. A primeira ocorrência de cada "
                 "faixa fica, e a faixa tocando não se perde.")
                  .arg(repeats));
  QPushButton* confirm = box.addButton(tr("Remover"), QMessageBox::AcceptRole);
  box.addButton(tr("Cancelar"), QMessageBox::RejectRole);
  box.exec();
  if (box.clickedButton() != confirm) return;

  const std::size_t removed = playlist_->removeDuplicates();
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
  refresh();
  statusBar()->showMessage(tr("%1 linha(s) repetida(s) removida(s)").arg(removed), 4000);
}

void MainWindow::showListMenu(const QPoint& globalPos) {
  QListWidgetItem* item = list_->currentItem();
  if (item == nullptr) return;
  const int row = list_->row(item);

  QMenu menu(this);
  QAction* play = menu.addAction(tr("Reproduzir"));
  const std::string rowPath = playlist_->at(static_cast<std::size_t>(row));
  const bool queued = std::any_of(pathQueue_.begin(), pathQueue_.end(),
                                  [&rowPath](const QueueEntry& entry) { return entry.path == rowPath; });
  QAction* queue = menu.addAction(queued ? tr("Tirar da fila")
                                         : tr("Enfileirar (Alt+clique esquerdo)"));
  menu.addSeparator();
  // Mesmo texto do menu da fila e da Biblioteca, para cair na mesma tradução.
  QAction* tagInfo = menu.addAction(tr("Ver tag (Alt+3)"));
  QAction* remove = menu.addAction(tr("Remover da playlist"));
  QAction* dedupe = menu.addAction(tr("Remover faixas repetidas"));

  QAction* chosen = menu.exec(globalPos);
  if (chosen == nullptr) return;
  if (chosen == play) {
    playIndex(row);
  } else if (chosen == queue) {
    toggleQueue(row);
  } else if (chosen == tagInfo) {
    const auto& items = playlist_->items();
    if (static_cast<std::size_t>(row) < items.size()) {
      openFileInfoFor(QString::fromStdString(items[static_cast<std::size_t>(row)]));
    }
  } else if (chosen == remove) {
    playlist_->removeAt(static_cast<std::size_t>(row));
    playlistDirty_ = true;
    rebuildPlaylist();
    updateNextUp();
  } else if (chosen == dedupe) {
    removeDuplicatePlaylistRows();
  }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
  if (watched == queueList_ && event->type() == QEvent::KeyPress) {
    auto* key = static_cast<QKeyEvent*>(event);
    if ((key->key() == Qt::Key_Delete || key->key() == Qt::Key_Backspace) &&
        queueList_->currentRow() >= 0) {
      rejectQueuedItem(static_cast<std::size_t>(queueList_->currentRow()));
      return true;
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
  const bool playlistMoved = playlistWindow_ != nullptr && watched == playlistWindow_;
  const bool libraryMoved = library_ != nullptr && watched == library_.get();
  if ((playlistMoved || libraryMoved) &&
      (event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
    scheduleSettingsSave();
  }
  if (playlistWindow_ != nullptr && watched == playlistWindow_ &&
      event->type() == QEvent::Close) {
    playlistButton_->setChecked(false);
    saveSettings();
  }
  if (list_ != nullptr && watched == list_->viewport() &&
      event->type() == QEvent::MouseButtonPress) {
    auto* mouse = static_cast<QMouseEvent*>(event);
    const bool alt = mouse->modifiers() & Qt::AltModifier;
    if (mouse->button() == Qt::LeftButton && alt) {
      QListWidgetItem* item = list_->itemAt(mouse->position().toPoint());
      if (item != nullptr) {
        // Alt+clique esquerdo enfileira (de novo, tira da fila), como no JTFE do Winamp.
        // Chegou a remover a faixa por um dia, e remover sem aviso ao lado de enfileirar é
        // um risco alto demais para um modificador: quem remove é `Delete` ou o menu (D-166).
        toggleQueue(list_->row(item));
        return true;
      }
    }
    if (mouse->button() == Qt::RightButton) {
      QListWidgetItem* item = list_->itemAt(mouse->position().toPoint());
      if (item != nullptr) {
        list_->setCurrentItem(item);
        showListMenu(mouse->globalPosition().toPoint());
        return true;
      }
    }
  }

  // Arrastar arquivos sobre a **fila**: enfileira (origem 1 = biblioteca), sem tocar.
  if (queueList_ != nullptr && watched == queueList_->viewport() &&
      event->type() == QEvent::MouseButtonPress) {
    auto* mouse = static_cast<QMouseEvent*>(event);
    // Alt+clique numa linha da fila tira a faixa da fila (o gesto simétrico do Alt+clique
    // na playlist, que enfileira). Sem modificador, o clique só seleciona.
    if (mouse->button() == Qt::LeftButton && (mouse->modifiers() & Qt::AltModifier)) {
      QListWidgetItem* item = queueList_->itemAt(mouse->position().toPoint());
      if (item != nullptr) {
        rejectQueuedItem(static_cast<std::size_t>(queueList_->row(item)));
        return true;
      }
    }
  }
  if (queueList_ != nullptr && watched == queueList_->viewport()) {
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
      const QModelIndex index = queueList_->indexAt(drop->position().toPoint());
      const int at = index.isValid() ? index.row() : static_cast<int>(pathQueue_.size());
      if (drop->mimeData()->hasFormat(kMimeQueueRows)) {
        drop->setDropAction(Qt::MoveAction);
        drop->accept();
        moveQueueRows(decodeRows(drop->mimeData()->data(kMimeQueueRows)), at);
        // A view ainda mexe nas linhas ao fim do arrasto; repovoar depois dela deixa a
        // fila coerente com o vetor na hora, sem esperar o próximo evento.
        QTimer::singleShot(0, this, [this] { refreshQueuePanel(); });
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
        enqueuePathsAt(paths, origin, at);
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
  if (list_ != nullptr && watched == list_->viewport()) {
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
      const QModelIndex index = list_->indexAt(drop->position().toPoint());
      const int at = index.isValid() ? index.row() : static_cast<int>(list_->count());
      if (drop->mimeData()->hasFormat(kMimePlaylistRows)) {
        drop->setDropAction(Qt::MoveAction);
        drop->accept();
        movePlaylistRows(decodeRows(drop->mimeData()->data(kMimePlaylistRows)), at);
        QTimer::singleShot(0, this, [this] {
          rebuildPlaylist();
          updateNextUp();
        });
        return true;
      }
      if (drop->mimeData()->hasFormat(kMimeQueueRows)) {
        // Da fila para a playlist: as faixas entram onde foram soltas e saem da fila.
        const QList<int> rows = decodeRows(drop->mimeData()->data(kMimeQueueRows));
        QStringList paths;
        for (int row : rows) {
          if (row >= 0 && static_cast<std::size_t>(row) < pathQueue_.size()) {
            paths << QString::fromStdString(pathQueue_[static_cast<std::size_t>(row)].path);
          }
        }
        if (!paths.isEmpty()) {
          drop->setDropAction(Qt::MoveAction);
          drop->accept();
          for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
            if (*it >= 0 && static_cast<std::size_t>(*it) < pathQueue_.size()) {
              pathQueue_.erase(pathQueue_.begin() + *it);
            }
          }
          refreshQueuePanel();
          insertDroppedAt(paths, at);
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
        insertDroppedAt(paths, at);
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
  if (list_ != nullptr && watched == list_ && event->type() == QEvent::ShortcutOverride) {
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
  if (list_ != nullptr && watched == list_ && event->type() == QEvent::KeyPress) {
    auto* key = static_cast<QKeyEvent*>(event);
    if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
      const int row = list_->currentRow();
      if (row >= 0) {
        playIndex(static_cast<std::size_t>(row));
        return true;
      }
    }
    if (key->key() == Qt::Key_Delete) {
      removeSelected();
      return true;
    }
    if (key->key() == Qt::Key_Space) {
      if (playlist_->hasCurrent()) {
        const int row = static_cast<int>(playlist_->currentIndex());
        if (QListWidgetItem* item = list_->item(row)) list_->scrollToItem(item);
      }
      return true;
    }
    if (key->key() == Qt::Key_A && key->modifiers().testFlag(Qt::ControlModifier)) {
      list_->selectAll();
      return true;
    }
  }
  return QMainWindow::eventFilter(watched, event);
}

void MainWindow::schedulePendingPlaylistOpen() {
  // O showEvent pode acontecer antes de loadSettings() (a janela é mapeada durante a
  // construção, dependendo do ambiente), então o agendamento é idempotente e chamado dos
  // dois lados. Sem isso, abrir com a playlist ligada não abria a playlist.
  if (!pendingPlaylistVisible_ || playlistShowScheduled_) return;
  playlistShowScheduled_ = true;
  // O atraso existe para o KWin receber o xdg_toplevel.set_parent da janela externa, que
  // só é enviado quando a principal já foi mapeada. Com a playlist integrada não há janela
  // nenhuma para subordinar (e em X11 o pedido de parentesco não depende do mapeamento).
  const int defaultDelay = (playlistIntegrated() || windowPositionSupported()) ? 0 : 200;
  const int delay = AMPLIA_TEST_HOOK("AMPLIA_PLAYLIST_DELAY_MS")
                        ? qEnvironmentVariableIntValue("AMPLIA_PLAYLIST_DELAY_MS")
                        : defaultDelay;
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("janelas: abrindo playlist com atraso de %d ms (modo=%s)", delay,
          qPrintable(playlistMode_));
  }
  QTimer::singleShot(delay, this, [this] {
    pendingPlaylistVisible_ = false;
    setPlaylistVisible(true);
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
          event->size().height(), playlistOpen_ ? 1 : 0, qPrintable(playlistMode_),
          minimumHeight());
  }
  // Sem a playlist não existe quem absorva altura: esticar a janela deixaria um vão morto
  // embaixo do transporte. A altura é a do bloco compacto (o mesmo critério do Winamp,
  // cuja janela principal não é redimensionável).
  if (!playlistOpen_ && playlistIntegrated() && std::abs(height() - compactHeight_) > 1) {
    if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) qInfo("clamp: volta ao compacto");
    resize(width(), compactHeight_);
    return;
  }
  // Lista integrada e aberta: o piso é o DOBRO do compacto. Um pedido de resize vindo de
  // fora do layout (compositor, troca de dono do painel) não pode espremer display e
  // transporte — reasserção aqui, porque `setMinimumHeight` sozinho não segura o pedido.
  if (playlistOpen_ && playlistIntegrated()) {
    const int floorHeight = compactHeight_ * 2;
    if (height() < floorHeight) {
      const int target = std::max(floorHeight, compactHeight_ + integratedHeight_);
      if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
        qInfo("piso: %d < %d, voltando para %d", height(), floorHeight, target);
      }
      resize(width(), target);
      return;
    }
    // Esticou de propósito: lembra a altura para a próxima sessão.
    if (height() > compactHeight_ + integratedHeight_) {
      integratedHeight_ = std::clamp(height() - compactHeight_, 160, 900);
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
  playlistOpenAtExit_ = playlistOpen_;
  if (playlistWindow_ != nullptr && !playlistIntegrated()) playlistWindow_->close();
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

void MainWindow::loadSettings() {
  // A INI pode guardar token do ListenBrainz e session key do Last.fm: garante 600 mesmo
  // para arquivos criados por versões anteriores.
  if (QFile::exists(settingsFile())) {
    QFile::setPermissions(settingsFile(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  }
  QSettings settings(settingsFile(), QSettings::IniFormat);
  shuffle_ = settings.value(QStringLiteral("play/shuffle"), false).toBool();
  restartOnPlay_ = settings.value(QStringLiteral("play/restartOnPlay"), true).toBool();
  restartOnPlay_ = settings.value(QStringLiteral("play/restartOnPlay"), true).toBool();
  repeatMode_ = std::clamp(settings.value(QStringLiteral("play/repeatMode"),
                                          settings.value(QStringLiteral("play/repeat"), false).toBool() ? 1 : 0)
                               .toInt(),
                           0, 2);
  closeToTray_ = settings.value(QStringLiteral("window/closeToTray"), false).toBool();
  showPath_ = settings.value(QStringLiteral("playlist/showPath"), false).toBool();
  if (showPathAction_ != nullptr) {
    QSignalBlocker block(showPathAction_);
    showPathAction_->setChecked(showPath_);
  }
  shuffleLevel_ = std::clamp(settings.value(QStringLiteral("play/shuffleLevel"), 50).toInt(), 0, 100) / 100.0;
  const int volume = std::clamp(settings.value(QStringLiteral("play/volume"), 80).toInt(), 0, 100);
  remaining_ = settings.value(QStringLiteral("play/remaining"), false).toBool();
  libraryReopen_ = settings.value(QStringLiteral("library/reopen"), false).toBool();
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
  seedBlend_ = std::clamp(settings.value(QStringLiteral("radio/seedBlend"), 0).toInt(), 0, 100);

  easyMove_ = settings.value(QStringLiteral("window/easyMove"), false).toBool();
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

  playlistMode_ = settings.value(QStringLiteral("playlist/mode"), QStringLiteral("integrada"))
                      .toString();
  // A chave é window/panelHeight (é o que saveSettings grava); integratedHeight é o nome
  // antigo e fica como leitura de migração.
  // Altura da lista quando o usuário estica a janela com ela aberta: lembrada entre
  // sessões, com piso no tamanho padrão (menos que isso não mostra a lista).
  integratedHeight_ =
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
    if (playlistVisibleSaved && playlistMode_ == QLatin1String("integrada")) {
      targetHeight = compactHeight_ + integratedHeight_;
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
      if (playlistVisibleSaved && playlistMode_ == QLatin1String("integrada")) {
        QScreen* screen = QGuiApplication::screenAt(targetRect.center());
        if (screen == nullptr) screen = QGuiApplication::primaryScreen();
        if (screen != nullptr) {
          const QRect available = screen->availableGeometry();
          const int room = available.bottom() - targetRect.top() + 1;
          if (room >= compactHeight_ + kPlaylistHeight &&
              targetRect.height() > room) {
            integratedHeight_ =
                std::clamp(room - compactHeight_, kPlaylistHeight, 900);
            targetHeight = compactHeight_ + integratedHeight_;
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
  applyPlaylistMode();

  const int playlistW = settings.value(QStringLiteral("window/playlistWidth"), 440).toInt();
  const int playlistH = settings.value(QStringLiteral("window/playlistHeight"), 400).toInt();
  if (playlistWindow_ != nullptr) {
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
        if (dpr < 1.0 || dpr > 4.0) dpr = screenDprFor(playlistWindow_);
        savedPlaylistRect = scaleRect(savedPlaylistRect, 1.0 / dpr);
      }
      const QByteArray savedPlaylistGeometry =
          settings.value(QStringLiteral("window/playlistGeometry")).toByteArray();
      const QRect playlistRect = keepOnScreen(savedPlaylistRect);
      if (playlistRect.isValid()) {
        wamp::ui::prepareAuxiliaryChrome(playlistWindow_);
        playlistWindow_->resize(playlistRect.size());
        applyNativeWindowRect(playlistWindow_, playlistRect);
      } else if (!savedPlaylistGeometry.isEmpty()) {
        // Migração: o blob antigo já foi salvo com o chrome dos 30 px; preparar o chrome
        // antes do restore evita somar a barra de novo a cada abertura.
        wamp::ui::prepareAuxiliaryChrome(playlistWindow_);
        playlistWindow_->restoreGeometry(savedPlaylistGeometry);
      } else {
        playlistWindow_->resize(playlistW, playlistH);
      }
#else
      const QByteArray savedPlaylistGeometry =
          settings.value(QStringLiteral("window/playlistGeometry")).toByteArray();
      if (!savedPlaylistGeometry.isEmpty()) {
        playlistWindow_->restoreGeometry(savedPlaylistGeometry);
      } else {
        playlistWindow_->resize(playlistW, playlistH);
      }
#endif
    } else {
      playlistWindow_->resize(playlistW, playlistH);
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
    pendingPlaylistVisible_ = true;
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
      playlist_->addAll(paths);
      rebuildPlaylist();

      const int current = settings.value(QStringLiteral("playlist/current"), -1).toInt();
      if (current >= 0 && current < static_cast<int>(playlist_->size())) {
        playlist_->setCurrent(static_cast<std::size_t>(current));
        openPath(QString::fromStdString(playlist_->at(static_cast<std::size_t>(current))),
                 false);
        list_->setCurrentRow(current);
        statusBar()->showMessage(
            tr("Sessão anterior: %1 faixa(s) — Play para continuar")
                .arg(playlist_->size()),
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
        pathQueue_.clear();
        for (const QJsonValue& value : queueDoc.array()) {
          const QJsonObject row = value.toObject();
          const QString path = row.value(QStringLiteral("path")).toString();
          if (path.isEmpty()) continue;
          const int origin = std::clamp(row.value(QStringLiteral("origin")).toInt(0), 0, 2);
          pathQueue_.push_back({path.toStdString(), origin,
                                row.value(QStringLiteral("seed")).toString().toStdString()});
        }
        refreshQueuePanel();
      }
      // Restaurar a fila sem restaurar "de onde ela vem" deixaria a estação órfã: as
      // entradas têm origem 2, mas ninguém saberia repor. O tipo e a semente vêm da INI.
      const QString kind = settings.value(QStringLiteral("station/kind")).toString();
      bool hasStationRows = false;
      for (const QueueEntry& entry : pathQueue_) {
        if (entry.origin == 2) {
          hasStationRows = true;
          break;
        }
      }
      if (hasStationRows || !kind.isEmpty()) {
        stationRunning_ = true;
        stationHumor_ = kind == QStringLiteral("humor");
        stationSeedPath_ = settings.value(QStringLiteral("station/seed")).toString();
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
  settings.setValue(QStringLiteral("playlist/fontPx"), playlistFontPx_);
  settings.setValue(QStringLiteral("radio/seedBlend"), seedBlend_);
  settings.setValue(QStringLiteral("ui/queueVisible"),
                    queuePanel_ != nullptr && queuePanel_->isVisible());
  if (split_ != nullptr) {
    const QList<int> sizes = split_->sizes();
    QStringList parts;
    parts.reserve(sizes.size());
    for (int size : sizes) parts << QString::number(size);
    settings.setValue(QStringLiteral("playlist/queueSplit"), parts);
  }
  settings.setValue(QStringLiteral("window/easyMove"), easyMove_);
  if (playlistWindow_ != nullptr && playlistWindow_->isVisible() &&
      !playlistWindow_->isMinimized() && !playlistWindow_->isMaximized()) {
    settings.setValue(QStringLiteral("window/playlistWidth"), playlistWindow_->width());
    settings.setValue(QStringLiteral("window/playlistHeight"), playlistWindow_->height());
  }
  const bool playlistOpen = closing_ ? playlistOpenAtExit_ : playlistOpen_;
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
    if (playlistIntegrated() && playlistOpen_ && height() > compactHeight_) {
      integratedHeight_ = std::clamp(height() - compactHeight_, 160, 900);
    }
    // Tamanho vale em qualquer plataforma; só a posição depende do X11.
    settings.setValue(QStringLiteral("window/compactHeight"), compactHeight_);
    settings.setValue(QStringLiteral("window/size"), size());
    settings.setValue(QStringLiteral("window/panelHeight"), integratedHeight_);
  }
  // Biblioteca não é "tamanho da janela principal": as preferências precisam sobreviver
  // mesmo quando o app é fechado com a principal maximizada ou em tela cheia.
  settings.setValue(QStringLiteral("library/reopen"), libraryReopen_);
  // Sem esta chave o "lembrar estado" não tinha o que lembrar: a abertura seguinte nunca
  // encontrava a Biblioteca marcada como visível.
  settings.setValue(QStringLiteral("library/visible"),
                    library_ != nullptr && library_->isVisible());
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
    if (playlistWindow_ != nullptr && playlistWindow_->property("ampliaAuxChrome").toBool() &&
        playlistWindow_->isVisible() && !playlistWindow_->isMinimized() &&
        !playlistWindow_->isMaximized()) {
      const QRect rect = nativeWindowRect(reinterpret_cast<HWND>(playlistWindow_->winId()));
      if (rect.isValid()) {
        settings.setValue(QStringLiteral("window/playlistRect"),
                          nativeToLogical(playlistWindow_, rect));
        settings.setValue(QStringLiteral("window/playlistRectVersion"), 2);
      }
    }
    if (library_ != nullptr && library_->property("ampliaAuxChrome").toBool() &&
        library_->isVisible() && !library_->isMinimized() && !library_->isMaximized()) {
      const QRect rect = nativeWindowRect(reinterpret_cast<HWND>(library_->winId()));
      if (rect.isValid()) {
        settings.setValue(QStringLiteral("window/libraryRect"),
                          nativeToLogical(library_.get(), rect));
        settings.setValue(QStringLiteral("window/libraryRectVersion"), 2);
        settings.setValue(QStringLiteral("window/libraryWidth"), library_->width());
        settings.setValue(QStringLiteral("window/libraryHeight"), library_->height());
      }
    }
#else
    if (playlistWindow_ != nullptr && playlistOpen) {
      settings.setValue(QStringLiteral("window/playlistGeometry"),
                        playlistWindow_->saveGeometry());
    }
    if (library_ != nullptr && library_->isVisible()) {
      settings.setValue(QStringLiteral("window/libraryGeometry"), library_->saveGeometry());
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
  settings.setValue(QStringLiteral("playlist/mode"), playlistMode_);
  settings.setValue(QStringLiteral("window/integratedHeight"), integratedHeight_);
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_CLOSE")) {
    qInfo("saveSettings: playlistOpen=%d", playlistOpen ? 1 : 0);
  }
  settings.setValue(QStringLiteral("playlist/showPath"), showPath_);
  // Sessão: a próxima abertura devolve a lista e a faixa atual (carregada em pausa).
  // Mas quando o app foi aberto com arquivos na linha de comando, a lista em memória começa
  // do zero: gravar isso apagaria a sessão anterior. Só grava se ela foi restaurada ou se o
  // usuário mexeu na lista durante esta execução.
  const bool savePlaylist = sessionRestored_ || playlistDirty_;
  if (savePlaylist && playlist_ != nullptr && !playlist_->empty()) {
    QStringList items;
    items.reserve(static_cast<int>(playlist_->size()));
    for (const std::string& path : playlist_->items()) items << QString::fromStdString(path);
    settings.setValue(QStringLiteral("playlist/items"), items);
    const int current = playlist_->hasCurrent()
                            ? static_cast<int>(playlist_->currentIndex())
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
  if (sessionRestored_) {
    if (!pathQueue_.empty()) {
      QJsonArray rows;
      for (const QueueEntry& entry : pathQueue_) {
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
      if (stationRunning_) {
        settings.setValue(QStringLiteral("station/kind"),
                          stationHumor_ ? QStringLiteral("humor") : QStringLiteral("radio"));
        settings.setValue(QStringLiteral("station/seed"), stationSeedPath_);
      } else {
        settings.remove(QStringLiteral("station/kind"));
        settings.remove(QStringLiteral("station/seed"));
      }
    } else {
      settings.remove(QStringLiteral("queue/items"));
      settings.remove(QStringLiteral("station/kind"));
      settings.remove(QStringLiteral("station/seed"));
    }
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

void MainWindow::saveSettingsNow() { saveSettings(); }

void MainWindow::restartForLanguage() {
  qInfo("amplia: recriando a interface (idioma=%s)", qPrintable(wamp::ui::languageFromSettings()));
  saveSettings();
  if (restartHandler_) restartHandler_();
}

void MainWindow::setRestartHandler(std::function<void()> handler) {
  restartHandler_ = std::move(handler);
}

void MainWindow::showPlaylist(bool visible) {
  playlistAutoShown_ = true;  // escolha explícita: o auto-mostrar não mexe mais
  setPlaylistVisible(visible);
}

void MainWindow::rejectQueuedItem(std::size_t index) {
  if (index >= pathQueue_.size()) return;
  const QueueEntry entry = pathQueue_[index];
  // Recusa explícita: só a rádio aprende com isso (é ela que escolheu a faixa).
  if (entry.origin == 2 && cache_ != nullptr) {
    wamp::RadioContext context;
    wamp::TrackInfo info;
    if (cache_->lookupFast(entry.path, &info)) {
      context.genre = info.genre;
      context.artist = info.artist;
    }
    float bpm = 0.0f;
    int keyPc = -1;
    int keyMajor = 0;
    bool analysed = false;
    if (cache_->analysisFor(entry.path, &bpm, &keyPc, &keyMajor, &analysed) && analysed) {
      context.bpmBucket = wamp::radioBpmBucket(bpm);
      context.keyCamelot = wamp::radioCamelot(keyPc, keyMajor);
    } else if (info.bpmTag > 0.0f) {
      context.bpmBucket = wamp::radioBpmBucket(info.bpmTag);
      context.keyCamelot = wamp::radioCamelot(info.keyPcTag, info.keyMajorTag);
    }
    cache_->recordRadioEvent(entry.path, 2, context);
  }
  pathQueue_.erase(pathQueue_.begin() + static_cast<std::ptrdiff_t>(index));
  refreshQueuePanel();
}

void MainWindow::toggleQueuePanel() {
  if (queuePanel_ == nullptr) return;
  queuePanelUserHidden_ = !queuePanelUserHidden_;
  refreshQueuePanel();
}

void MainWindow::refreshQueuePanel() {
  if (queueList_ == nullptr || queueHeader_ == nullptr) return;
  queueList_->clear();
  for (std::size_t i = 0; i < pathQueue_.size(); ++i) {
    const QueueEntry& entry = pathQueue_[i];
    QString title = QString::fromStdString(entry.path).section(QLatin1Char('/'), -1);
    wamp::TrackInfo info;
    if (cache_ != nullptr && cache_->lookupFast(entry.path, &info)) {
      const QString name = QString::fromStdString(info.title);
      const QString artist = QString::fromStdString(info.artist);
      if (!name.isEmpty()) {
        title = artist.isEmpty() ? name : artist + QStringLiteral(" — ") + name;
      }
    }
    const QString origin = entry.origin == 2 ? tr("RÁDIO")
                          : entry.origin == 1 ? tr("BIBLIOTECA")
                                              : tr("PLAYLIST");
    const qint64 seconds = info.durationMs / 1000;
    const QString duration = QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
    auto* row = new QListWidgetItem(title, queueList_);
    row->setData(Qt::UserRole, QString::fromStdString(entry.path));
    row->setData(kDurationRole, duration);
    row->setData(kOriginRole, origin);
  }
  const bool empty = pathQueue_.empty();
  // Vazia, o convite fica no cabeçalho — a lista continua ali, porque é ela que recebe
  // o arrasto (esconder a lista esconderia o alvo do drop).
  if (stationRunning_) {
    // Aviso no divisor entre a playlist e a fila, com fila cheia ou vazia: a estação é quem
    // escolhe o que vem depois, e o lugar de ver isso é aqui — não a Biblioteca.
    queueHeader_->setText(empty
                              ? tr("Na fila (0) — a estação repõe as próximas quando esta lista terminar.")
                              : tr("Na fila (%1) — estação em andamento")
                                    .arg(pathQueue_.size()));
  } else {
    queueHeader_->setText(empty ? tr("Na fila (0) — solte faixas aqui.")
                                : tr("Na fila (%1)").arg(pathQueue_.size()));
  }
  // Os dígitos do gutter vêm do tamanho da fila: sem isso o delegate ficava com o
  // contador da playlist e "10" era pintado como "0" (o número é cortado à esquerda).
  if (queueDelegate_ != nullptr) {
    queueDelegate_->setTrackCount(static_cast<int>(pathQueue_.size()));
    queueList_->viewport()->update();
  }
  if (queueToggle_ != nullptr) {
    const bool open = !queuePanelUserHidden_;
    queueToggle_->setText(open ? tr("Fila (%1) ⌃").arg(pathQueue_.size())
                               : tr("Fila (%1) ⌄").arg(pathQueue_.size()));
    // O botão abre e fecha a caixa mesmo vazia: a visibilidade não depende do número.
    queueToggle_->setEnabled(true);
  }
  queuePanel_->setVisible(!queuePanelUserHidden_);
}

void MainWindow::enqueuePaths(const QStringList& paths, int origin, const std::string& seed) {
  enqueuePathsAt(paths, origin, -1, seed);
}

void MainWindow::enqueuePathsAt(const QStringList& paths, int origin, int at,
                                const std::string& seed) {
  if (at < 0 || static_cast<std::size_t>(at) > pathQueue_.size()) {
    at = static_cast<int>(pathQueue_.size());
  }
  auto position = pathQueue_.begin() + at;
  for (const QString& path : paths) {
    if (path.isEmpty()) continue;
    position = pathQueue_.insert(position, {path.toStdString(), origin, seed}) + 1;
  }
  // Quem enfileira quer ver a fila: abrir a caixa é parte da resposta.
  queuePanelUserHidden_ = false;
  refreshQueuePanel();
  statusBar()->showMessage(tr("%1 faixa(s) na fila").arg(pathQueue_.size()), 3000);
}

void MainWindow::moveQueueRows(const QList<int>& rows, int at) {
  if (rows.isEmpty() || pathQueue_.empty()) return;
  const int total = static_cast<int>(pathQueue_.size());
  if (at < 0 || at > total) at = total;
  std::vector<std::size_t> moving;
  moving.reserve(static_cast<std::size_t>(rows.size()));
  for (int row : rows) {
    if (row >= 0 && row < total) moving.push_back(static_cast<std::size_t>(row));
  }
  if (moving.empty()) return;
  // Quantas linhas movidas estavam antes do destino: o índice cai depois de removê-las.
  int before = 0;
  for (std::size_t row : moving) {
    if (static_cast<int>(row) < at) ++before;
  }
  std::vector<QueueEntry> taken;
  taken.reserve(moving.size());
  for (std::size_t row : moving) taken.push_back(pathQueue_[row]);
  for (auto it = moving.rbegin(); it != moving.rend(); ++it) {
    pathQueue_.erase(pathQueue_.begin() + static_cast<long>(*it));
  }
  int target = at - before;
  if (target < 0) target = 0;
  if (static_cast<std::size_t>(target) > pathQueue_.size()) target = static_cast<int>(pathQueue_.size());
  pathQueue_.insert(pathQueue_.begin() + target, taken.begin(), taken.end());
  refreshQueuePanel();
  queueList_->setCurrentRow(target);
}

void MainWindow::insertDroppedAt(const QStringList& paths, int at) {
  if (paths.isEmpty()) return;
  const int before = static_cast<int>(playlist_->size());
  handleDroppedPaths(paths);  // acrescenta no fim: expande pastas, ordena e não toca
  const int after = static_cast<int>(playlist_->size());
  if (after <= before) return;
  if (at < 0) at = before;
  if (at >= after) return;  // caiu no fim: já está no lugar
  QList<int> rows;
  for (int row = before; row < after; ++row) rows.append(row);
  movePlaylistRows(rows, at);
}

void MainWindow::movePlaylistRows(const QList<int>& rows, int at) {
  if (rows.isEmpty()) return;
  std::vector<std::string> items = playlist_->items();
  const int total = static_cast<int>(items.size());
  if (at < 0 || at > total) at = total;
  std::vector<std::size_t> moving;
  moving.reserve(static_cast<std::size_t>(rows.size()));
  for (int row : rows) {
    if (row >= 0 && row < total) moving.push_back(static_cast<std::size_t>(row));
  }
  if (moving.empty()) return;
  const std::size_t current = playlist_->currentIndex();
  const std::string playing = playlist_->hasCurrent() ? playlist_->at(current) : std::string();
  int before = 0;
  for (std::size_t row : moving) {
    if (static_cast<int>(row) < at) ++before;
  }
  std::vector<std::string> taken;
  taken.reserve(moving.size());
  for (std::size_t row : moving) taken.push_back(items[row]);
  for (auto it = moving.rbegin(); it != moving.rend(); ++it) {
    items.erase(items.begin() + static_cast<long>(*it));
  }
  int target = at - before;
  if (target < 0) target = 0;
  if (static_cast<std::size_t>(target) > items.size()) target = static_cast<int>(items.size());
  items.insert(items.begin() + target, taken.begin(), taken.end());

  std::size_t nextCurrent = static_cast<std::size_t>(target);
  if (!playing.empty()) {
    const auto found = std::find(items.begin(), items.end(), playing);
    if (found != items.end()) {
      nextCurrent = static_cast<std::size_t>(found - items.begin());
    }
  }
  playlist_->setItems(std::move(items), playing.empty() ? wamp::Playlist::kNone : nextCurrent);
  playlistDirty_ = true;
  rebuildPlaylist();
  list_->setCurrentRow(playing.empty() ? -1 : static_cast<int>(nextCurrent));
  updateNextUp();
}

void MainWindow::queueSelected() {
  const QList<QListWidgetItem*> selected = list_->selectedItems();
  if (selected.isEmpty()) return;
  std::vector<int> rows;
  rows.reserve(static_cast<std::size_t>(selected.size()));
  for (QListWidgetItem* item : selected) rows.push_back(list_->row(item));
  std::sort(rows.begin(), rows.end());
  QStringList paths;
  for (int row : rows) {
    if (QListWidgetItem* item = list_->item(row)) {
      paths.append(item->data(Qt::UserRole).toString());
    }
  }
  enqueuePaths(paths, 0);
  updateNextUp();
}

void MainWindow::removeSelected() {
  const QList<QListWidgetItem*> selected = list_->selectedItems();
  if (selected.isEmpty()) return;
  std::vector<std::size_t> rows;
  rows.reserve(static_cast<std::size_t>(selected.size()));
  for (QListWidgetItem* item : selected) rows.push_back(static_cast<std::size_t>(list_->row(item)));
  std::sort(rows.rbegin(), rows.rend());
  for (std::size_t row : rows) playlist_->removeAt(row);
  playlistDirty_ = true;
  rebuildPlaylist();
  updateNextUp();
}

void MainWindow::rebuildPlaylist() {
  if (list_ == nullptr) return;
  const bool hasCurrent = playlist_->hasCurrent();
  const std::size_t current = hasCurrent ? playlist_->currentIndex() : wamp::Playlist::kNone;
  list_->clear();
  for (std::size_t i = 0; i < playlist_->size(); ++i) {
    const std::string& path = playlist_->at(i);
    auto* item = new QListWidgetItem(rowLabel(path, i == current), list_);
    item->setData(kMissingRole, missingFiles_.count(path) != 0);
    item->setData(Qt::UserRole, QString::fromStdString(path));
    item->setData(kDurationRole, durationText(path));
    item->setToolTip(QString::fromStdString(path));
  }
  if (playlist_->hasCurrent()) {
    list_->setCurrentRow(static_cast<int>(playlist_->currentIndex()));
  }
  delegate_->setTrackCount(static_cast<int>(playlist_->size()));
  refreshQueue();
  playlistButton_->setToolTip(tr("Playlist (%1 faixas)").arg(playlist_->size()));
}

void MainWindow::refreshQueue() {
  if (list_ == nullptr) return;
  for (int row = 0; row < list_->count(); ++row) {
    QListWidgetItem* item = list_->item(row);
    item->setToolTip(QString::fromStdString(playlist_->at(static_cast<std::size_t>(row))));
  }
  list_->viewport()->update();
}

QString MainWindow::rowLabel(const std::string& path, bool current) const {
  QString text;
  if (showPath_) {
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
    if (library_) library_->setStatus(QString());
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
  if (library_) library_->setStatus(queueLabel_->text());
}

void MainWindow::openLibrary() {
  if (!library_) {
    library_ = std::make_unique<wamp::ui::LibraryWindow>(this);
    connect(library_.get(), &wamp::ui::LibraryWindow::addFolderRequested, this,
            &MainWindow::addLibraryFolder);
    connect(library_.get(), &wamp::ui::LibraryWindow::refreshRequested, this,
            &MainWindow::rescanLibrary);
    connect(library_.get(), &wamp::ui::LibraryWindow::playRequested, this,
            &MainWindow::playFromLibrary);
    // Trocou de visão ou digitou na busca: refaz a consulta (barato, é só banco).
    connect(library_.get(), &wamp::ui::LibraryWindow::queryChanged, this,
            &MainWindow::refreshLibrary);
    // Mudou artista/álbum/gênero na barra de filtros: mesma consulta, outros WHEREs.
    connect(library_.get(), &wamp::ui::LibraryWindow::filterChanged, this,
            &MainWindow::refreshLibrary);
    connect(library_.get(), &wamp::ui::LibraryWindow::playSelectionRequested, this,
            [this](const QStringList& paths) {
              if (paths.isEmpty()) return;
              addPaths(paths);
              playIndex(list_->count() - 1);
            });
    connect(library_.get(), &wamp::ui::LibraryWindow::ratingRequested, this,
            [this](const QString& path, int rating) {
              if (cache_ == nullptr) return;
              cache_->setRating(path.toStdString(), rating);
              cache_->flush();
              refreshLibrary();
            });
    connect(library_.get(), &wamp::ui::LibraryWindow::removeRequested, this,
            &MainWindow::forgetLibraryTracks);
    connect(library_.get(), &wamp::ui::LibraryWindow::clearRequested, this,
            &MainWindow::clearLibrary);
    connect(library_.get(), &wamp::ui::LibraryWindow::addToPlaylistRequested, this,
          &MainWindow::appendToPlaylist);
  connect(library_.get(), &wamp::ui::LibraryWindow::enqueueSelectionRequested, this,
            [this](const QStringList& paths) {
              if (paths.isEmpty()) return;
              // Origem 1 = biblioteca: o bloco "Na fila" mostra de onde veio.
              enqueuePaths(paths, 1);
            });
    connect(library_.get(), &wamp::ui::LibraryWindow::seedBlendChanged, this,
            [this](int blend) {
              seedBlend_ = std::clamp(blend, 0, 100);
              refreshLibrary();
            });
    connect(library_.get(), &wamp::ui::LibraryWindow::stationRequested, this,
            [this](const QString& seed) { startRadioStation(seed, true); });
    connect(library_.get(), &wamp::ui::LibraryWindow::stationQueued, this,
            [this](const QString& seed) { startRadioStation(seed, false); });
    // Item 40: o atalho do rodapé cai no mesmo diálogo do menu — um caminho só.
    connect(library_.get(), &wamp::ui::LibraryWindow::analysisRequested, this,
            &MainWindow::openBatchAnalysis);
    connect(library_.get(), &wamp::ui::LibraryWindow::tagInfoRequested, this,
            &MainWindow::openFileInfoFor);
    connect(library_.get(), &wamp::ui::LibraryWindow::tagRefreshRequested, this,
            &MainWindow::refreshTags);
    connect(library_.get(), &wamp::ui::LibraryWindow::batchTagRequested, this,
            [this](const QStringList& paths) {
              wamp::ui::BatchTagDialog dialog(cache_.get(), paths, this);
              dialog.exec();
              refreshLibrary();
            });
    connect(library_.get(), &wamp::ui::LibraryWindow::humorPointChanged, this,
            &MainWindow::onHumorPointChanged);
    connect(library_.get(), &wamp::ui::LibraryWindow::humorApplyRequested, this,
            [this] { applyHumorStation(true); });
    connect(library_.get(), &wamp::ui::LibraryWindow::humorEnqueueRequested, this,
            [this] { applyHumorStation(false); });
    connect(library_.get(), &wamp::ui::LibraryWindow::humorSaveRequested, this,
            &MainWindow::saveHumorPreset);
    connect(library_.get(), &wamp::ui::LibraryWindow::humorDeleteRequested, this,
            &MainWindow::removeHumorPreset);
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
      if (dpr < 1.0 || dpr > 4.0) dpr = screenDprFor(this);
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
  library_->installEventFilter(this);  // para salvar a posição quando ela se mover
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
}

QString MainWindow::librarySummary(const std::vector<wamp::LibraryEntry>& rows) const {
  qint64 totalMs = 0;
  qint64 totalBytes = 0;
  for (const wamp::LibraryEntry& entry : rows) {
    totalMs += entry.info.durationMs;
    totalBytes += entry.info.fileSize;
  }
  const qint64 seconds = totalMs / 1000;
  const qint64 hours = seconds / 3600;
  const qint64 minutes = (seconds % 3600) / 60;
  QString time = tr("%1h %2min").arg(hours).arg(minutes);
  // Coleção grande fica mais legível em dias: "49h 34min (2 dias e 1h)".
  if (hours >= 24) {
    const qint64 days = hours / 24;
    const qint64 restHours = hours % 24;
    const QString daysPart = days == 1 ? tr("1 dia") : tr("%1 dias").arg(days);
    time += restHours == 0 ? tr(" (%1)").arg(daysPart)
                           : tr(" (%1 e %2h)").arg(daysPart).arg(restHours);
  }
  // Unidade acompanha a grandeza: acima de 1 GB o número em MB perde legibilidade.
  const double megabytes = static_cast<double>(totalBytes) / (1024.0 * 1024.0);
  const bool useGigabytes = megabytes >= 1024.0;
  const double size = useGigabytes ? megabytes / 1024.0 : megabytes;
  const QString sizeText = useGigabytes
                               ? tr("%1 GB").arg(QLocale().toString(size, 'f', size >= 10.0 ? 0 : 1))
                               : tr("%1 MB").arg(QLocale().toString(size, 'f', useGigabytes ? 0 : 1));
  QString summary = tr("%1 faixa(s) — %2 — %3").arg(rows.size()).arg(time).arg(sizeText);
  // Durante a Avaliação rápida o número muda a cada faixa: um placeholder é mais honesto
  // que um contador que envelhece. O total real entra quando a passada para.
  if (analysisRunning_) {
    summary += tr(" — analisando…");
    return summary;
  }
  // Progresso da análise local (BPM/tonalidade): entra no resumo, quando há o que mostrar.
  if (cache_ != nullptr) {
    std::string error;
    const wamp::TagCache::AnalysisStats stats = cache_->analysisStats(&error);
    if (stats.tracks > 0) {
      const qint64 analysedSeconds = stats.milliseconds / 1000;
      const QString analysedTime =
          analysedSeconds >= 3600
              ? tr("%1h %2min").arg(analysedSeconds / 3600).arg((analysedSeconds % 3600) / 60)
              : tr("%1min").arg(std::max<qint64>(1, analysedSeconds / 60));
      summary += tr(" — %1 analisada(s) (%2)").arg(stats.tracks).arg(analysedTime);
      // Herdada não é medição feita aqui: entra no resumo com nome próprio (F5, rodapé).
      if (stats.inherited > 0) summary += tr(", %1 herdada(s)").arg(stats.inherited);
    }
  }
  return summary;
}

void MainWindow::refreshLibrary() {
  if (!library_ || !cache_) return;

  // Nó "Rádio local": a tabela é a prévia da estação, não uma consulta à biblioteca.
  if (library_->stationActive()) {
    library_->setSeedBlend(seedBlend_);
    {
      std::string progressError;
      const wamp::TagCache::AnalysisStats progress = cache_->analysisStats(&progressError);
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
            ? tr("A prévia aparece quando a faixa tocando (ou a última tocada) estiver na "
                 "biblioteca.")
            : tr("%1 faixa(s) na estação · semente: %2% do que venho ouvindo")
                  .arg(rows.size())
                  .arg(seedBlend_));
    return;
  }

  // Nó de um humor: a tabela é a prévia do clima, com os sliders do jeito que estão agora.
  if (library_->humorActive()) {
    {
      std::string progressError;
      const wamp::TagCache::AnalysisStats progress = cache_->analysisStats(&progressError);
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
    const wamp::TagCache::AnalysisStats stats = cache_->analysisStats(&statsError);
    library_->setSummary(
        rows.empty()
            ? tr("A prévia aparece quando a biblioteca tiver faixas para comparar.")
            : tr("%1 faixa(s) · %2 de %3 medidas · %4% clima, %5% do que venho ouvindo")
                  .arg(rows.size())
                  .arg(stats.tracks)
                  .arg(stats.totalTracks)
                  .arg(100 - static_cast<int>(humorBlend_ * 100.0 + 0.5))
                  .arg(static_cast<int>(humorBlend_ * 100.0 + 0.5)) +
            (stats.inherited > 0 ? tr(" · %1 herdada(s)").arg(stats.inherited) : QString()));
    return;
  }

  // Rápido de propósito: só lê o banco. Varrer pastas de rede leva segundos, então isso
  // fica no rescanLibrary(), que o usuário dispara (ou que roda ao adicionar uma pasta).
  std::string error;
  libraryRoots_ = cache_->roots(&error);
  if (libraryRoots_.empty()) {
    library_->setRows({});
    library_->setSummary(tr("Nenhuma pasta na biblioteca. Use “Adicionar pasta…”."));
    updateMetadataStatus();
    return;
  }

  // As caixas de filtro refletem o banco: recarregar aqui mantém a lista de artistas certa
  // depois de uma pasta nova ou de uma remoção.
  library_->setFilterOptions(cache_->distinctValues("artist", &error),
                             cache_->distinctValues("album", &error),
                             cache_->distinctValues("genre", &error));

  std::vector<wamp::LibraryEntry> rows =
      cache_->queryLibrary(library_->view(), library_->filter().toStdString(), 3, &error,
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
    const wamp::TagCache::AnalysisStats analysis = cache_->analysisStats(&analysisError);
    library_->setAnalysisProgress(analysis.tracks, analysis.totalTracks, analysis.inherited);
  }
  library_->setSummary(librarySummary(rows));
  updateMetadataStatus();
}

void MainWindow::forgetLibraryTracks(const QStringList& paths) {
  if (!library_ || cache_ == nullptr || paths.isEmpty()) return;
  const int count = paths.size();
  if (!wamp::ui::confirmDestructive(
          library_.get(), tr("Remover da biblioteca"),
          tr("Tirar %n faixa(s) da biblioteca?\n\nOs arquivos continuam no disco.", nullptr, count),
          tr("A remoção é permanente para esta biblioteca: essas faixas não voltam na próxima "
             "varredura. Para trazê-las de novo, use “Adicionar pasta…” na pasta delas."),
          tr("Remover"))) {
    return;
  }
  std::vector<std::string> list;
  list.reserve(static_cast<std::size_t>(count));
  for (const QString& path : paths) list.push_back(path.toStdString());
  std::string error;
  const std::size_t removed = cache_->forgetTracks(list, &error);
  cache_->flush();
  refreshLibrary();
  statusBar()->showMessage(
      removed == 0 ? tr("Nada foi removido (%1)").arg(QString::fromStdString(error))
                   : tr("%1 faixa(s) fora da biblioteca (os arquivos ficaram)").arg(removed),
      5000);
}

void MainWindow::clearLibrary() {
  if (!library_ || cache_ == nullptr) return;
  std::string error;
  const auto rows = cache_->queryLibrary(wamp::LibraryView::All, std::string(), 3, &error);
  if (!wamp::ui::confirmDestructive(
          library_.get(), tr("Limpar biblioteca"),
          tr("Apagar a biblioteca inteira (%n faixa(s))?", nullptr, static_cast<int>(rows.size())),
          tr("Isto é permanente: o índice, as pastas registradas e a fila de indexação serão "
             "apagados. Os arquivos de música não são tocados."),
          tr("Limpar"))) {
    return;
  }
  if (!cache_->clearLibrary(&error)) {
    statusBar()->showMessage(tr("Não foi possível limpar: %1").arg(QString::fromStdString(error)),
                             6000);
    return;
  }
  cache_->flush();
  refreshLibrary();
  statusBar()->showMessage(tr("Biblioteca limpa — adicione uma pasta para começar de novo"), 6000);
}

void MainWindow::saveTrackAnalysis() {
  if (cache_ == nullptr || engine_ == nullptr) return;
  const wamp::TrackInfo info = engine_->track();
  if (info.path.empty()) return;
  if (info.path == analysedPath_) return;  // já gravado nesta passagem
  // Uma tentativa por reprodução: o laço roda a cada 5 s, e contar a cada volta queimaria
  // as duas tentativas em dez segundos.
  if (info.path == attemptedPath_) return;
  const wamp::TrackAnalysis analysis = engine_->trackAnalysis();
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
  if (cache_->analysisInfo(info.path, &known)) {
    if (known.state == 3 || known.attempts >= 2) {
      attemptedPath_ = info.path;
      return;
    }
    // Já medida: uma leitura ruim agora não desfaz uma medição boa. Medir de novo só faz
    // sentido com "re-medir" explícito, e é isso que o lote oferece.
    if (known.analyzed != 0) {
      analysedPath_ = info.path;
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
    cache_->noteAnalysisFailure(info.path, reason);
    cache_->flush();
    attemptedPath_ = info.path;
    if (windows >= attempts) {
      qInfo("amplia: análise descartada (%s) janelas=%d bpm=%.1f conf=%d",
            qPrintable(QString::fromStdString(info.path)), windows, analysis.bpm, confidence);
    }
    return;
  }
  if (confidence < stopConfidence && windows < attempts) return;

  cache_->saveAnalysis(info.path, analysis.bpm, analysis.keyPitchClass, analysis.keyMajor,
                       confidence, analysis.seconds);
  cache_->flush();
  analysedPath_ = info.path;
  refreshLibrary();
}

void MainWindow::markTrackDoNotMeasure(const QString& path) {
  if (cache_ == nullptr || path.isEmpty()) return;
  std::string error;
  if (cache_->markDoNotMeasure(path.toStdString(), &error)) {
    statusBar()->showMessage(tr("Faixa marcada como não medir"), 4000);
    refreshLibrary();
  } else {
    statusBar()->showMessage(tr("Não foi possível marcar a faixa: %1")
                                 .arg(QString::fromStdString(error)), 5000);
  }
}

void MainWindow::rescanLibrary() {
  // A lista de raízes pode estar vazia por nunca se ter aberto a Biblioteca nesta sessão:
  // reler do banco aqui evita varrer "nada" e achar que a pasta está vazia.
  if (cache_ != nullptr) {
    std::string error;
    const std::vector<std::string> roots = cache_->roots(&error);
    if (error.empty()) libraryRoots_ = roots;
  }
  // A varredura não depende da janela estar aberta: ela só atualiza a interface se
  // estiver (o índice é do banco).
  if (cache_ == nullptr || scanner_ == nullptr) return;

  statusBar()->showMessage(tr("Procurando arquivos nas pastas da biblioteca…"));
  QApplication::setOverrideCursor(Qt::WaitCursor);

  std::string error;
  // A varredura é incremental: cada arquivo leva tamanho e mtime, e só entra na fila o que
  // é novo ou mudou no disco desde a última leitura (D-129).
  std::vector<wamp::TrackStamp> stamps;
  // Removidas pelo usuário: não voltam na varredura (D-108).
  const auto ignoredPaths = cache_->ignoredPaths(&error);
  const std::set<std::string> ignored(ignoredPaths.begin(), ignoredPaths.end());
  for (const auto& root : cache_->roots(&error)) {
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
  const std::vector<std::string> stale = cache_->staleFiles(stamps, &error);

  QApplication::restoreOverrideCursor();
  statusBar()->clearMessage();

  if (!stale.empty()) {
    // Grava a fila antes de começar: se o app morrer no meio, a próxima execução retoma.
    cache_->queueScan(stale);
    metadataTotal_ += stale.size();
    scanner_->enqueueAll(stale);
    statusBar()->showMessage(
        tr("%1 faixa(s) nova(s) ou alterada(s) na biblioteca").arg(stale.size()), 6000);
  }
  refreshLibrary();
}

void MainWindow::addLibraryFolder() {
  QWidget* const dialogParent = library_ ? static_cast<QWidget*>(library_.get()) : this;
  const QString dir = QFileDialog::getExistingDirectory(
      dialogParent, tr("Pasta para adicionar à biblioteca"));
  if (dir.isEmpty() || !cache_) return;

  std::string error;
  if (!cache_->addRoot(dir.toStdString(), &error)) {
    statusBar()->showMessage(tr("Não foi possível salvar a pasta: %1")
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
  statusBar()->showMessage(tr("%1 faixa(s) na biblioteca").arg(files.size()), 6000);
}

void MainWindow::recordSkipIfEarly(std::size_t nextIndex) {
  if (cache_ == nullptr || playlist_ == nullptr || engine_ == nullptr) return;
  const std::size_t current = playlist_->currentIndex();
  const std::vector<std::string>& items = playlist_->items();
  if (current >= items.size() || current == nextIndex) return;
  // Só conta pulo se a faixa começou e foi interrompida cedo: parar, terminar ou pular
  // de uma faixa que já estava no fim não são recusa.
  const std::int64_t position = engine_->positionMs();
  const bool playing = engine_->state() == wamp::PlaybackState::Playing ||
                       engine_->state() == wamp::PlaybackState::Paused;
  if (!playing || position <= 0 || position >= 30000) return;

  const std::string& path = items.at(current);
  wamp::RadioContext context;
  wamp::TrackInfo info;
  if (cache_->lookupFast(path, &info)) {
    context.genre = info.genre;
    context.artist = info.artist;
  }
  float bpm = 0.0f;
  int keyPc = -1;
  int keyMajor = 0;
  bool analysed = false;
  if (cache_->analysisFor(path, &bpm, &keyPc, &keyMajor, &analysed) && analysed) {
    context.bpmBucket = wamp::radioBpmBucket(bpm);
    context.keyCamelot = wamp::radioCamelot(keyPc, keyMajor);
  } else if (info.bpmTag > 0.0f) {
    context.bpmBucket = wamp::radioBpmBucket(info.bpmTag);
    context.keyCamelot = wamp::radioCamelot(info.keyPcTag, info.keyMajorTag);
  }
  cache_->recordRadioEvent(path, 0, context);
  if (library_) {
    const int skips = cache_->skipsFor(path);
    if (skips > 0) library_->noteSkip(QString::fromStdString(path), skips);
  }
}

wamp::RadioMix MainWindow::stationMix(const QString& seedPath,
                                      std::vector<wamp::RadioCandidate>* pool) {
  wamp::RadioMix mix;
  if (cache_ == nullptr) return mix;
  std::string error;
  std::vector<wamp::RadioSeed> recent = cache_->recentPlays(5, &error);

  // Semente: a faixa tocando manda; sem reprodução, usa a que veio da Biblioteca; sem
  // nenhuma das duas, a última que tocou — a estação nunca fica sem ponto de partida.
  QString seed = seedPath;
  if (seed.isEmpty() && playlist_ != nullptr && !playlist_->items().empty()) {
    const std::size_t index = playlist_->currentIndex();
    if (index < playlist_->items().size()) {
      seed = QString::fromStdString(playlist_->items().at(index));
    }
  }
  if (seed.isEmpty() && !recent.empty()) seed = QString::fromStdString(recent.front().path);
  if (seed.isEmpty()) return mix;

  std::vector<wamp::RadioCandidate> candidates = cache_->radioPool(&error);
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

std::size_t MainWindow::artistCap() const {
  if (cache_ == nullptr) return 2;
  std::string error;
  const wamp::TagCache::AnalysisStats stats = cache_->analysisStats(&error);
  // Com pouca coisa medida, repetir artista é o que garante a estação soar coerente; com
  // base grande, dá para abrir espaço sem perder o fio.
  return stats.tracks >= 500 ? 3 : 2;
}

std::vector<wamp::LibraryEntry> MainWindow::stationRows() {
  std::vector<wamp::LibraryEntry> rows;
  if (cache_ == nullptr) return rows;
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
    if (!cache_->lookupFast(path, &entry.info)) continue;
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

wamp::RadioMix MainWindow::humorMix() {
  wamp::RadioMix mix;
  if (cache_ == nullptr) return mix;
  std::string error;
  mix.hasHumor = true;
  mix.humor = humorPoint_;
  mix.genres = humorGenres_;
  mix.blend = std::clamp(humorBlend_, 0.0, 1.0);
  // O outro lado da mistura é o histórico — o mesmo centroide das últimas 5 da Rádio local.
  mix.history = wamp::radioHistorySeed(cache_->recentPlays(5, &error));
  return mix;
}

std::vector<wamp::LibraryEntry> MainWindow::humorRows() {
  std::vector<wamp::LibraryEntry> rows;
  if (cache_ == nullptr) return rows;
  std::string error;
  std::vector<wamp::RadioCandidate> pool = cache_->radioPool(&error);
  if (pool.empty()) return rows;
  const wamp::RadioMix mix = humorMix();
  const std::vector<std::string> picked = wamp::radioPick(mix, pool, kPreviewRows, 7, artistCap());
  rows.reserve(picked.size());
  for (const std::string& path : picked) {
    wamp::LibraryEntry entry;
    if (!cache_->lookupFast(path, &entry.info)) continue;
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

void MainWindow::refreshHumorPresets() {
  if (cache_ == nullptr || library_ == nullptr) return;
  std::string error;
  std::vector<wamp::HumorPreset> presets = wamp::factoryHumorPresets();
  for (const wamp::HumorPreset& saved : cache_->humorPresets(&error)) presets.push_back(saved);
  library_->setHumorPresets(presets);
}

void MainWindow::onHumorPointChanged(bool dirty) {
  if (library_ == nullptr) return;
  // O rascunho manda na prévia; o léxico vem do preset aberto (mover o ponto não troca gênero).
  humorPoint_ = library_->humorDraft();
  humorBlend_ = library_->humorBlendDraft();
  const QString name = library_->humorPresetName();
  humorGenres_.clear();
  if (cache_ != nullptr && !name.isEmpty()) {
    std::string error;
    std::vector<wamp::HumorPreset> presets = wamp::factoryHumorPresets();
    for (const wamp::HumorPreset& saved : cache_->humorPresets(&error)) presets.push_back(saved);
    for (const wamp::HumorPreset& preset : presets) {
      if (QString::fromStdString(preset.name) != name) continue;
      humorGenres_ = preset.genres;
      break;
    }
  }
  library_->setHumorPending(dirty);
  refreshLibrary();
}

void MainWindow::applyHumorStation(bool autoplay) {
  if (cache_ == nullptr || library_ == nullptr) return;
  humorPoint_ = library_->humorDraft();
  humorBlend_ = library_->humorBlendDraft();
  library_->setHumorPending(false);
  startHumorStation(autoplay);
}

void MainWindow::startHumorStation(bool autoplay) {
  if (cache_ == nullptr) return;
  std::string error;
  std::vector<wamp::RadioCandidate> pool = cache_->radioPool(&error);
  if (pool.empty()) {
    statusBar()->showMessage(tr("Biblioteca vazia: nada para sugerir ainda"), 4000);
    return;
  }
  const std::vector<std::string> picked = wamp::radioPick(humorMix(), pool, 20, 7, artistCap());
  if (picked.empty()) {
    statusBar()->showMessage(tr("Nenhuma faixa parecida o bastante para a estação"), 4000);
    return;
  }
  // Fila própria, origem 2 (estação). Tocando, a primeira escolha abre em pausa? Não: abrir
  // com o player agora, que é o que "Tocar" promete. Enfileirando, nada toca.
  const std::size_t first = autoplay ? 1 : 0;
  stationRunning_ = true;
  stationHumor_ = true;
  stationSeedPath_.clear();
  pathQueue_.clear();
  for (std::size_t i = first; i < picked.size(); ++i) {
    pathQueue_.push_back({picked[i], 2, std::string()});
  }
  // A estação alimenta a fila, e a fila é onde o usuário vê o que vem — abrir o painel é
  // parte de começar a estação. `setVisible(true)` sozinho não bastava: o refresh seguinte
  // reaplicava a preferência salva e fechava a caixa no mesmo instante.
  queuePanelUserHidden_ = false;
  refreshQueuePanel();
  if (autoplay) {
    openPath(QString::fromStdString(picked.front()), true, false);
    // openPath mexe na playlist e repinta; reabrir aqui garante o painel depois disso.
    queuePanelUserHidden_ = false;
    refreshQueuePanel();
  }
  const QString preset = library_ != nullptr ? library_->humorPresetName() : QString();
  statusBar()->showMessage(tr("Estação de humor: %1 faixa(s) · %2")
                               .arg(picked.size())
                               .arg(preset.isEmpty() ? tr("humor") : preset),
                           4000);
}

void MainWindow::saveHumorPreset() {
  if (cache_ == nullptr || library_ == nullptr) return;
  const QString current = library_->humorPresetName();
  const QString suggestion =
      current.isEmpty() ? tr("Meu humor") : tr("%1 (variação)").arg(current);
  bool ok = false;
  const QString name = QInputDialog::getText(library_.get(), tr("Salvar humor"),
                                             tr("Nome do humor:"), QLineEdit::Normal, suggestion,
                                             &ok)
                           .trimmed();
  if (!ok || name.isEmpty()) return;
  saveHumorPresetNamed(name);
}

bool MainWindow::saveHumorPresetNamed(const QString& name) {
  if (cache_ == nullptr || library_ == nullptr || name.trimmed().isEmpty()) return false;
  wamp::HumorPreset preset;
  preset.factory = false;
  preset.name = name.toStdString();
  preset.point = library_->humorDraft();
  preset.blend = library_->humorBlendDraft();
  preset.genres = humorGenres_;
  std::string error;
  const int id = cache_->addHumorPreset(preset, &error);
  // Writes vivem numa transação: sem commit, o preset sumiria se o app fechasse à força.
  cache_->flush();
  if (id <= 0) {
    statusBar()->showMessage(tr("Não deu para salvar: %1").arg(QString::fromStdString(error)),
                             6000);
    return false;
  }
  refreshHumorPresets();
  library_->selectHumor(name);
  statusBar()->showMessage(tr("Humor “%1” salvo").arg(name), 4000);
  return true;
}

void MainWindow::removeHumorPreset(int presetId) {
  if (cache_ == nullptr || library_ == nullptr || presetId <= 0) return;
  const auto answer = QMessageBox::question(library_.get(), tr("Remover humor"),
                                            tr("Remover este humor salvo? As faixas não mudam."),
                                            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  if (answer != QMessageBox::Yes) return;
  removeHumorPresetNow(presetId);
}

void MainWindow::removeHumorPresetNow(int presetId) {
  if (cache_ == nullptr || library_ == nullptr || presetId <= 0) return;
  std::string error;
  const bool removed = cache_->removeHumorPreset(presetId, &error);
  cache_->flush();
  if (!removed) {
    statusBar()->showMessage(tr("Não deu para remover: %1").arg(QString::fromStdString(error)),
                             6000);
    return;
  }
  refreshHumorPresets();
  refreshLibrary();
}

void MainWindow::humorTestDump(const QString& presetName) {
  if (cache_ == nullptr) return;
  std::string error;
  std::vector<wamp::HumorPreset> presets = wamp::factoryHumorPresets();
  for (const wamp::HumorPreset& saved : cache_->humorPresets(&error)) presets.push_back(saved);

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

  std::vector<wamp::RadioCandidate> pool = cache_->radioPool(&error);
  const std::vector<wamp::RadioSeed> recent = cache_->recentPlays(5, &error);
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
  const int id = cache_->addHumorPreset(sample, &error);
  qInfo("amplia: gravar preset id=%d erro='%s'", id, error.c_str());
  if (id <= 0) return;
  const int repeated = cache_->addHumorPreset(sample, &error);
  qInfo("amplia: nome repetido devolveu id=%d erro='%s'", repeated, error.c_str());
  const bool renamed = cache_->renameHumorPreset(id, "Teste automático 2", &error);
  qInfo("amplia: renomear=%d", renamed ? 1 : 0);
  for (const wamp::HumorPreset& saved : cache_->humorPresets(&error)) {
    qInfo("  salvo id=%d nome='%s' ag=%.0f tom=%.0f est=%.0f mistura=%.2f fábrica=%d generos='%s'",
          saved.id, saved.name.c_str(), saved.point.agitation, saved.point.tone,
          saved.point.stability, saved.blend, saved.factory ? 1 : 0, saved.genres.c_str());
  }
  qInfo("amplia: remover=%d", cache_->removeHumorPreset(id, &error) ? 1 : 0);
  qInfo("amplia: restam %d preset(s) salvos",
        static_cast<int>(cache_->humorPresets(&error).size()));
}

void MainWindow::maybeReplenishStation() {
  if (!stationRunning_ || cache_ == nullptr) return;
  // Só repõe quando está acabando: encher de novo a cada faixa faria a fila crescer sem fim.
  constexpr std::size_t kLowWater = 5;
  if (pathQueue_.size() >= kLowWater) return;

  std::vector<wamp::RadioCandidate> pool;
  wamp::RadioMix mix;
  if (stationHumor_) {
    std::string error;
    pool = cache_->radioPool(&error);
    mix = humorMix();
  } else {
    mix = stationMix(stationSeedPath_, &pool);
  }
  if (mix.track.path.empty() || pool.empty()) return;

  // O que já está na fila (ou tocando) não volta: a reposição é continuação, não repetição.
  std::vector<std::string> known;
  known.reserve(pathQueue_.size() + 1);
  for (const QueueEntry& entry : pathQueue_) known.push_back(entry.path);
  const wamp::TrackInfo playing = engine_->track();
  if (!playing.path.empty()) known.push_back(playing.path);

  std::vector<wamp::RadioCandidate> fresh;
  fresh.reserve(pool.size());
  for (const wamp::RadioCandidate& candidate : pool) {
    if (std::find(known.begin(), known.end(), candidate.path) == known.end()) {
      fresh.push_back(candidate);
    }
  }
  if (fresh.empty()) return;

  const std::vector<std::string> picked =
      wamp::radioPick(mix, fresh, 20, 7, artistCap());
  if (picked.empty()) return;
  for (const std::string& path : picked) {
    pathQueue_.push_back({path, 2, mix.track.path});
  }
  refreshQueuePanel();
  statusBar()->showMessage(tr("Estação reposta: %1 faixa(s) a caminho").arg(picked.size()), 3000);
}

void MainWindow::startRadioStation(const QString& seedPath, bool autoplay) {
  if (cache_ == nullptr) return;
  std::vector<wamp::RadioCandidate> pool;
  const wamp::RadioMix mix = stationMix(seedPath, &pool);
  if (mix.track.path.empty()) {
    statusBar()->showMessage(tr("A faixa escolhida não está na biblioteca"), 4000);
    return;
  }
  if (pool.empty()) {
    statusBar()->showMessage(tr("Biblioteca vazia: nada para sugerir ainda"), 4000);
    return;
  }

  const std::vector<std::string> picked = wamp::radioPick(mix, pool, 20, 7, artistCap());
  if (picked.empty()) {
    statusBar()->showMessage(tr("Nenhuma faixa parecida o bastante para a estação"), 4000);
    return;
  }
  // Fila própria: as sugestões não entram na playlist do usuário.
  stationRunning_ = true;
  stationHumor_ = false;
  stationSeedPath_ = seedPath;
  pathQueue_.clear();
  // Tocando, a primeira escolha abre no player; enfileirando, ela fica na fila como as
  // outras. Em nenhum dos casos ela entra na playlist do usuário.
  const std::size_t first = autoplay ? 1 : 0;
  for (std::size_t i = first; i < picked.size(); ++i) {
    pathQueue_.push_back({picked[i], 2, mix.track.path});
  }
  // Mesma regra da estação de humor: começar a estação abre a fila, porque é ali que as
  // próximas faixas aparecem sem depender da Biblioteca estar aberta.
  queuePanelUserHidden_ = false;
  refreshQueuePanel();
  if (autoplay) {
    // openPath com addToPlaylist = false: a estação não engorda a playlist do usuário.
    openPath(QString::fromStdString(picked.front()), true, false);
    queuePanelUserHidden_ = false;
    refreshQueuePanel();
  }
  statusBar()->showMessage(autoplay ? tr("Estação local: %1 faixa(s) a partir de “%2”")
                                          .arg(picked.size())
                                          .arg(tr("Mix pessoal"))
                                    : tr("Estação local na fila: %1 faixa(s) a partir de “%2”")
                                          .arg(picked.size())
                                          .arg(tr("Mix pessoal")),
                           4000);
}

void MainWindow::playFromLibrary(const QString& path) {
  if (path.isEmpty()) return;
  // Escolher na Biblioteca é sair da estação: a fila pode continuar valendo, mas o aviso
  // "a estação repõe" deixaria de ser verdade.
  stationRunning_ = false;
  addPaths({path});
  playIndex(list_->count() - 1);
  setPlaylistVisible(true);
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
      if (count > 0 && library_) {
        library_->notePlay(QString::fromStdString(played), count);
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
    if (library_ != nullptr && library_->isVisible() && scanner_ != nullptr &&
        scanner_->pending() == 0) {
      refreshLibrary();
    }
  }

  if (ok && library_ != nullptr && library_->isVisible()) refreshLibrary();

  if (!ok && cache_ != nullptr) cache_->dropFromScanQueue(path);

  const QString qpath = QString::fromStdString(path);
  const bool current =
      playlist_->hasCurrent() && playlist_->at(playlist_->currentIndex()) == path;
  for (int row = 0; row < list_->count(); ++row) {
    QListWidgetItem* item = list_->item(row);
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

void MainWindow::appendToPlaylist(const QStringList& paths) {
  if (playlist_ == nullptr || paths.isEmpty()) return;

  // "Adicionar à playlist" é ação explícita: re-adicionar o que já está lá só cria
  // linha repetida na tela (o mesmo caminho duas vezes não é uma faixa a mais).
  std::vector<std::string> items = playlist_->items();
  std::set<std::string> known(items.begin(), items.end());
  int added = 0;
  int skipped = 0;
  for (const QString& path : paths) {
    const std::string native = path.toStdString();
    if (!known.insert(native).second) {
      ++skipped;
      continue;
    }
    items.push_back(native);
    ++added;
  }

  if (added == 0) {
    statusBar()->showMessage(skipped == 1
                                 ? tr("A faixa já está na playlist")
                                 : tr("As %1 faixas já estão na playlist").arg(skipped),
                             4000);
    return;
  }

  playlist_->setItems(items, playlist_->currentIndex());
  rebuildPlaylist();
  updateNextUp();
  refresh();
  statusBar()->showMessage(
      skipped == 0
          ? tr("%1 faixa(s) adicionada(s) ao fim da playlist").arg(added)
          : tr("%1 faixa(s) adicionada(s); %2 já estavam na playlist").arg(added).arg(skipped),
      4000);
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
  for (int row = 0; row < list_->count(); ++row) {
    QListWidgetItem* item = list_->item(row);
    if (item->data(Qt::UserRole).toString() != qpath) continue;
    item->setData(kMissingRole, missing);
    const bool current =
        playlist_->hasCurrent() && playlist_->at(playlist_->currentIndex()) == path;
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

void MainWindow::applyPlaylistMode() {
  if (playlistPanel_ == nullptr || playlistWindow_ == nullptr) return;
  if (playlistIntegrated()) {
    if (playlistWindow_->isVisible()) playlistWindow_->hide();
    if (playlistPanel_->parentWidget() != this) playlistPanel_->setParent(this);
    if (mainLayout_ != nullptr && mainLayout_->indexOf(playlistPanel_) < 0) {
      // Stretch 1: o espaço extra da janela é da lista, nunca do bloco do display.
      mainLayout_->addWidget(playlistPanel_, 1);
    }
    playlistPanel_->setVisible(playlistOpen_);
  } else {
    if (mainLayout_ != nullptr) mainLayout_->removeWidget(playlistPanel_);
    if (playlistPanel_->parentWidget() != playlistWindow_) {
      playlistPanel_->setParent(playlistWindow_);
      if (auto* windowLayout = qobject_cast<QVBoxLayout*>(playlistWindow_->layout())) {
        windowLayout->addWidget(playlistPanel_);
      }
    }
    playlistPanel_->show();
  }
}

bool MainWindow::playlistIntegrated() const { return playlistMode_ != QLatin1String("externa"); }

void MainWindow::setPlaylistMode(const QString& mode) {
  const QString wanted =
      mode == QLatin1String("externa") ? QStringLiteral("externa") : QStringLiteral("integrada");
  if (wanted == playlistMode_) return;
  // Guarda a altura do painel antes de trocar de dono.
  if (playlistIntegrated() && playlistOpen_ && height() > compactHeight_) {
    integratedHeight_ = std::clamp(height() - compactHeight_, 160, 900);
  }
  playlistMode_ = wanted;
  applyPlaylistMode();
  setPlaylistVisible(playlistOpen_);
  saveSettings();
}

void MainWindow::setPlaylistVisible(bool visible) {
  if (playlistPanel_ == nullptr || playlistWindow_ == nullptr) return;
  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("setPlaylistVisible(%d) entrada: modo=%s altura=%d", visible ? 1 : 0,
          qPrintable(playlistMode_), height());
  }
  playlistOpen_ = visible;
  // O botão reflete o estado; emitir toggled aqui chamaria este método de novo.
  const QSignalBlocker blocker(playlistButton_);
  playlistButton_->setChecked(visible);

  // Piso de altura (decisão do usuário): com a lista integrada e aberta, o mínimo é o
  // DOBRO do compacto — garante que display+transporte nunca sejam espremidos por uma
  // sobra de layout/compositor. Fechada (ou em janela externa), o piso volta a ser o
  // player sozinho. Fixar máximo nunca: era o que impedia redimensionar depois.
  setMinimumHeight(playlistIntegrated() && visible ? compactHeight_ * 2 : compactHeight_);
  setMaximumHeight(QWIDGETSIZE_MAX);

  if (playlistIntegrated()) {
    // Padrão: a lista é painel da principal e a janela cresce para baixo.
    if (visible) {
      playlistPanel_->show();
      resize(width(), compactHeight_ + integratedHeight_);
    } else {
      if (height() > compactHeight_) {
        integratedHeight_ = std::clamp(height() - compactHeight_, 160, 900);
      }
      playlistPanel_->hide();
      resize(width(), compactHeight_);
    }
  } else if (visible) {
    // Janela própria (preparada para o porte de Windows). O handle é criado só agora: se a
    // principal já estiver mapeada, o Qt envia o xdg_toplevel.set_parent junto com o
    // mapeamento e o KWin trata a janela como dependente.
    auto showExternal = [this] {
      if (playlistWindow_->windowHandle() == nullptr) playlistWindow_->createWinId();
      if (playlistWindow_->windowHandle() != nullptr && windowHandle() != nullptr) {
        playlistWindow_->windowHandle()->setTransientParent(windowHandle());
      }
      playlistWindow_->show();
      if (playlistWindow_->windowHandle() != nullptr && windowHandle() != nullptr) {
        playlistWindow_->windowHandle()->setTransientParent(windowHandle());
      }
      playlistWindow_->raise();
      playlistWindow_->activateWindow();
    };
    if (windowPositionSupported()) {
      showExternal();
    } else {
      // Wayland: mapear no mesmo ciclo em que o painel muda de dono deixa a janela saindo
      // sem o set_parent (o KWin a trata como independente). Um ciclo de espera resolve,
      // e é o mesmo remédio da abertura inicial.
      QTimer::singleShot(200, this, showExternal);
    }
  } else {
    playlistWindow_->hide();
  }

  // Modo externo nunca deixa a principal esticada: a lista está na outra janela.
  if (!playlistIntegrated() && height() != compactHeight_) resize(width(), compactHeight_);

  if (qEnvironmentVariableIsSet("AMPLIA_DEBUG_WINDOWS")) {
    qInfo("setPlaylistVisible(%d) saída: altura=%d", visible ? 1 : 0, height());
    qInfo("janelas: modo=%s playlist visivel=%d principal=%dx%d", qPrintable(playlistMode_),
          playlistOpen_ ? 1 : 0, width(), height());
  }
  saveSettings();
}

void MainWindow::togglePlayPause() {
  engine_->togglePlayPause();
  refresh();
}

void MainWindow::showError(const QString& message) {
  if (display_ != nullptr) {
    display_->setTrackText(tr("Erro: ") + message);
    display_->setToolTip(message);
  }
  statusBar()->showMessage(message, 6000);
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
  if (library_) library_->setPlayingPath(playing);
  if (jumpDialog_ != nullptr) jumpDialog_->setPlayingPath(playing);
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
  addPaths(paths);  // arrastar organiza a lista; não começa a tocar sozinho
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
