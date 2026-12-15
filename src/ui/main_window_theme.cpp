#include "main_window_common.h"

using namespace wamp::ui::detail;

void MainWindow::applyThemeFromSettings() {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  const QString id =
      settings.value(QStringLiteral("appearance/theme"), QStringLiteral("grafite")).toString();
  savedThemes_ = wamp::ui::loadSavedThemes();
  const wamp::ui::Theme* saved = nullptr;
  for (const wamp::ui::Theme& theme : savedThemes_) {
    if (theme.id == id) saved = &theme;
  }
  if (saved != nullptr) {
    // Tema vindo de CSV: a paleta já está derivada, aplica direto.
    wamp::ui::setActiveTheme(*saved);
  } else if (id == QLatin1String("personalizado")) {
    wamp::ui::setActiveTheme(wamp::ui::makeCustom(customBackground(), customAccent(),
                                                  customSecondary(), customButtons(),
                                                  customContrast()));
  } else {
    wamp::ui::setActiveTheme(id);
  }
  qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
  if (titleBar_ != nullptr) titleBar_->applyTheme();
  syncThemeChecks();
}

QColor MainWindow::customBackground() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customBg"),
                               QStringLiteral("#232323")).toString());
}

QColor MainWindow::customAccent() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customAccent"),
                               QStringLiteral("#e0b050")).toString());
}

QColor MainWindow::customLevel(int index) const {
  static const char* const kKeys[4] = {"appearance/levelLow", "appearance/levelMid",
                                       "appearance/levelHigh", "appearance/levelPeak"};
  static const char* const kDefaults[4] = {"#3fbf5f", "#d8c93a", "#e08a2e", "#d94a3d"};
  const int slot = std::clamp(index, 0, 3);
  QSettings settings(settingsFile(), QSettings::IniFormat);
  const QColor color(settings.value(QString::fromLatin1(kKeys[slot]),
                                    QString::fromLatin1(kDefaults[slot]))
                         .toString());
  return color.isValid() ? color : QColor(QString::fromLatin1(kDefaults[slot]));
}

bool MainWindow::customLevelColorsEnabled() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return settings.value(QStringLiteral("appearance/levelColors"), true).toBool();
}

QColor MainWindow::customSecondary() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customSecondary"),
                               QStringLiteral("#d8d8d8")).toString());
}

QColor MainWindow::customButtons() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return QColor(settings.value(QStringLiteral("appearance/customButtons"),
                               QStringLiteral("#3a3a3a")).toString());
}

int MainWindow::customContrast() const {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  return settings.value(QStringLiteral("appearance/customContrast"), 100).toInt();
}

void MainWindow::setTheme(const QString& id) {
  if (id == QLatin1String("personalizado")) {
    wamp::ui::setActiveTheme(wamp::ui::makeCustom(customBackground(), customAccent(),
                                                  customSecondary(), customButtons(),
                                                  customContrast()));
  } else {
    wamp::ui::setActiveTheme(id);
  }
  qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("appearance/theme"), id);
  settings.sync();
  // Widgets que se pintam à mão (display, lista, botões redondos, curva do EQ) não
  // dependem do stylesheet: precisam de um update para ler a paleta nova.
  for (QWidget* widget : QApplication::allWidgets()) widget->update();
  syncThemeChecks();
}

