// Copyright (c) 2026 Cassio Fiorin. GPL-3.0-or-later; ver COPYING.
//
// Atualização do Amplia pelas releases do GitHub (D-170): consulta a última release,
// baixa o pacote da plataforma apenas por clique, confere tamanho/SHA-256 contra o
// SHA256SUMS publicado e entrega a instalação a um ajudante que espera o app fechar.

#pragma once

#include <QDialog>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>

class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QProgressBar;
class QPushButton;
class QSaveFile;
class QTextBrowser;

namespace wamp::ui {

struct ReleaseAsset {
  QString name;
  QUrl url;
  qint64 size = 0;
};

struct ReleaseInfo {
  QString tag;
  QString version;
  QString notes;
  QList<ReleaseAsset> assets;
};

/// "v1.3.10" -> "1.3.10"; tira espaços e o prefixo "v" quando seguir um número.
QString normalizeVersion(QString tag);
/// Comparação numérica por componentes (1.3.10 > 1.3.9), não comparação de texto.
bool isNewerVersion(const QString& candidate, const QString& current);

/// Atualização baixada e pendente. O hash e o tamanho também ficam guardados para
/// conferir o arquivo outra vez imediatamente antes de instalar.
bool pendingUpdate(QString* version, QString* path);
void clearPendingUpdate();

/// Mostra a confirmação de encerramento e, se aceita, inicia o ajudante.
/// Retorna true quando o ajudante foi iniciado; em falha preenche error.
bool confirmUpdateInstall(QWidget* parent, const QString& version, const QString& path,
                          QString* error);

/// Prepara o script por plataforma e o inicia desacoplado do processo atual.
bool startUpdateInstaller(const QString& version, const QString& file, QString* error);

class UpdateChecker final : public QObject {
 public:
  using Callback = std::function<void(const ReleaseInfo&, const QString&)>;

  explicit UpdateChecker(QObject* parent = nullptr);

  /// GET assíncrono em releases/latest; o callback nunca é chamado se este objeto morrer.
  void checkLatest(Callback callback);

 private:
  QNetworkAccessManager* manager_ = nullptr;
};

class UpdateDialog final : public QDialog {
 public:
  explicit UpdateDialog(QWidget* parent = nullptr);
  ~UpdateDialog() override;

  /// true quando o usuário confirmou e o ajudante de instalação já foi iniciado.
  bool installRequested() const { return installRequested_; }
  /// Versão detectada como mais nova, se houver (para o aviso do rodapé).
  QString availableVersion() const { return availableVersion_; }

 private:
  enum class State {
    Checking,
    Available,
    Downloading,
    Downloaded,
    UpToDate,
    Error,
    Flatpak,
    PendingInstall,
  };

  void beginCheck();
  void handleChecked(const ReleaseInfo& release, const QString& error);
  void startDownload();
  void beginAssetDownload(const QString& expectedSha256);
  void appendDownloadData();
  void finishDownload();
  void setError(const QString& title, const QString& message);
  void setState(State state, const QString& heading, const QString& status,
                const QString& primary, const QString& secondary);
  void savePending(const QString& version, const QString& path);
  void onPrimary();
  void onSecondary();
  void installNow();
  void cancelDownload();

  State state_ = State::Checking;
  QString currentVersion_;
  QString availableVersion_;
  QString pendingVersion_;
  QString pendingPath_;
  QString expectedSha256_;
  ReleaseInfo release_;
  ReleaseAsset chosenAsset_;
  bool installRequested_ = false;

  QNetworkAccessManager* net_ = nullptr;
  UpdateChecker* checker_ = nullptr;
  QLabel* heading_ = nullptr;
  QLabel* status_ = nullptr;
  QTextBrowser* notes_ = nullptr;
  QProgressBar* progress_ = nullptr;
  QPushButton* primary_ = nullptr;
  QPushButton* secondary_ = nullptr;

  QNetworkReply* sumReply_ = nullptr;
  QNetworkReply* downloadReply_ = nullptr;
  QSaveFile* file_ = nullptr;
  qint64 downloaded_ = 0;
};

}  // namespace wamp::ui
