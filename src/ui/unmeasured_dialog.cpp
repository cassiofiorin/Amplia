#include "unmeasured_dialog.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMap>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "wamp/tag_cache.h"

namespace wamp::ui {
namespace {

QString noteLabel(const QString& note) {
  // Chave -> frase, no formato que o lupdate enxerga: translate() com texto variável não
  // entra no catálogo, e a frase ficaria só em português.
  struct Entry {
    const char* key;
    const char* text;
  };
  static const Entry kNotes[] = {
      {"curta", QT_TRANSLATE_NOOP("wamp::ui::UnmeasuredDialog",
                                  "curta demais (menos de 20 segundos de áudio)")},
      {"sem música", QT_TRANSLATE_NOOP("wamp::ui::UnmeasuredDialog",
                                       "o começo parece fala ou silêncio")},
      {"sem batida", QT_TRANSLATE_NOOP("wamp::ui::UnmeasuredDialog", "sem batida clara")},
      {"sem tom", QT_TRANSLATE_NOOP("wamp::ui::UnmeasuredDialog", "sem tom definido")},
      {"manual", QT_TRANSLATE_NOOP("wamp::ui::UnmeasuredDialog",
                                   "marcada como “não medir” no Alt+3")},
      {"confiança baixa",
       QT_TRANSLATE_NOOP("wamp::ui::UnmeasuredDialog", "medida, mas com pouca confiança")},
  };
  for (const auto& entry : kNotes) {
    if (note == QLatin1String(entry.key)) {
      return QCoreApplication::translate("wamp::ui::UnmeasuredDialog", entry.text);
    }
  }
  return note;
}

}  // namespace

UnmeasuredDialog::UnmeasuredDialog(wamp::TagCache* cache, QWidget* parent)
    : QDialog(parent), cache_(cache) {
  setWindowTitle(tr("Faixas não medidas — Amplia"));
  setMinimumSize(620, 460);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(12, 12, 12, 12);
  layout->setSpacing(8);

  summary_ = new QLabel(this);
  summary_->setWordWrap(true);
  layout->addWidget(summary_);

  hint_ = new QLabel(tr("O motivo é registrado quando a medição falha. \"Re-medir estas\" devolve "
                        "todas à fila; a próxima avaliação tenta de novo."),
                     this);
  hint_->setWordWrap(true);
  hint_->setEnabled(false);
  layout->addWidget(hint_);

  tree_ = new QTreeWidget(this);
  tree_->setColumnCount(2);
  tree_->setHeaderLabels({tr("Motivo / faixa"), tr("Artista")});
  tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  tree_->setRootIsDecorated(true);
  layout->addWidget(tree_, 1);

  auto* buttons = new QDialogButtonBox(this);
  retry_ = buttons->addButton(tr("Re-medir estas"), QDialogButtonBox::ActionRole);
  auto* close = buttons->addButton(tr("Fechar"), QDialogButtonBox::RejectRole);
  layout->addWidget(buttons);
  connect(retry_, &QPushButton::clicked, this, &UnmeasuredDialog::resetAndClose);
  connect(close, &QPushButton::clicked, this, &QDialog::reject);

  load();
}

void UnmeasuredDialog::load() {
  std::string error;
  const auto failures = cache_ != nullptr ? cache_->analysisFailures(&error)
                                          : std::vector<wamp::TagCache::AnalysisFailure>{};
  paths_.clear();
  tree_->clear();
  if (!error.empty()) {
    summary_->setText(tr("Não foi possível ler a lista: %1").arg(QString::fromStdString(error)));
    retry_->setEnabled(false);
    return;
  }
  if (failures.empty()) {
    summary_->setText(tr("Nenhuma faixa ficou sem medida."));
    retry_->setEnabled(false);
    return;
  }

  // Um nó por motivo, com a contagem no rótulo: a pergunta "por que não tem BPM aqui?" tem
  // respostas diferentes, e ver a distribuição já diz qual é o caso desta biblioteca.
  QMap<QString, QTreeWidgetItem*> groups;
  for (const auto& failure : failures) {
    const QString note = QString::fromStdString(failure.note);
    QTreeWidgetItem*& group = groups[note];
    if (group == nullptr) {
      group = new QTreeWidgetItem(tree_);
      group->setText(0, noteLabel(note));
      group->setFirstColumnSpanned(false);
      QFont bold = group->font(0);
      bold.setBold(true);
      group->setFont(0, bold);
      group->setExpanded(true);
    }
    auto* row = new QTreeWidgetItem(group);
    const QString title = QString::fromStdString(failure.title);
    row->setText(0, title.isEmpty() ? QFileInfo(QString::fromStdString(failure.path)).fileName()
                                    : title);
    row->setText(1, QString::fromStdString(failure.artist));
    if (failure.attempts > 0) {
      row->setToolTip(0, tr("Tentativas: %1").arg(failure.attempts));
    }
    paths_.push_back(failure.path);
    group->setText(0, QStringLiteral("%1 (%2)").arg(noteLabel(note)).arg(group->childCount()));
  }
  summary_->setText(tr("%1 faixa(s) não medidas, em %2 motivo(s).")
                        .arg(failures.size())
                        .arg(groups.size()));
  retry_->setEnabled(true);
}

void UnmeasuredDialog::resetAndClose() {
  if (cache_ == nullptr || paths_.empty()) return;
  cache_->resetAnalysisAttempts(paths_);
  cache_->flush();
  accept();
}

}  // namespace wamp::ui
