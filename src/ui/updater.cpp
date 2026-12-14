// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.

#include "updater.h"

#include "paths.h"
#include "translator.h"
#include "version.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <algorithm>

namespace wamp::ui {

namespace {

QNetworkRequest networkRequest(const QUrl& url) {
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Amplia/" AMPLIA_VERSION));
  request.setRawHeader("Accept", "application/vnd.github+json");
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  return request;
}

QList<int> versionParts(const QString& raw) {
  const QString normalized = normalizeVersion(raw);
  QString numeric;
  for (const QChar c : normalized) {
    if (c.isDigit() || c == QLatin1Char('.')) {
      numeric.append(c);
    } else {
      break;
    }
  }
  QList<int> parts;
  const QStringList pieces = numeric.split(QLatin1Char('.'), Qt::SkipEmptyParts);
  for (const QString& piece : pieces) parts.append(piece.toInt());
  return parts;
}

const ReleaseAsset* findAsset(const ReleaseInfo& release, const QString& name) {
  for (const ReleaseAsset& asset : release.assets) {
    if (asset.name.compare(name, Qt::CaseInsensitive) == 0) return &asset;
  }
  return nullptr;
}

QString hashForFile(const QByteArray& sums, const QString& fileName) {
  const QString text = QString::fromUtf8(sums);
  for (const QString& rawLine : text.split(QLatin1Char('\n'))) {
    const QString line = rawLine.trimmed();
    if (line.isEmpty()) continue;
    int split = 0;
    while (split < line.size() && !line.at(split).isSpace()) ++split;
    if (split == 0 || split >= line.size()) continue;
    const QString hash = line.left(split).trimmed().toLower();
    QString name = line.mid(split).trimmed();
    if (name.startsWith(QLatin1Char('*'))) name.remove(0, 1);
    if (QFileInfo(name).fileName().compare(fileName, Qt::CaseInsensitive) == 0 &&
        hash.size() == 64) {
      return hash;
    }
  }
  return {};
}

bool isFlatpak() {
  return QFileInfo::exists(QStringLiteral("/.flatpak-info")) ||
         qEnvironmentVariableIsSet("FLATPAK_ID");
}

QString platformAssetName(const QString& version) {
#if defined(Q_OS_WIN)
  return QStringLiteral("Amplia-%1-x86_64%2")
      .arg(version, wamp::paths::portable() ? QStringLiteral("-portable.zip")
                                            : QStringLiteral("-setup.exe"));
#elif defined(Q_OS_LINUX)
  QString suffix;
  if (!qEnvironmentVariable("APPIMAGE").isEmpty()) {
    suffix = QStringLiteral(".AppImage");
  } else if (QFileInfo::exists(QStringLiteral("/var/lib/dpkg")) ||
             QFileInfo::exists(QStringLiteral("/usr/bin/dpkg"))) {
    suffix = QStringLiteral(".deb");
  } else if (QFileInfo::exists(QStringLiteral("/usr/bin/rpm")) ||
             QFileInfo::exists(QStringLiteral("/var/lib/rpm"))) {
    suffix = QStringLiteral(".rpm");
  } else {
    suffix = QStringLiteral(".tar.gz");
  }
  return QStringLiteral("Amplia-%1-x86_64%2").arg(version, suffix);
#else
  Q_UNUSED(version);
  return {};
#endif
}

QString safeFileName(QString value) {
  for (QChar& c : value) {
    if (!c.isLetterOrNumber() && c != QLatin1Char('.') && c != QLatin1Char('-')) {
      c = QLatin1Char('_');
    }
  }
  return value;
}

bool writeScript(const QString& path, const QString& text) {
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
  // O PowerShell 5.1 lê .ps1 sem BOM como ANSI; com BOM ele respeita o UTF-8. Sem
  // isso, caminhos com acento (por exemplo %LOCALAPPDATA% de usuário com nome
  // acentuado) quebram o ajudante na primeira linha.
  if (path.endsWith(QStringLiteral(".ps1"), Qt::CaseInsensitive)) {
    const QByteArray bom("\xEF\xBB\xBF");
    if (file.write(bom) != bom.size()) return false;
  }
  const QByteArray bytes = text.toUtf8();
  return file.write(bytes) == bytes.size();
}

QString psQuote(QString value) {
  value.replace(QLatin1Char('\''), QStringLiteral("''"));
  return QLatin1Char('\'') + value + QLatin1Char('\'');
}

QString shQuote(QString value) {
  value.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
  return QLatin1Char('\'') + value + QLatin1Char('\'');
}

QString updateLogPath(const QString& cache) {
  return QDir(cache).filePath(QStringLiteral("update.log"));
}

}  // namespace

QString normalizeVersion(QString tag) {
  QString version = tag.trimmed();
  if (version.size() > 1 && (version.at(0) == QLatin1Char('v') ||
                             version.at(0) == QLatin1Char('V')) &&
      version.at(1).isDigit()) {
    version.remove(0, 1);
  }
  return version;
}

bool isNewerVersion(const QString& candidate, const QString& current) {
  const QList<int> a = versionParts(candidate);
  const QList<int> b = versionParts(current);
  if (a.isEmpty() || b.isEmpty()) return false;
  const int count = std::max(a.size(), b.size());
  for (int i = 0; i < count; ++i) {
    const int left = i < a.size() ? a.at(i) : 0;
    const int right = i < b.size() ? b.at(i) : 0;
    if (left != right) return left > right;
  }
  return false;
}

bool pendingUpdate(QString* version, QString* path) {
  QSettings settings(settingsFileForTests(), QSettings::IniFormat);
  const QString storedVersion = settings.value(QStringLiteral("update/pendingVersion")).toString();
  const QString storedPath = settings.value(QStringLiteral("update/pendingPath")).toString();
  const QFileInfo pendingInfo(storedPath);
  // Depois de atualizar, a versão instalada deixa de ser mais nova que a pendência: a
  // chave precisa morrer aqui, senão a nova versão oferece para sempre instalar a antiga
  // (e, se o usuário tiver atualizado por fora, até rebaixa o app).
  const bool stale = storedVersion.isEmpty() ||
                     !isNewerVersion(storedVersion, QStringLiteral(AMPLIA_VERSION));
  if (stale || storedPath.isEmpty() || !pendingInfo.exists() || !pendingInfo.isFile()) {
    settings.remove(QStringLiteral("update/pendingVersion"));
    settings.remove(QStringLiteral("update/pendingPath"));
    settings.remove(QStringLiteral("update/pendingSha256"));
    settings.remove(QStringLiteral("update/pendingSize"));
    return false;
  }
  if (version != nullptr) *version = storedVersion;
  if (path != nullptr) *path = storedPath;
  return true;
}

void clearPendingUpdate() {
  QSettings settings(settingsFileForTests(), QSettings::IniFormat);
  settings.remove(QStringLiteral("update/pendingVersion"));
  settings.remove(QStringLiteral("update/pendingPath"));
  settings.remove(QStringLiteral("update/pendingSha256"));
  settings.remove(QStringLiteral("update/pendingSize"));
}

UpdateChecker::UpdateChecker(QObject* parent)
    : QObject(parent), manager_(new QNetworkAccessManager(this)) {}

void UpdateChecker::checkLatest(Callback callback) {
  const QUrl url(
      QStringLiteral("https://api.github.com/repos/cassiofiorin/Amplia/releases/latest"));
  QNetworkReply* reply = manager_->get(networkRequest(url));
  connect(reply, &QNetworkReply::finished, this,
          [reply, callback = std::move(callback)]() {
            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QByteArray body = reply->readAll();
            const QNetworkReply::NetworkError errorCode = reply->error();
            const QString errorText = reply->errorString();
            reply->deleteLater();
            if (errorCode != QNetworkReply::NoError) {
              const QString message =
                  status == 404
                      ? QCoreApplication::translate("UpdateDialog", "O GitHub não informou uma release publicada.")
                      : QCoreApplication::translate("UpdateDialog", "Falha de rede: %1").arg(errorText);
              if (callback) callback(ReleaseInfo{}, message);
              return;
            }
            const QJsonDocument document = QJsonDocument::fromJson(body);
            if (!document.isObject()) {
              if (callback) callback(ReleaseInfo{}, QCoreApplication::translate("UpdateDialog", "Resposta inesperada do GitHub."));
              return;
            }
            const QJsonObject object = document.object();
            ReleaseInfo info;
            info.tag = object.value(QStringLiteral("tag_name")).toString();
            info.version = normalizeVersion(info.tag);
            info.notes = object.value(QStringLiteral("body")).toString();
            if (info.version.isEmpty()) {
              if (callback) callback(ReleaseInfo{}, QCoreApplication::translate("UpdateDialog", "Resposta inesperada do GitHub."));
              return;
            }
            const QJsonArray assets = object.value(QStringLiteral("assets")).toArray();
            for (const QJsonValue& value : assets) {
              const QJsonObject entry = value.toObject();
              ReleaseAsset asset;
              asset.name = entry.value(QStringLiteral("name")).toString();
              asset.url = QUrl(entry.value(QStringLiteral("browser_download_url")).toString());
              asset.size = static_cast<qint64>(
                  entry.value(QStringLiteral("size")).toDouble());
              if (!asset.name.isEmpty() && asset.url.isValid()) info.assets.append(asset);
            }
            if (callback) callback(info, QString());
          });
}

UpdateDialog::UpdateDialog(QWidget* parent)
    : QDialog(parent),
      currentVersion_(QStringLiteral(AMPLIA_VERSION)),
      net_(new QNetworkAccessManager(this)),
      checker_(new UpdateChecker(this)) {
  setWindowTitle(QCoreApplication::translate("UpdateDialog", "Atualizações do Amplia"));
  setMinimumWidth(540);
  resize(600, 480);

  auto* layout = new QVBoxLayout(this);
  heading_ = new QLabel(this);
  QFont bold = heading_->font();
  bold.setBold(true);
  bold.setPointSize(bold.pointSize() + 1);
  heading_->setFont(bold);
  layout->addWidget(heading_);

  notes_ = new QTextBrowser(this);
  notes_->setOpenExternalLinks(true);
  notes_->setMinimumHeight(180);
  layout->addWidget(notes_, 1);

  status_ = new QLabel(this);
  status_->setWordWrap(true);
  status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(status_);

  progress_ = new QProgressBar(this);
  progress_->setVisible(false);
  layout->addWidget(progress_);

  auto* buttons = new QHBoxLayout();
  buttons->addStretch(1);
  primary_ = new QPushButton(this);
  secondary_ = new QPushButton(this);
  buttons->addWidget(primary_);
  buttons->addWidget(secondary_);
  layout->addLayout(buttons);

  connect(primary_, &QPushButton::clicked, this, &UpdateDialog::onPrimary);
  connect(secondary_, &QPushButton::clicked, this, &UpdateDialog::onSecondary);
  beginCheck();
}

UpdateDialog::~UpdateDialog() {
  cancelDownload();
}

void UpdateDialog::setState(State state, const QString& heading, const QString& status,
                            const QString& primary, const QString& secondary) {
  state_ = state;
  heading_->setText(heading);
  status_->setText(status);
  primary_->setText(primary);
  primary_->setVisible(!primary.isEmpty());
  secondary_->setText(secondary);
  secondary_->setEnabled(true);
  const bool compact = state == State::Checking || state == State::UpToDate ||
                       state == State::Error || notes_->isHidden();
  resize(width(), compact ? 220 : 480);
}

void UpdateDialog::setError(const QString& title, const QString& message) {
  progress_->setVisible(false);
  setState(State::Error, title, message, QCoreApplication::translate("UpdateDialog", "Tentar novamente"), QCoreApplication::translate("UpdateDialog", "Fechar"));
}

void UpdateDialog::beginCheck() {
  availableVersion_.clear();
  notes_->clear();
  notes_->setVisible(false);
  progress_->setVisible(false);
  setState(State::Checking, QCoreApplication::translate("UpdateDialog", "Procurando atualizações…"), QString(), QString(),
           QCoreApplication::translate("UpdateDialog", "Fechar"));
  QPointer<UpdateDialog> self(this);
  checker_->checkLatest([self](const ReleaseInfo& release, const QString& error) {
    if (!self) return;
    self->handleChecked(release, error);
  });
}

void UpdateDialog::handleChecked(const ReleaseInfo& release, const QString& error) {
  if (!error.isEmpty()) {
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível verificar atualizações"), error);
    return;
  }
  if (!isNewerVersion(release.version, currentVersion_)) {
    notes_->setVisible(false);
    setState(State::UpToDate, QCoreApplication::translate("UpdateDialog", "O Amplia está atualizado."),
             QCoreApplication::translate("UpdateDialog", "Versão %1 — nenhuma atualização disponível.").arg(currentVersion_),
             QString(), QCoreApplication::translate("UpdateDialog", "Fechar"));
    return;
  }

  release_ = release;
  availableVersion_ = release.version;
  notes_->setMarkdown(release.notes);
  notes_->setVisible(!release.notes.trimmed().isEmpty());

  if (isFlatpak()) {
    setState(State::Flatpak, QCoreApplication::translate("UpdateDialog", "Nova versão %1 disponível").arg(release.version),
             QCoreApplication::translate("UpdateDialog", "O Amplia está instalado via Flatpak. Para atualizar, execute: "
                 "flatpak update io.github.cassiofiorin.Amplia"),
             QString(), QCoreApplication::translate("UpdateDialog", "Fechar"));
    return;
  }

  QString pendingVersion;
  QString pendingPath;
  if (pendingUpdate(&pendingVersion, &pendingPath) && pendingVersion == release.version) {
    pendingVersion_ = pendingVersion;
    pendingPath_ = pendingPath;
    setState(State::PendingInstall,
             QCoreApplication::translate("UpdateDialog", "Atualização %1 baixada").arg(release.version),
             QCoreApplication::translate("UpdateDialog", "A atualização está pronta para instalar."), QCoreApplication::translate("UpdateDialog", "Instalar agora"),
             QCoreApplication::translate("UpdateDialog", "Depois"));
    return;
  }

  const QString wanted = platformAssetName(release.version);
  if (wanted.isEmpty()) {
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "Esta plataforma não tem pacote de atualização."));
    return;
  }
  const ReleaseAsset* asset = findAsset(release, wanted);
  if (asset == nullptr) {
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "O release %1 não traz o arquivo %2 para esta plataforma.")
                 .arg(release.version, wanted));
    return;
  }
  chosenAsset_ = *asset;
  setState(State::Available, QCoreApplication::translate("UpdateDialog", "Nova versão %1 disponível").arg(release.version),
           QCoreApplication::translate("UpdateDialog", "Baixe a atualização para instalá-la."), QCoreApplication::translate("UpdateDialog", "Baixar atualização"),
           QCoreApplication::translate("UpdateDialog", "Depois"));
}

