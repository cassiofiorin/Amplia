#pragma once

// Includes comuns aos arquivos da janela principal e aos controladores. Antes tudo
// isso vivia no topo de main_window.cpp; com a divisão em arquivos, cada um inclui este.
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
#include <QAbstractSpinBox>
#include <QCheckBox>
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
#include <QFrame>
#include <QStyle>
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
#include <QTextEdit>
#include <QPlainTextEdit>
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

#include "main_window_helpers.h"
#include "queue_controller.h"
#include "library_controller.h"
#include "playlist_controller.h"

using wamp::ui::isAudioFile;
using wamp::ui::isPlaylistFile;