void MainWindow::saveCurrentThemeAs() {
  // O editor guarda a paleta em "Personalizado"; para compartilhar (ou exportar em CSV) ela
  // precisa de nome e de arquivo próprio.
  const wamp::ui::Theme current = wamp::ui::activeTheme();
  const QColor background = current.customBackground.isValid() ? current.customBackground
                                                                : current.windowBg;
  const QColor accent =
      current.customAccent.isValid() ? current.customAccent : current.displayLit;
  const QColor secondary =
      current.customSecondary.isValid() ? current.customSecondary : current.windowText;
  const QColor buttons = current.customButtons.isValid() ? current.customButtons : current.controlBg;
  const int contrast = current.customContrast > 0 ? current.customContrast : 100;

  bool ok = false;
  const QString name = QInputDialog::getText(this, tr("Salvar tema"),
                                             tr("Nome do tema:"), QLineEdit::Normal,
                                             current.name, &ok)
                           .trimmed();
  if (!ok || name.isEmpty()) return;

  wamp::ui::Theme saved = wamp::ui::makeCustom(background, accent, secondary, buttons, contrast);
  saved.name = name;
  saved.id = wamp::ui::themeSlug(name);
  if (wamp::ui::loadSavedThemes().size() >= wamp::ui::kMaxSavedThemes) {
    QMessageBox::information(
        this, tr("Salvar tema"),
        tr("Limite de %1 temas personalizados atingido. Apague algum antes.")
            .arg(wamp::ui::kMaxSavedThemes));
    return;
  }
  QString error;
  if (!wamp::ui::saveThemeFile(saved, &error)) {
    QMessageBox::warning(this, tr("Salvar tema"), error);
    return;
  }
  savedThemes_ = wamp::ui::loadSavedThemes();
  refreshThemeDialog();
  statusBar()->showMessage(tr("Tema \"%1\" salvo").arg(name), 5000);
}

void MainWindow::importThemes() {
  const QString path = QFileDialog::getOpenFileName(
      this, tr("Importar temas"), QDir::homePath(), tr("CSV (*.csv)"));
  if (path.isEmpty()) return;

  QStringList warnings;
  QString error;
  const int count = wamp::ui::importThemesCsv(path, &warnings, &error);
  if (count < 0) {
    QMessageBox::warning(this, tr("Importar temas"), error);
    return;
  }
  savedThemes_ = wamp::ui::loadSavedThemes();
  refreshThemeDialog();
  QString message = tr("%1 tema(s) importado(s).").arg(count);
  if (!warnings.isEmpty()) {
    message += QStringLiteral("\n\n") + warnings.join(QLatin1Char('\n'));
  }
  QMessageBox::information(this, tr("Importar temas"), message);
}

void MainWindow::exportThemes() {
  if (savedThemes_.isEmpty()) {
    QMessageBox::information(this, tr("Exportar temas"),
                             tr("Não há temas personalizados salvos ainda."));
    return;
  }
  const QString path = QFileDialog::getSaveFileName(
      this, tr("Exportar temas"), QDir::homePath() + QStringLiteral("/temas-amplia.csv"),
      tr("CSV (*.csv)"));
  if (path.isEmpty()) return;
  QString error;
  if (!wamp::ui::exportThemesCsv(path, &error)) {
    QMessageBox::warning(this, tr("Exportar temas"), error);
    return;
  }
  statusBar()->showMessage(tr("%1 tema(s) exportado(s) em %2")
                               .arg(savedThemes_.size())
                               .arg(path),
                           6000);
}

void MainWindow::syncThemeChecks() {
  if (themeDialog_ == nullptr) return;
  themeDialog_->setThemes(savedThemes_, wamp::ui::activeTheme().id);
}

void MainWindow::refreshThemeDialog() {
  if (themeDialog_ == nullptr) return;
  savedThemes_ = wamp::ui::loadSavedThemes();
  themeDialog_->setThemes(savedThemes_, wamp::ui::activeTheme().id);
}