void UpdateDialog::savePending(const QString& version, const QString& path) {
  QSettings settings(settingsFileForTests(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("update/pendingVersion"), version);
  settings.setValue(QStringLiteral("update/pendingPath"), path);
  settings.setValue(QStringLiteral("update/pendingSha256"), expectedSha256_);
  settings.setValue(QStringLiteral("update/pendingSize"), chosenAsset_.size);
  settings.sync();
  pendingVersion_ = version;
  pendingPath_ = path;
}

void UpdateDialog::onPrimary() {
  switch (state_) {
    case State::Available:
      startDownload();
      break;
    case State::Downloaded:
    case State::PendingInstall:
      installNow();
      break;
    case State::Error:
      beginCheck();
      break;
    default:
      break;
  }
}

void UpdateDialog::onSecondary() {
  if (state_ == State::Downloading) return;
  accept();
}

void UpdateDialog::cancelDownload() {
  if (sumReply_ != nullptr) {
    QNetworkReply* reply = sumReply_;
    sumReply_ = nullptr;
    reply->abort();
    reply->deleteLater();
  }
  if (downloadReply_ != nullptr) {
    QNetworkReply* reply = downloadReply_;
    downloadReply_ = nullptr;
    reply->abort();
    reply->deleteLater();
  }
  if (file_ != nullptr) {
    QSaveFile* file = file_;
    file_ = nullptr;
    file->cancelWriting();
    file->deleteLater();
  }
  downloaded_ = 0;
}

void UpdateDialog::startDownload() {
  if (state_ != State::Available || chosenAsset_.name.isEmpty()) return;
  const ReleaseAsset* sums = findAsset(release_, QStringLiteral("SHA256SUMS"));
  if (sums == nullptr) {
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "O release não traz SHA256SUMS; a atualização foi recusada."));
    return;
  }
  primary_->setVisible(false);
  secondary_->setEnabled(false);
  progress_->setVisible(true);
  progress_->setRange(0, 0);
  progress_->setValue(0);
  status_->setText(QCoreApplication::translate("UpdateDialog", "Baixando a atualização…"));
  sumReply_ = net_->get(networkRequest(sums->url));
  connect(sumReply_, &QNetworkReply::finished, this, [this]() {
    if (sumReply_ == nullptr) return;
    QNetworkReply* reply = sumReply_;
    sumReply_ = nullptr;
    const QByteArray data = reply->readAll();
    const QNetworkReply::NetworkError errorCode = reply->error();
    const QString errorText = reply->errorString();
    reply->deleteLater();
    if (errorCode != QNetworkReply::NoError) {
      setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
               QCoreApplication::translate("UpdateDialog", "Falha ao baixar SHA256SUMS: %1").arg(errorText));
      return;
    }
    const QString hash = hashForFile(data, chosenAsset_.name);
    if (hash.isEmpty()) {
      setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
               QCoreApplication::translate("UpdateDialog", "O SHA256SUMS não contém %1.").arg(chosenAsset_.name));
      return;
    }
    beginAssetDownload(hash);
  });
}

