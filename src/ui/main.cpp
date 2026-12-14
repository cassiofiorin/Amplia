#include <QApplication>
#include <QFileInfo>
#include <QFileIconProvider>
#include <QDebug>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QSettings>
#include <QThread>

#include <memory>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

#include "check_style.h"
#include "main_window.h"
#include "translator.h"
#include "test_hooks.h"
#include "paths.h"
#include "window_chrome.h"

namespace {

// Instância única: com "fechar para a bandeja" o app vira um residente, e abrir de
// novo não pode criar um segundo player disputando o nome do MPRIS. O nome vira
// socket abstrato no Linux, então não depende de arquivo no disco nem do /tmp do
// sandbox do Flatpak.
constexpr auto kInstanceName = "io.github.cassiofiorin.Amplia.instance";

#if defined(Q_OS_WIN)
// QLocalServer no Windows cria um named pipe com PIPE_UNLIMITED_INSTANCES, então dois
// listen() no mesmo nome não se excluem. O mutex mantém um único dono da instância
// enquanto o processo principal estiver vivo.
struct UniqueMutexHandle {
  HANDLE value = nullptr;
  UniqueMutexHandle() = default;
  ~UniqueMutexHandle() {
    if (value) CloseHandle(value);
  }
  UniqueMutexHandle(const UniqueMutexHandle&) = delete;
  UniqueMutexHandle& operator=(const UniqueMutexHandle&) = delete;
};
#endif

}  // namespace

int main(int argc, char** argv) {
  // Backend gráfico: Wayland nativo por padrão. Posição de janela só existe no X11/XWayland
  // (o protocolo xdg_toplevel não tem pedido de posição), então quem marcou a opção nas
  // Preferências abre em XWayland. A variável precisa entrar antes do QApplication: é o
  // plugin de plataforma que a lê na construção.
  // Antes de qualquer leitura: um INI com seções repetidas devolve valores trocados.
  wamp::ui::sanitizeSettingsFile();
  if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
    QSettings early(wamp::ui::settingsFileForTests(), QSettings::IniFormat);
    qInfo("amplia: xwaylandPosition na INI = %s",
          early.value(QStringLiteral("window/xwaylandPosition"), false).toBool() ? "true"
                                                                              : "false");
    if (early.value(QStringLiteral("window/xwaylandPosition"), false).toBool()) {
      qputenv("QT_QPA_PLATFORM", "xcb");
      qInfo("amplia: XWayland pedido pela preferência (arquivo %s)",
            qPrintable(wamp::ui::settingsFileForTests()));
    }
  }

  QApplication app(argc, argv);
  wamp::ui::installFramelessWindowChrome();
  // Estilo só para checkbox/radio: o resto continua vindo do Qt.
  app.setStyle(new wamp::ui::CheckStyle(app.style()));
  qInfo("amplia: plataforma %s", qPrintable(QGuiApplication::platformName()));
  QApplication::setApplicationName(QStringLiteral("Amplia"));
  QApplication::setApplicationDisplayName(QStringLiteral("Amplia"));
  QApplication::setOrganizationName(QStringLiteral("cassiofiorin"));
  QApplication::setDesktopFileName(QStringLiteral("io.github.cassiofiorin.Amplia"));

  // Modo portátil (portable.txt ao lado do exe): cria "data" já no primeiro start,
  // para o usuário ver onde vão parar preferências, biblioteca e cache.
  if (wamp::paths::portable()) wamp::paths::dataDir();

  // Idioma: precisa entrar antes de qualquer widget nascer — as strings em `tr()` são
  // resolvidas na construção do objeto, não no show.
  wamp::ui::installTranslators(wamp::ui::languageFromSettings());

  // Arquivos passados na linha de comando ("abrir com…" e `wamp a.mp3 b.mp3`):
  // o primeiro toca, os demais entram na playlist. `--playlist` abre já expandido e
  // `--preferences` abre direto nas preferências (útil para configurar o scrobbling).
  QStringList files;
  bool showPlaylist = false;
  bool showPreferences = false;
  // `argv` chega em ANSI na linha de comando do Windows; `arguments()` já converte com a
  // página de código certa (inclui acentos e caminhos Unicode).
  const QStringList arguments = QCoreApplication::arguments();
  for (int i = 1; i < arguments.size(); ++i) {
    const QString& arg = arguments.at(i);
    if (arg == QLatin1String("--playlist")) {
      showPlaylist = true;
    } else if (arg == QLatin1String("--preferences")) {
      showPreferences = true;
    } else if (!arg.startsWith(QLatin1Char('-'))) {
      files << arg;
    }
  }
  // Com arquivos na linha de comando a sessão anterior não é restaurada: o que veio
  // de fora é a intenção do usuário.
  // No Linux o ícone vem do tema instalado (share/icons); no Windows não existe esse
  // tema, então o logo embutido no executável é a fonte para janela, taskbar e bandeja.
  QIcon appIcon = QIcon::fromTheme(QStringLiteral("io.github.cassiofiorin.Amplia"));
