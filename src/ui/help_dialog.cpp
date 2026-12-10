#include "help_dialog.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QFile>
#include <QHBoxLayout>
#include <QStringList>
#include <QListWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextFormat>
#include <QSplitter>
#include <QVBoxLayout>

#include "translator.h"

namespace wamp::ui {
namespace {

/// Sufixo do idioma ativo. Só existem dois arquivos hoje; idioma sem ajuda cai no inglês,
/// que é a aposta razoável para quem não lê português.
QString helpSuffix() {
  const QString code = activeLanguageCode();
  if (code.isEmpty() || code.startsWith(QLatin1String("pt"))) return QStringLiteral("pt");
  return QStringLiteral("en");
}

QString readResource(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return QString();
  return QString::fromUtf8(file.readAll());
}

}  // namespace

QString helpText() {
  const QString path = QStringLiteral(":/help/ajuda-%1.md").arg(helpSuffix());
  const QString text = readResource(path);
  if (!text.isEmpty()) return text;
  // Recurso ausente é erro de empacotamento, não de tradução: avisa em vez de mostrar vazio.
  return QStringLiteral("# Ajuda\n\nO texto da ajuda não foi encontrado no pacote (%1).").arg(path);
}

QString translationCredits() {
  const QString text = readResource(QStringLiteral(":/help/idiomas.txt"));
  // pt_BR vira "PT-BR", en vira "EN": o rótulo é o que o usuário reconhece, não o código.
  const auto label = [](const QString& code) {
    const QString upper = code.toUpper();
    return upper == QLatin1String("PT_BR") || upper == QLatin1String("PT") ? QStringLiteral("PT-BR")
                                                                          : upper;
  };
  QStringList parts;
  for (const QString& line : text.split('\n')) {
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith('#')) continue;
    const QStringList fields = trimmed.split('|');
    if (fields.size() < 2) continue;
    QString entry = label(fields[0].trimmed());
    const bool native = fields.size() > 2 && fields[2].trimmed().compare(QStringLiteral("nativo"),
                                                                        Qt::CaseInsensitive) == 0;
    if (native) {
      entry += QLatin1Char(' ') +
               QCoreApplication::translate("wamp::ui::HelpDialog", "(Nativo)");
    }
    const QString name = fields[1].trimmed();
    entry += QLatin1Char(' ') +
             (name == QStringLiteral("—")
                  ? QCoreApplication::translate("wamp::ui::HelpDialog", "aberta — mande a sua num PR")
                  : name);
    parts << entry;
  }
  return parts.join(QStringLiteral("; "));
}

HelpDialog::HelpDialog(QWidget* parent) : QDialog(parent) {
  setWindowTitle(tr("Ajuda do Amplia"));
  setAttribute(Qt::WA_DeleteOnClose, false);
  resize(820, 660);

  view_ = new QTextBrowser(this);
  view_->setOpenExternalLinks(true);
  view_->setMarkdown(helpText());

  // Índice à esquerda, montado do documento: nada de lista paralela para manter em dia —
  // um título novo no Markdown vira uma entrada sozinho, nos dois idiomas.
  index_ = new QListWidget(this);
  index_->setMinimumWidth(180);
  index_->setMaximumWidth(260);
  index_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  index_->setWordWrap(true);
  buildIndex();
  connect(index_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
    if (item == nullptr) return;
    const int position = item->data(Qt::UserRole).toInt();
    QTextCursor cursor(view_->document());
    cursor.setPosition(position);
    view_->setTextCursor(cursor);
    view_->ensureCursorVisible();
  });

  auto* splitter = new QSplitter(Qt::Horizontal, this);
  splitter->addWidget(index_);
  splitter->addWidget(view_);
  splitter->setStretchFactor(0, 0);
  splitter->setStretchFactor(1, 1);
  splitter->setSizes({200, 620});

  auto* footer = new QDialogButtonBox(QDialogButtonBox::Close, this);
  connect(footer, &QDialogButtonBox::rejected, this, &QDialog::reject);
  // O texto padrão do "Fechar" vem do tema do desktop, que pode estar em outro idioma que
  // não o escolhido no app: fixar em tr() mantém a janela coerente.
  if (QPushButton* close = footer->button(QDialogButtonBox::Close)) close->setText(tr("Fechar"));
  // O texto é a razão da janela: os botões ficam discretos, encostados à direita.
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(12, 12, 12, 12);
  layout->setSpacing(8);
  layout->addWidget(splitter, 1);
  layout->addWidget(footer);
}

void HelpDialog::buildIndex() {
  // Um heading no Markdown do Qt vira um bloco com headingLevel 1 ou 2. O índice usa os
  // dois: nível 1 é seção, nível 2 é subseção, com recuo. O texto do bloco é o rótulo.
  QTextDocument* document = view_->document();
  for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
    const int level = block.blockFormat().headingLevel();
    if (level != 1 && level != 2) continue;
    const QString title = block.text().trimmed();
    if (title.isEmpty()) continue;
    auto* item = new QListWidgetItem(level == 2 ? QStringLiteral("   ") + title : title, index_);
    item->setData(Qt::UserRole, block.position());
    item->setToolTip(title);
    if (level == 2) {
      QFont font = item->font();
      font.setBold(false);
      item->setFont(font);
    } else {
      QFont font = item->font();
      font.setBold(true);
      item->setFont(font);
    }
  }
  if (index_->count() > 0) index_->setCurrentRow(0);
}

}  // namespace wamp::ui