void UpdateDialog::beginAssetDownload(const QString& expectedSha256) {
  expectedSha256_ = expectedSha256.toLower();
  const QString targetDir =
      QDir(wamp::paths::cacheDir()).filePath(QStringLiteral("atualizacoes"));
  if (!QDir().mkpath(targetDir)) {
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "Não foi possível criar a pasta de atualizações."));
    return;
  }
  pendingPath_ = QDir(targetDir).filePath(chosenAsset_.name);
  file_ = new QSaveFile(pendingPath_, this);
  if (!file_->open(QIODevice::WriteOnly)) {
    const QString errorText = file_->errorString();
    file_->deleteLater();
    file_ = nullptr;
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "Falha ao gravar a atualização: %1").arg(errorText));
    return;
  }
  downloaded_ = 0;
  state_ = State::Downloading;
  progress_->setRange(0, chosenAsset_.size > 0 ? 100 : 0);
  progress_->setValue(0);
  downloadReply_ = net_->get(networkRequest(chosenAsset_.url));
  connect(downloadReply_, &QNetworkReply::readyRead, this, [this]() {
    appendDownloadData();
  });
  connect(downloadReply_, &QNetworkReply::downloadProgress, this,
          [this](qint64 received, qint64 total) {
            if (progress_ == nullptr) return;
            if (total > 0) {
              progress_->setRange(0, 100);
              progress_->setValue(static_cast<int>(received * 100 / total));
            } else {
              progress_->setRange(0, 0);
            }
          });
  connect(downloadReply_, &QNetworkReply::finished, this,
          &UpdateDialog::finishDownload);
}