#if defined(Q_OS_WIN)
  if (appIcon.isNull()) {
    const QIcon executableIcon =
        QFileIconProvider().icon(QFileInfo(QCoreApplication::applicationFilePath()));
    if (!executableIcon.isNull()) appIcon = executableIcon;
  }
#endif
  QApplication::setWindowIcon(appIcon);

  // Manda flags/arquivos para a instância que já está aberta. O socket é restrito ao
  // usuário atual: outro processo local não pode injetar caminhos nem abrir Preferências.
  const QString instanceName = QString::fromLatin1(kInstanceName);
  const auto sendToRunningInstance = [&] {
    QLocalSocket probe;
    probe.connectToServer(instanceName);
    if (!probe.waitForConnected(300)) return false;
    QByteArray payload;
    if (showPlaylist) payload += QByteArrayLiteral("\x1fplaylist\n");
    if (showPreferences) payload += QByteArrayLiteral("\x1fpreferences\n");
    for (const QString& file : files) payload += file.toUtf8() + '\n';
    if (!payload.isEmpty()) {
      const qint64 written = probe.write(payload);
      if (written != payload.size()) return false;
      probe.flush();
      // `waitForBytesWritten` só faz sentido se ainda houver bytes pendentes; quando o
      // write já entregou tudo ao SO, ele pode retornar false sem haver erro.
      if (probe.bytesToWrite() > 0 && !probe.waitForBytesWritten(300)) return false;
      if (probe.bytesToWrite() > 0) return false;
    }
    probe.disconnectFromServer();
    return true;
  };

  // Toma o nome da instância ANTES de criar a janela. No Windows o mutex nomeado define
  // o dono; nos demais sistemas, o listen exclusivo. Quem não é dono entrega os
  // argumentos e sai. A janela do vencedor pode ainda não existir neste instante — as
  // conexões ficam na fila do servidor até o event loop.
#if defined(Q_OS_WIN)
  UniqueMutexHandle instanceMutex;
  SetLastError(0);
  instanceMutex.value =
      CreateMutexW(nullptr, FALSE, L"Local\\io.github.cassiofiorin.Amplia.instance");
  if (instanceMutex.value != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
    // A primeira instância pode ainda estar criando a janela/servidor: espera ele
    // responder antes de desistir.
    bool sent = false;
    for (int attempt = 0; attempt < 10 && !sent; ++attempt) {
      sent = sendToRunningInstance();
      if (!sent) QThread::msleep(100);
    }
    if (sent) return 0;
    qWarning("amplia: instância única já existe, mas não respondeu");
    return 1;
  }
  if (instanceMutex.value == nullptr) {
    qWarning("amplia: não foi possível criar o mutex da instância única");
  }
