#include "bookmarks.h"

#include "main_window_helpers.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace wamp::ui {

QString formatBookmarkTime(std::int64_t ms) {
  const qint64 seconds = ms > 0 ? ms / 1000 : 0;
  const qint64 hours = seconds / 3600;
  const qint64 minutes = (seconds % 3600) / 60;
  const qint64 secs = seconds % 60;
  if (hours > 0) {
    return QStringLiteral("%1:%2:%3")
        .arg(hours)
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
  }
  return QStringLiteral("%1:%2")
      .arg(minutes)
      .arg(secs, 2, 10, QLatin1Char('0'));
}

QVector<Bookmark> loadBookmarks() {
  QVector<Bookmark> bookmarks;
  const QString file = detail::settingsFile();
  if (!QFile::exists(file)) return bookmarks;
  QSettings settings(file, QSettings::IniFormat);
  const QByteArray raw = settings.value(QStringLiteral("bookmarks/items")).toByteArray();
  if (raw.isEmpty()) return bookmarks;
  const QJsonDocument document = QJsonDocument::fromJson(raw);
  if (!document.isArray()) return bookmarks;
  for (const QJsonValue& value : document.array()) {
    const QJsonObject row = value.toObject();
    const QString path = row.value(QStringLiteral("path")).toString();
    if (path.isEmpty()) continue;
    Bookmark bookmark;
    bookmark.path = path;
    bookmark.title = row.value(QStringLiteral("title")).toString();
    if (bookmark.title.isEmpty()) bookmark.title = detail::baseName(path.toStdString());
    bookmark.positionMs =
        static_cast<std::int64_t>(row.value(QStringLiteral("positionMs")).toDouble());
    if (bookmark.positionMs < 0) bookmark.positionMs = 0;
    bookmarks.push_back(bookmark);
  }
  return bookmarks;
}

bool saveBookmarks(const QVector<Bookmark>& bookmarks) {
  QSettings settings(detail::settingsFile(), QSettings::IniFormat);
  QJsonArray rows;
  for (const Bookmark& bookmark : bookmarks) {
    if (bookmark.path.isEmpty()) continue;
    QJsonObject row;
    row.insert(QStringLiteral("path"), bookmark.path);
    row.insert(QStringLiteral("title"), bookmark.title);
    row.insert(QStringLiteral("positionMs"), static_cast<double>(bookmark.positionMs));
    rows.append(row);
  }
  if (rows.isEmpty()) {
    settings.remove(QStringLiteral("bookmarks/items"));
  } else {
    settings.setValue(
        QStringLiteral("bookmarks/items"),
        QString::fromUtf8(QJsonDocument(rows).toJson(QJsonDocument::Compact)));
  }
  settings.sync();
  return settings.status() == QSettings::NoError;
}

}  // namespace wamp::ui