void UpdateDialog::appendDownloadData() {
  if (downloadReply_ == nullptr || file_ == nullptr) return;
  const QByteArray data = downloadReply_->readAll();
  if (data.isEmpty()) return;
  if (file_->write(data) != data.size()) {
    const QString errorText = file_->errorString();
    cancelDownload();
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "Falha ao gravar a atualização: %1").arg(errorText));
    return;
  }
  downloaded_ += data.size();
}

void UpdateDialog::finishDownload() {
  if (downloadReply_ == nullptr) return;
  appendDownloadData();
  if (downloadReply_ == nullptr) return;
  QNetworkReply* reply = downloadReply_;
  downloadReply_ = nullptr;
  const QNetworkReply::NetworkError errorCode = reply->error();
  const QString errorText = reply->errorString();
  reply->deleteLater();
  if (errorCode != QNetworkReply::NoError) {
    if (file_ != nullptr) {
      file_->cancelWriting();
      file_->deleteLater();
      file_ = nullptr;
    }
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "Falha ao baixar a atualização: %1").arg(errorText));
    return;
  }
  if (chosenAsset_.size > 0 && downloaded_ != chosenAsset_.size) {
    file_->cancelWriting();
    file_->deleteLater();
    file_ = nullptr;
    QFile::remove(pendingPath_);
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "O arquivo baixado tem tamanho diferente do esperado."));
    return;
  }
  if (!file_->commit()) {
    const QString writeError = file_->errorString();
    file_->deleteLater();
    file_ = nullptr;
    QFile::remove(pendingPath_);
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "Falha ao gravar a atualização: %1").arg(writeError));
    return;
  }
  file_->deleteLater();
  file_ = nullptr;

  QFile download(pendingPath_);
  if (!download.open(QIODevice::ReadOnly)) {
    QFile::remove(pendingPath_);
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "Falha ao ler a atualização baixada."));
    return;
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  hash.addData(&download);
  download.close();
  const QString actual = QString::fromLatin1(hash.result().toHex());
  if (actual.compare(expectedSha256_, Qt::CaseInsensitive) != 0) {
    QFile::remove(pendingPath_);
    setError(QCoreApplication::translate("UpdateDialog", "Não foi possível baixar a atualização"),
             QCoreApplication::translate("UpdateDialog", "O SHA-256 do arquivo baixado não confere."));
    return;
  }

  savePending(release_.version, pendingPath_);
  progress_->setVisible(false);
  setState(State::Downloaded, QCoreApplication::translate("UpdateDialog", "Atualização %1 baixada").arg(release_.version),
           QCoreApplication::translate("UpdateDialog", "A atualização foi baixada e verificada."), QCoreApplication::translate("UpdateDialog", "Instalar agora"),
           QCoreApplication::translate("UpdateDialog", "Depois"));
}