#endif
  QLocalServer server;
  server.setSocketOptions(QLocalServer::UserAccessOption);
  if (!server.listen(instanceName)) {
    if (sendToRunningInstance()) return 0;
    // Fechar à força (flatpak kill, SIGKILL, encerrar pelo Gerenciador de Tarefas)
    // deixa o endpoint para trás. Como a sonda não achou ninguém vivo, ele é resto:
    // apaga e escuta de novo.
    QLocalServer::removeServer(instanceName);
    if (!server.listen(instanceName)) {
      qWarning("amplia: instância única indisponível (%s); abrir duas vai duplicar o player",
               qPrintable(server.errorString()));
    }
  }

  // A janela é recriável: "Reiniciar agora" (idioma) instala o tradutor e constrói uma
  // janela nova no mesmo processo. Nada de segundo processo: dentro do Flatpak não há
  // `flatpak run`, e o socket de instância única viraria corrida.
  auto current = std::make_shared<std::unique_ptr<MainWindow>>(
      std::make_unique<MainWindow>(nullptr, files.isEmpty()));
  (*current)->setRestartHandler([current] {
    (*current)->saveSettingsNow();
    wamp::ui::installTranslators(wamp::ui::languageFromSettings());
    auto fresh = std::make_unique<MainWindow>(nullptr, true);  // sessão anterior volta
    fresh->show();
    MainWindow* previous = current->release();  // troca a posse antes de destruir a antiga
    *current = std::move(fresh);
    previous->deleteLater();
  });
  // Servidor da instância única: cada conexão traz caminhos (um por linha) que
  // entram na playlist da janela que já está aberta.
  QObject::connect(&server, &QLocalServer::newConnection, &server, [&server, current] {
    while (QLocalSocket* socket = server.nextPendingConnection()) {
      // Um buffer por conexão: várias instâncias abrindo arquivos ao mesmo tempo
      // não podem misturar o que cada socket mandou.
      auto pending = std::make_shared<QByteArray>();
      QObject::connect(socket, &QLocalSocket::readyRead, socket,
                       [socket, pending] { pending->append(socket->readAll()); });
      QObject::connect(socket, &QLocalSocket::disconnected, socket, [socket, current, pending] {
        pending->append(socket->readAll());
        QByteArray payload = *pending;
        QStringList incoming;
        bool openPlaylist = false;
        bool openPreferences = false;
        const QStringList lines =
            QString::fromUtf8(payload).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString& line : lines) {
          if (line == QStringLiteral("\x1fplaylist")) {
            openPlaylist = true;
          } else if (line == QStringLiteral("\x1fpreferences")) {
            openPreferences = true;
          } else {
            incoming << line;
          }
        }
        if (!*current) {
          socket->deleteLater();
          return;
        }
        if (!incoming.isEmpty()) (*current)->addFiles(incoming);
        if ((*current)->isMinimized()) (*current)->showNormal();
        else (*current)->show();
        (*current)->raise();
        (*current)->activateWindow();
        if (openPlaylist) (*current)->showPlaylist(true);
        if (openPreferences) {
          QMetaObject::invokeMethod(current->get(), "openPreferences", Qt::QueuedConnection);
        }
        socket->deleteLater();
      });
    }
  });

  (*current)->show();

  // Escape de depuração: exercita o caminho de "Reiniciar agora" sem clicar no diálogo.
  if (AMPLIA_TEST_HOOK("AMPLIA_RESTART_TEST")) {
    QTimer::singleShot(1200, &app, [&app, current] {
      QSettings settings(wamp::ui::settingsFileForTests(), QSettings::IniFormat);
      settings.setValue(QStringLiteral("general/language"),
                        qEnvironmentVariable("AMPLIA_RESTART_TEST"));
      settings.sync();
      if (*current) (*current)->restartForLanguage();
    });
  }

  // Pasta na linha de comando entra pela varredura; arquivo toca direto.
  const bool firstIsFolder = !files.isEmpty() && QFileInfo(files.first()).isDir();
  if (firstIsFolder) {
    (*current)->addFiles(files);
  } else if (!files.isEmpty()) {
    (*current)->openFile(files.first());
    if (files.size() > 1) (*current)->addFiles(files.mid(1));
  }
  if (showPlaylist) (*current)->showPlaylist(true);
  if (showPreferences) {
    QMetaObject::invokeMethod(current->get(), "openPreferences", Qt::QueuedConnection);
  }

  return app.exec();
}
