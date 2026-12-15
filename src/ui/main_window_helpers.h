#pragma once

// Helpers internos da janela principal, tirados do antigo bloco de main_window.cpp.
// Ficam num namespace próprio para os controladores e os arquivos separados da janela
// os enxergarem com `using namespace wamp::ui::detail;`.

#include <cstdint>
#include <string>

#include <QList>
#include <QListWidget>
#include <QMimeData>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QUrl>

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

class QWidget;

namespace wamp::ui::detail {

/// Diário de geometria. Vai para um arquivo pequeno no diretório de dados porque o
/// sintoma "abre no centro" depende do ambiente do usuário (compositor, backend, ordem de
/// mapeamento) e não se reproduz aqui. Cap de 64 KB: o arquivo é rotacionado sozinho.
void geomLog(const QString& line);

bool windowPositionSupported();
QRect keepOnScreen(const QRect& rect);
QStringList expandAudioPaths(const QStringList& paths, int* folders, int* ignored);

// Formatos próprios do arrasto interno. As URLs carregam os caminhos (é o que a playlist
// e os outros programas entendem); a lista de linhas diz *de onde* veio, para o alvo
// saber se está movendo dentro da própria lista ou recebendo de outra.
constexpr char kMimePlaylistRows[] = "application/x-amplia-playlist-rows";
constexpr char kMimeQueueRows[] = "application/x-amplia-queue-rows";
constexpr char kMimeSource[] = "application/x-amplia-source";

/// Quantas faixas a prévia da estação mostra (a fila nasce em blocos de 20).
constexpr int kPreviewRows = 200;

QString encodeRows(const QList<int>& rows);
QList<int> decodeRows(const QByteArray& raw);

/// Mime de uma lista de faixas: caminhos como URL, as linhas de origem e quem está
/// arrastando. `source` vale "library", "playlist" ou "queue".
QMimeData* tracksMimeData(const QListWidget* view, const QList<QListWidgetItem*>& items,
                          const char* format, const char* source);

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

/// Aviso de arrasto vindo de rede: o KIO entrega um atalho (smb://, sftp://…), que
/// não existe como caminho dentro do sandbox. Uma caixa com botão é mais clara que
/// a barra de status, que some antes de a pessoa ler.
void warnAboutNetworkDrop(QWidget* parent, const QList<QUrl>& urls, int rejected);

QString formatTime(std::int64_t ms);

/// Configuração: um INI em ~/.config/amplia/amplia.ini, como o Winamp fazia.
QString settingsFile();
QString baseName(const std::string& path);

/// Altura que a lista ocupa embaixo enquanto o PL está ligado.
constexpr int kPlaylistHeight = 300;
/// Piso da janela compacta: display (120) + transporte + barra de status + margens.
constexpr int kCompactFloor = 274;

#if defined(Q_OS_WIN)
/// A janela frameless nasce com WS_POPUP; sem WS_THICKFRAME o Windows não entra no
/// redimensionamento nativo, mesmo devolvendo HTLEFT/HTRIGHT no WM_NCHITTEST. O
/// WS_THICKFRAME é acrescentado depois do handle existir; o WM_NCCALCSIZE devolve 0
/// para o cliente continuar ocupando a janela inteira (sem moldura nativa).
void applyFramelessResizeFrame(HWND hwnd);
/// Retângulo externo real da janela, em coordenadas nativas.
QRect nativeWindowRect(HWND hwnd);
/// Fração de pixel usada pelo Qt na tela do widget.
qreal screenDprFor(const QWidget* widget);
QRect scaleRect(const QRect& rect, qreal factor);
QRect nativeToLogical(const QWidget* widget, const QRect& native);
void applyNativeWindowRect(QWidget* widget, const QRect& logical);
#endif

/// Anúncio de "ouvindo agora" só depois de alguns segundos tocando: faixa que nem chegou a
/// tocar não aparece no perfil.
constexpr std::int64_t kNowPlayingDelayMs = 5000;

}  // namespace wamp::ui::detail