void UpdateDialog::installNow() {
  QString error;
  if (!confirmUpdateInstall(this, pendingVersion_, pendingPath_, &error)) {
    if (!error.isEmpty()) {
      setError(QCoreApplication::translate("UpdateDialog", "Não foi possível instalar a atualização"), error);
    }
    return;
  }
  installRequested_ = true;
  accept();
}

bool confirmUpdateInstall(QWidget* parent, const QString& version, const QString& path,
                          QString* error) {
  if (error != nullptr) error->clear();
  if (!QFileInfo::exists(path)) {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "O arquivo da atualização não existe mais.");
    return false;
  }
  QDialog dialog(parent);
  dialog.setWindowTitle(QCoreApplication::translate("UpdateDialog", "Instalar atualização"));
  dialog.setMinimumWidth(460);
  auto* layout = new QVBoxLayout(&dialog);
  auto* label = new QLabel(
      QCoreApplication::translate("UpdateDialog", "O Amplia será encerrado para instalar a atualização e reabrirá em seguida. "
          "Deseja continuar?"),
      &dialog);
  label->setWordWrap(true);
  layout->addWidget(label);
  auto* buttons = new QHBoxLayout();
  buttons->addStretch(1);
  auto* later = new QPushButton(QCoreApplication::translate("UpdateDialog", "Não, vou atualizar depois"), &dialog);
  auto* yes = new QPushButton(QCoreApplication::translate("UpdateDialog", "Sim, quero atualizar"), &dialog);
  later->setDefault(true);
  buttons->addWidget(later);
  buttons->addWidget(yes);
  layout->addLayout(buttons);
  QObject::connect(later, &QPushButton::clicked, &dialog, &QDialog::reject);
  QObject::connect(yes, &QPushButton::clicked, &dialog, &QDialog::accept);
  later->setFocus(Qt::OtherFocusReason);
  if (dialog.exec() != QDialog::Accepted) return false;
  // A pendência fica gravada até a nova versão rodar: se o ajudante não iniciar
  // ou falhar, o app volta na versão antiga e pode oferecer a instalação de novo.
  // Depois de uma atualização bem-sucedida, pendingUpdate() descarta a versão
  // antiga porque ela deixa de ser mais nova que a atual.
  return startUpdateInstaller(version, path, error);
}

