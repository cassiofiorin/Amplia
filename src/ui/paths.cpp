#include "paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#ifdef _WIN32
#include <windows.h>
#endif

namespace wamp::paths {
namespace {

QString applicationDataDir() {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

/// Pasta do executável. No Windows usa GetModuleFileName direto porque o main() lê a
/// INI antes de existir QCoreApplication (aí applicationDirPath() devolve vazio e o
/// "não é portátil" ficava congelado no static de portable()).
QString executableDir() {
#ifdef _WIN32
  // O caminho do exe pode passar de MAX_PATH (nomes longos/perfis antigos).
  // GetModuleFileNameW devolve ERROR_INSUFFICIENT_BUFFER e trunca; cresce o buffer.
  std::wstring buffer(MAX_PATH, L'\0');
  for (;;) {
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                            static_cast<DWORD>(buffer.size()));
    if (length == 0) break;
    if (length < buffer.size()) {
      return QFileInfo(QString::fromWCharArray(buffer.data(), static_cast<int>(length))).absolutePath();
    }
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) break;
    buffer.resize(buffer.size() * 2);
  }
#endif
  return QCoreApplication::applicationDirPath();
}

bool markerPresent() {
  if (qEnvironmentVariableIsSet("AMPLIA_PORTABLE")) return true;
  const QString marker = executableDir() + QStringLiteral("/portable.txt");
  return QFileInfo::exists(marker);
}

/// Pasta "data" ao lado do executável. Devolve vazio quando não dá para gravar ali (exe em
/// pasta somente-leitura, por exemplo): aí o chamador cai no caminho padrão em vez de não
/// ter onde salvar.
QString portableDataDir() {
  const QString base = executableDir() + QStringLiteral("/data");
  if (!QDir().mkpath(base)) return QString();
  const QString probePath = base + QStringLiteral("/.writable");
  QFile probe(probePath);
  if (!probe.open(QIODevice::WriteOnly)) return QString();
  probe.close();
  probe.remove();
  return base;
}

}  // namespace

bool portable() {
  static const bool value = markerPresent();
  return value;
}

QString dataDir() {
  static const QString dir = portable() ? portableDataDir() : QString();
  if (!dir.isEmpty()) return dir;
  return applicationDataDir();
}

QString configDir() {
  static const QString dir = [] {
    if (portable()) {
      const QString base = dataDir();
      if (!base.isEmpty() && base != applicationDataDir()) return base;
    }
    QString path = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (path.isEmpty()) path = QDir::homePath() + QStringLiteral("/.config");
    return path + QStringLiteral("/amplia");
  }();
  return dir;
}

QString cacheDir() {
  static const QString dir = [] {
    if (portable()) {
      const QString base = dataDir();
      if (!base.isEmpty() && base != applicationDataDir()) {
        const QString cache = base + QStringLiteral("/cache");
        QDir().mkpath(cache);
        return cache;
      }
    }
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
  }();
  return dir;
}

QString configFile() { return configDir() + QStringLiteral("/amplia.ini"); }

}  // namespace wamp::paths
