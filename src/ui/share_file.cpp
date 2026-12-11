#include "share_file.h"

#include <QCoreApplication>
#include <QFile>
#include <QSaveFile>

namespace wamp::ui {
namespace {

// Texto de arquivo é traduzido pelo contexto, não pelo QObject de cada classe: assim o
// lupdate vê as mensagens e elas existem uma vez só.
QString tr(const char* text) {
  return QCoreApplication::translate("wamp::ui::ShareFile", text);
}

QString wrongFormat() {
  return tr("Este arquivo não é do formato que o Amplia conhece (esperado: \"%1\").")
      .arg(QString::fromUtf8(wamp::kShareTitle));
}

}  // namespace

bool writeShareFile(const QString& path, const std::vector<wamp::ShareRow>& rows,
                    QString* error) {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    if (error != nullptr) *error = tr("Não foi possível abrir o arquivo.");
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
    if (error != nullptr) *error = tr("Não foi possível gravar o arquivo.");
    return false;
  }
  return true;
}

bool readShareFile(const QString& path, std::vector<wamp::ShareRow>* rows, int* broken,
                   QString* error, qint64 maxBytes) {
  if (rows == nullptr) return false;
  rows->clear();
  if (broken != nullptr) *broken = 0;
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    if (error != nullptr) *error = tr("Não foi possível ler o arquivo.");
    return false;
  }
  // O arquivo vem de fora: tamanho e tipo são a primeira barreira. Sem isso, um arquivo
  // gigante ou um dispositivo (o usuário pode escolher qualquer caminho) viraria memória
  // consumida antes de qualquer validação de conteúdo.
  if (file.size() > maxBytes) {
    if (error != nullptr) {
      *error = QCoreApplication::translate("wamp::ui::ShareFile",
                                        "Arquivo grande demais para ser um dataset de análises.");
    }
    return false;
  }
  const QByteArray raw = file.readAll();
  if (raw.contains('\0')) {
    if (error != nullptr) *error = QCoreApplication::translate("wamp::ui::ShareFile", "O arquivo não é texto.");
    return false;
  }
  const QStringList lines = QString::fromUtf8(raw).split(QLatin1Char('\n'));
  if (lines.size() > kShareFileMaxLines) {
    if (error != nullptr) {
      *error = QCoreApplication::translate("wamp::ui::ShareFile",
                                        "Arquivo com linhas demais para ser um dataset de análises.");
    }
    return false;
  }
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
    if (static_cast<int>(rows->size()) > kShareFileMaxWorks) {
      rows->clear();
      if (error != nullptr) {
        *error = QCoreApplication::translate(
            "wamp::ui::ShareFile",
            "Arquivo com obras demais para ser um dataset de análises.");
      }
      return false;
    }
  }
  if (!headerSeen) {
    if (error != nullptr) *error = wrongFormat();
    return false;
  }
  return true;
}

}  // namespace wamp::ui