bool startUpdateInstaller(const QString& version, const QString& file, QString* error) {
  if (error != nullptr) error->clear();
  const QFileInfo fileInfo(file);
  if (!fileInfo.exists() || !fileInfo.isFile()) {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "O arquivo da atualização não existe mais.");
    return false;
  }
  // O arquivo pode ter sido trocado no cache entre o download e o clique em Instalar.
  // Confere de novo, com o hash guardado quando o download terminou.
  QSettings pendingSettings(settingsFileForTests(), QSettings::IniFormat);
  const QString expectedHash =
      pendingSettings.value(QStringLiteral("update/pendingSha256")).toString().trimmed().toLower();
  const qint64 expectedSize =
      pendingSettings.value(QStringLiteral("update/pendingSize"), -1).toLongLong();
  if (expectedHash.size() != 64) {
    if (error != nullptr) {
      *error = QCoreApplication::translate(
          "UpdateDialog",
          "A atualização baixada não tem verificação registrada; baixe-a novamente.");
    }
    return false;
  }
  QFile pendingFile(file);
  if (!pendingFile.open(QIODevice::ReadOnly)) {
    if (error != nullptr) {
      *error = QCoreApplication::translate("UpdateDialog",
                                           "Não foi possível reler o arquivo da atualização.");
    }
    return false;
  }
  if (expectedSize > 0 && pendingFile.size() != expectedSize) {
    if (error != nullptr) {
      *error = QCoreApplication::translate(
          "UpdateDialog", "O arquivo da atualização tem tamanho diferente do baixado; baixe-o novamente.");
    }
    return false;
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  hash.addData(&pendingFile);
  pendingFile.close();
  if (QString::fromLatin1(hash.result().toHex()).compare(expectedHash, Qt::CaseInsensitive) != 0) {
    if (error != nullptr) {
      *error = QCoreApplication::translate(
          "UpdateDialog", "O arquivo da atualização mudou depois do download; baixe-o novamente.");
    }
    return false;
  }
  QString cache = wamp::paths::cacheDir();
  if (cache.isEmpty()) cache = QDir::tempPath();
  if (!QDir().mkpath(cache)) {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "Não foi possível criar a pasta de atualizações.");
    return false;
  }
  const QString log = updateLogPath(cache);
  const QString safeVersion = safeFileName(version);
  const QString lower = file.toLower();

