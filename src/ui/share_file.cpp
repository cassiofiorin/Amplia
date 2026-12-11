#include "share_file.h"

#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>

namespace wamp::ui {
namespace {

// Texto de arquivo é traduzido pelo contexto, não pelo QObject de cada classe: assim o
// lupdate vê as mensagens e elas existem uma vez só.
QString trShare(const char* text) {
  return QCoreApplication::translate("wamp::ui::ShareFile", text);
}

QString wrongFormat() {
  return trShare("Este arquivo não é do formato que o Amplia conhece (esperado: \"%1\").")
      .arg(QString::fromUtf8(wamp::kShareTitle));
}

}  // namespace

bool writeShareFile(const QString& path, const std::vector<wamp::ShareRow>& rows,
                    QString* error) {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    if (error != nullptr) *error = trShare("Não foi possível abrir o arquivo.");
    return false;
  }
  QByteArray body;
  body += wamp::kShareTitle;
  body += '\n';
  body += wamp::kShareColumns;
  body += '\n';
  for (const wamp::ShareRow& row : rows) {
    body += QByteArray::fromStdString(wamp::shareLine(row));
    body += '\n';
  }
  file.write(body);
  if (!file.commit()) {
    if (error != nullptr) *error = trShare("Não foi possível gravar o arquivo.");
    return false;
  }
  return true;
}

bool readShareFile(const QString& path, std::vector<wamp::ShareRow>* rows, int* broken,
                   QString* error) {
  if (rows == nullptr) return false;
  rows->clear();
  if (broken != nullptr) *broken = 0;
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    if (error != nullptr) *error = trShare("Não foi possível ler o arquivo.");
    return false;
  }
  const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
  bool headerSeen = false;
  for (const QString& raw : lines) {
    const QString line = raw.trimmed();
    if (line.isEmpty()) continue;
    if (line.startsWith(QLatin1Char('#'))) {
      if (!headerSeen) {
        if (!wamp::isShareHeader(line.toStdString())) {
          if (error != nullptr) *error = wrongFormat();
          return false;
        }
        headerSeen = true;
      }
      continue;
    }
    if (!headerSeen) {
      // Dado antes do cabeçalho: o arquivo não é nosso.
      if (error != nullptr) *error = wrongFormat();
      return false;
    }
    wamp::ShareRow row;
    std::string reason;
    if (!wamp::parseShareLine(line.toStdString(), &row, &reason)) {
      if (broken != nullptr) ++*broken;
      continue;
    }
    rows->push_back(std::move(row));
  }
  if (!headerSeen) {
    if (error != nullptr) *error = wrongFormat();
    return false;
  }
  return true;
}

}  // namespace wamp::ui