void MainWindow::applyThemeById(const QString& id) {
  for (const wamp::ui::Theme& theme : wamp::ui::allThemes()) {
    if (theme.id != id) continue;
    setTheme(id);
    if (themeDialog_ != nullptr) {
      themeDialog_->setColors(theme.windowBg, theme.accent, theme.windowText, theme.controlBg,
                              themeDialog_->contrastPercent());
      themeDialog_->setLevelColors(theme.levelLow, theme.levelMid, theme.levelHigh,
                                   theme.levelPeak, theme.levelColors);
    }
    return;
  }
  for (const wamp::ui::Theme& theme : savedThemes_) {
    if (theme.id != id) continue;
    // Tema salvo em disco: a paleta já está derivada, aplica direto.
    wamp::ui::setActiveTheme(theme);
    qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
    QSettings settings(settingsFile(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("appearance/theme"), id);
    for (QWidget* widget : QApplication::allWidgets()) widget->update();
    if (themeDialog_ != nullptr) {
      themeDialog_->setColors(theme.customBackground, theme.customAccent, theme.customSecondary,
                              theme.customButtons, theme.customContrast);
      themeDialog_->setLevelColors(theme.levelLow, theme.levelMid, theme.levelHigh,
                                   theme.levelPeak, theme.levelColors);
    }
    return;
  }
  if (id == QLatin1String("personalizado")) {
    applyCustomTheme(customBackground(), customAccent(), customSecondary(), customButtons(),
                     customContrast());
    if (themeDialog_ != nullptr) {
      themeDialog_->setColors(customBackground(), customAccent(), customSecondary(),
                              customButtons(), customContrast());
      themeDialog_->setLevelColors(customLevel(0), customLevel(1), customLevel(2), customLevel(3),
                                   customLevelColorsEnabled());
    }
  }
}

void MainWindow::applyCustomTheme(const QColor& background, const QColor& accent,
                                  const QColor& secondary, const QColor& buttons,
                                  int contrastPercent, const QColor& levelLow,
                                  const QColor& levelMid, const QColor& levelHigh,
                                  const QColor& levelPeak, bool levelColors) {
  wamp::ui::Theme theme =
      wamp::ui::makeCustom(background, accent, secondary, buttons, contrastPercent);
  // As quatro cores de nível não são derivadas das bases: verde/amarelo/laranja/vermelho
  // significam nível, e a base não tem essa informação. Vêm do diálogo ou das salvas.
  theme.levelLow = levelLow.isValid() ? levelLow : customLevel(0);
  theme.levelMid = levelMid.isValid() ? levelMid : customLevel(1);
  theme.levelHigh = levelHigh.isValid() ? levelHigh : customLevel(2);
  theme.levelPeak = levelPeak.isValid() ? levelPeak : customLevel(3);
  theme.levelColors = levelColors;
  wamp::ui::setActiveTheme(theme);
  qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
  for (QWidget* widget : QApplication::allWidgets()) widget->update();
}

void MainWindow::saveCustomTheme(const QColor& background, const QColor& accent,
                                 const QColor& secondary, const QColor& buttons,
                                 int contrastPercent, const QColor& levelLow,
                                 const QColor& levelMid, const QColor& levelHigh,
                                 const QColor& levelPeak, bool levelColors) {
  QSettings settings(settingsFile(), QSettings::IniFormat);
  settings.setValue(QStringLiteral("appearance/customBg"), background.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customAccent"), accent.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customSecondary"),
                    secondary.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customButtons"), buttons.name(QColor::HexRgb));
  settings.setValue(QStringLiteral("appearance/customContrast"), contrastPercent);
  const QColor levels[4] = {levelLow.isValid() ? levelLow : customLevel(0),
                            levelMid.isValid() ? levelMid : customLevel(1),
                            levelHigh.isValid() ? levelHigh : customLevel(2),
                            levelPeak.isValid() ? levelPeak : customLevel(3)};
  const char* const kKeys[4] = {"appearance/levelLow", "appearance/levelMid",
                                "appearance/levelHigh", "appearance/levelPeak"};
  for (int i = 0; i < 4; ++i) {
    settings.setValue(QString::fromLatin1(kKeys[i]), levels[i].name(QColor::HexRgb));
  }
  settings.setValue(QStringLiteral("appearance/levelColors"), levelColors);
  settings.setValue(QStringLiteral("appearance/theme"), QStringLiteral("personalizado"));
  settings.sync();
  syncThemeChecks();
}

void MainWindow::openThemeDialog() {
  if (themeDialog_ != nullptr) {
    themeDialog_->raise();
    themeDialog_->activateWindow();
    return;
  }

  themeBeforeEditor_ = wamp::ui::activeTheme();
  savedThemes_ = wamp::ui::loadSavedThemes();
  auto* dialog = new ThemeDialog(customBackground(), customAccent(), customSecondary(),
                                 customButtons(), customContrast(), this);
  // Não modal de propósito: com diálogo modal o KWin aplica o efeito "Dialog Parent" e
  // escurece a janela de trás — impossível julgar cor assim. Sem modalidade, o player
  // continua tocando, as barras animam e o transporte responde.
  dialog->setModal(false);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setMinimumSize(680, 420);
  themeDialog_ = dialog;
  dialog->setThemes(savedThemes_, wamp::ui::activeTheme().id);
  dialog->setLevelColors(customLevel(0), customLevel(1), customLevel(2), customLevel(3),
                         customLevelColorsEnabled());

  connect(dialog, &ThemeDialog::themeChosen, this, [this](const QString& id) {
    applyThemeById(id);
  });
  connect(dialog, &ThemeDialog::previewChanged, this, [this, dialog] {
    applyCustomTheme(dialog->background(), dialog->accent(), dialog->secondary(), dialog->buttons(),
                     dialog->contrastPercent(), dialog->levelLow(), dialog->levelMid(),
                     dialog->levelHigh(), dialog->levelPeak(), dialog->levelColorsEnabled());
  });
  connect(dialog, &ThemeDialog::revertRequested, this, [this] {
    wamp::ui::setActiveTheme(themeBeforeEditor_);
    qApp->setStyleSheet(wamp::ui::styleSheet(wamp::ui::activeTheme()));
    for (QWidget* widget : QApplication::allWidgets()) widget->update();
    syncThemeChecks();
  });
  connect(dialog, &ThemeDialog::saveAsRequested, this, [this] {
    saveCurrentThemeAs();
    refreshThemeDialog();
  });
  connect(dialog, &ThemeDialog::importRequested, this, [this] {
    importThemes();
    refreshThemeDialog();
  });
  connect(dialog, &ThemeDialog::exportRequested, this, [this] { exportThemes(); });
  connect(dialog, &ThemeDialog::sampleRequested, this, [this] { saveThemeSample(); });
  connect(dialog, &ThemeDialog::deleteRequested, this, [this, dialog](const QString& id) {
    const auto answer = QMessageBox::question(
        dialog, tr("Excluir tema"),
        tr("Excluir o tema \"%1\"? O arquivo CSV será apagado.")
            .arg(id),
        QMessageBox::Cancel | QMessageBox::Yes, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes) return;
    QString error;
    wamp::ui::removeThemeFile(id, &error);
    refreshThemeDialog();
  });
  connect(dialog, &QDialog::finished, this, [this, dialog] {
    themeDialog_ = nullptr;
    // Sem OK/Cancelar: tudo aplica na hora. Fechar mantém o que está na tela e grava a
    // paleta editada como "Personalizado" se ela foi mexida.
    if (wamp::ui::activeTheme().id == QLatin1String("personalizado")) {
      saveCustomTheme(dialog->background(), dialog->accent(), dialog->secondary(),
                      dialog->buttons(), dialog->contrastPercent(), dialog->levelLow(),
                      dialog->levelMid(), dialog->levelHigh(), dialog->levelPeak(),
                      dialog->levelColorsEnabled());
    }
  });

  dialog->show();
  dialog->raise();
  dialog->activateWindow();
}

void MainWindow::saveThemeSample() {
  const QString path = QFileDialog::getSaveFileName(
      this, tr("Modelo de CSV"), QDir::homePath() + QStringLiteral("/temas-amplia.csv"),
      tr("CSV (*.csv)"));
  if (path.isEmpty()) return;
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    statusBar()->showMessage(tr("Não foi possível gravar: %1").arg(file.errorString()), 6000);
    return;
  }
  file.write(wamp::ui::themeCsvSample().toUtf8());
  file.close();
  statusBar()->showMessage(tr("Modelo gravado em %1").arg(path), 6000);
}