#if defined(Q_OS_WIN)
  const QString helperPath = QDir(cache).filePath(
      QStringLiteral("update-%1.ps1").arg(safeVersion));
  const bool zip = lower.endsWith(QStringLiteral(".zip"));
  QString script = QStringLiteral(R"ps1($ErrorActionPreference = 'Stop'
$pidToWait = @PID@
$log = @LOG@
$file = @FILE@
$version = @VERSION@
$safeVersion = @SAFEVERSION@
$portable = @PORTABLE@
$appDir = @APPDIR@
$exe = @EXE@
$backupExe = ''
$backupDir = ''
function Write-Log([string]$message) {
  $stamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
  Add-Content -LiteralPath $log -Value ("{0} {1}" -f $stamp, $message)
}
try {
  $deadline = (Get-Date).AddSeconds(30)
  while ((Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) -and ((Get-Date) -lt $deadline)) {
    Start-Sleep -Milliseconds 200
  }
  if (Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) {
    Write-Log 'app still running after 30 s; update cancelled'
    exit 1
  }
  if (Test-Path -LiteralPath $exe) {
    $backupExe = "$exe.bak-$safeVersion"
    Copy-Item -LiteralPath $exe -Destination $backupExe -Force
  }
  if ($portable -eq '1') {
    # Backup completo do portátil: o zip cobre DLLs, plugins e temas, não só o exe.
    $backupDir = "$appDir.bak-$safeVersion"
    if (Test-Path -LiteralPath $backupDir) {
      Remove-Item -LiteralPath $backupDir -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $backupDir | Out-Null
    Get-ChildItem -LiteralPath $appDir -Force | Copy-Item -Destination $backupDir -Recurse -Force
    $temp = Join-Path ([IO.Path]::GetTempPath()) ("amplia-update-" + [guid]::NewGuid().ToString('N'))
    Expand-Archive -LiteralPath $file -DestinationPath $temp -Force
    Get-ChildItem -LiteralPath $temp -Force | Copy-Item -Destination $appDir -Recurse -Force
    Remove-Item -LiteralPath $temp -Recurse -Force
  } else {
    $setup = Start-Process -FilePath $file -ArgumentList '/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART' -Wait -PassThru
    if ($setup.ExitCode -ne 0) { throw ("installer exited with " + $setup.ExitCode) }
  }
} catch {
  $failureMessage = $_.Exception.Message
  try { Write-Log ("failed: " + $failureMessage) } catch {}
  if (($portable -eq '1') -and ($backupDir -ne '') -and (Test-Path -LiteralPath $backupDir)) {
    try {
      Get-ChildItem -LiteralPath $appDir -Force | Remove-Item -Recurse -Force
      Get-ChildItem -LiteralPath $backupDir -Force | Copy-Item -Destination $appDir -Recurse -Force
    } catch {
      try { Write-Log ("restore failed: " + $_.Exception.Message) } catch {}
    }
  } elseif (($backupExe -ne '') -and (Test-Path -LiteralPath $backupExe) -and (Test-Path -LiteralPath $exe)) {
    try {
      Copy-Item -LiteralPath $backupExe -Destination $exe -Force
    } catch {
      try { Write-Log ("restore failed: " + $_.Exception.Message) } catch {}
    }
  }
  # A restauração do portátil devolve o diretório inteiro, inclusive o log antigo;
  # registra a falha depois dela para o diagnóstico não desaparecer.
  try { Write-Log ("failed: " + $failureMessage) } catch {}
  if (Test-Path -LiteralPath $exe) {
    try { Start-Process -FilePath $exe } catch { try { Write-Log ("reopen failed: " + $_.Exception.Message) } catch {} }
  }
  exit 1
}
# Chegou aqui: a instalação deu certo. Reabrir e registrar são best-effort; uma
# falha de log ou de reabertura não pode desfazer uma atualização já concluída.
try { Start-Process -FilePath $exe } catch { try { Write-Log ("reopen failed: " + $_.Exception.Message) } catch {} }
try { Write-Log "update $version installed" } catch {}
if (($backupDir -ne '') -and (Test-Path -LiteralPath $backupDir)) {
  try { Remove-Item -LiteralPath $backupDir -Recurse -Force } catch { try { Write-Log ("backup cleanup failed: " + $_.Exception.Message) } catch {} }
}
if (($backupExe -ne '') -and (Test-Path -LiteralPath $backupExe)) {
  try { Remove-Item -LiteralPath $backupExe -Force } catch { try { Write-Log ("backup cleanup failed: " + $_.Exception.Message) } catch {} }
}
)ps1");
  script.replace(QStringLiteral("@PID@"), QString::number(QCoreApplication::applicationPid()));
  script.replace(QStringLiteral("@LOG@"), psQuote(log));
  script.replace(QStringLiteral("@FILE@"), psQuote(file));
  script.replace(QStringLiteral("@VERSION@"), psQuote(version));
  script.replace(QStringLiteral("@SAFEVERSION@"), psQuote(safeVersion));
  script.replace(QStringLiteral("@PORTABLE@"), psQuote(zip ? QStringLiteral("1")
                                                           : QStringLiteral("0")));
  script.replace(QStringLiteral("@APPDIR@"),
                 psQuote(QCoreApplication::applicationDirPath()));
  script.replace(QStringLiteral("@EXE@"), psQuote(QCoreApplication::applicationFilePath()));
  if (!writeScript(helperPath, script)) {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "Não foi possível preparar o atualizador.");
    return false;
  }
  QString program = QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
  if (program.isEmpty()) program = QStringLiteral("powershell.exe");
  if (!QProcess::startDetached(program, {QStringLiteral("-NoProfile"),
                                         QStringLiteral("-ExecutionPolicy"),
                                         QStringLiteral("Bypass"),
                                         QStringLiteral("-WindowStyle"),
                                         QStringLiteral("Hidden"),
                                         QStringLiteral("-File"), helperPath})) {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "Não foi possível iniciar o atualizador.");
    return false;
  }
  return true;
