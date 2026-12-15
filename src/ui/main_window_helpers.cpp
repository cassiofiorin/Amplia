#include "main_window_common.h"

namespace wamp::ui::detail {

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

// Formatos próprios do arrasto interno. As URLs carregam os caminhos (é o que a playlist
// e os outros programas entendem); a lista de linhas diz *de onde* veio, para o alvo
// saber se está movendo dentro da própria lista ou recebendo de outra.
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

}  // namespace wamp::ui::detail