#elif defined(Q_OS_LINUX)
  const QString helperPath = QDir(cache).filePath(
      QStringLiteral("update-%1.sh").arg(safeVersion));
  QString action;
  const QString appImage = qEnvironmentVariable("APPIMAGE");
  if (lower.endsWith(QStringLiteral(".appimage"))) {
    if (appImage.isEmpty()) {
      if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "O caminho do AppImage não está disponível.");
      return false;
    }
    action = QStringLiteral(
                 "target=@TARGET@\nfile=@FILE@\nbackup=\"$target.bak-@VERSION@\"\n"
                 "if cp -f \"$target\" \"$backup\" && cp -f \"$file\" \"$target\" && "
                 "chmod +x \"$target\"; then\n"
                 "  \"$target\" >/dev/null 2>&1 &\n"
                 "  echo \"$(date '+%F %T') update @VERSION@ installed\" >> @LOG@\n"
                 "else\n"
                 "  if [ -f \"$backup\" ]; then cp -f \"$backup\" \"$target\"; fi\n"
                 "  echo \"$(date '+%F %T') failed to install update @VERSION@\" >> @LOG@\n"
                 "  exit 1\n"
                 "fi\n")
                 .replace(QStringLiteral("@TARGET@"), shQuote(appImage))
                 .replace(QStringLiteral("@FILE@"), shQuote(file))
                 .replace(QStringLiteral("@VERSION@"), safeVersion)
                 .replace(QStringLiteral("@LOG@"), shQuote(log));
  } else if (lower.endsWith(QStringLiteral(".deb")) ||
             lower.endsWith(QStringLiteral(".rpm"))) {
    action = QStringLiteral(
                 "if xdg-open @FILE@ >> @LOG@ 2>&1; then\n"
                 "  echo \"$(date '+%F %T') opened package update @VERSION@\" >> @LOG@\n"
                 "else\n"
                 "  echo \"$(date '+%F %T') failed to open package update @VERSION@\" >> @LOG@\n"
                 "  exit 1\n"
                 "fi\n")
                 .replace(QStringLiteral("@FILE@"), shQuote(file))
                 .replace(QStringLiteral("@VERSION@"), safeVersion)
                 .replace(QStringLiteral("@LOG@"), shQuote(log));
  } else if (lower.endsWith(QStringLiteral(".tar.gz"))) {
    action = QStringLiteral(
                 "if xdg-open @DIR@ >> @LOG@ 2>&1; then\n"
                 "  echo \"$(date '+%F %T') opened update folder @VERSION@\" >> @LOG@\n"
                 "else\n"
                 "  echo \"$(date '+%F %T') failed to open update folder @VERSION@\" >> @LOG@\n"
                 "  exit 1\n"
                 "fi\n")
                 .replace(QStringLiteral("@DIR@"), shQuote(QFileInfo(file).absolutePath()))
                 .replace(QStringLiteral("@VERSION@"), safeVersion)
                 .replace(QStringLiteral("@LOG@"), shQuote(log));
  } else {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "Esta plataforma não tem pacote de atualização.");
    return false;
  }
  QString script = QStringLiteral(R"sh(#!/bin/sh
pid=@PID@
log=@LOG@
i=0
while kill -0 "$pid" 2>/dev/null; do
  i=$((i+1))
  if [ "$i" -ge 300 ]; then
    echo "$(date '+%F %T') app still running after 30 s; update cancelled" >> "$log"
    exit 1
  fi
  sleep 0.1
done
)sh");
  script.replace(QStringLiteral("@PID@"), QString::number(QCoreApplication::applicationPid()));
  script.replace(QStringLiteral("@LOG@"), shQuote(log));
  script += action;
  if (!writeScript(helperPath, script)) {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "Não foi possível preparar o atualizador.");
    return false;
  }
  if (!QProcess::startDetached(QStringLiteral("/bin/sh"), {helperPath})) {
    if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "Não foi possível iniciar o atualizador.");
    return false;
  }
  return true;
#else
  Q_UNUSED(version);
  Q_UNUSED(lower);
  if (error != nullptr) *error = QCoreApplication::translate("UpdateDialog", "Esta plataforma não tem pacote de atualização.");
  return false;
#endif
}

}  // namespace wamp::ui
