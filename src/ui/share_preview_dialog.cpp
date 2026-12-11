#include "share_preview_dialog.h"

#include <QCoreApplication>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace wamp::ui {
namespace {

/// Texto curto por destino. Tabela com QT_TRANSLATE_NOOP porque `translate()` com texto
/// variável não entra no catálogo do lupdate.
struct OutcomeText {
  wamp::ShareOutcome outcome;
  const char* text;
};

const OutcomeText kOutcomeTexts[] = {
    {wamp::ShareOutcome::Inherit, QT_TRANSLATE_NOOP("wamp::ui::SharePreviewDialog", "Herdar")},
    {wamp::ShareOutcome::AlreadyMeasured,
     QT_TRANSLATE_NOOP("wamp::ui::SharePreviewDialog", "Já medida aqui")},
    {wamp::ShareOutcome::Unmatched,
     QT_TRANSLATE_NOOP("wamp::ui::SharePreviewDialog", "Não está nesta biblioteca")},
    {wamp::ShareOutcome::Invalid,
     QT_TRANSLATE_NOOP("wamp::ui::SharePreviewDialog", "Linha inválida")},
};

QString outcomeText(wamp::ShareOutcome outcome) {
  for (const OutcomeText& entry : kOutcomeTexts) {
    if (entry.outcome == outcome) {
      return QCoreApplication::translate("wamp::ui::SharePreviewDialog", entry.text);
    }
  }
  return QString();
}

QString keyText(int keyPc, int keyMajor) {
  static const char* const kNames[] = {"C",  "C#", "D", "D#", "E",  "F",
                                       "F#", "G",  "G#", "A", "A#", "B"};
  if (keyPc < 0 || keyPc > 11) return QStringLiteral("—");
  return QString::fromLatin1(kNames[keyPc]) + (keyMajor != 0 ? QStringLiteral(" maior")
                                                             : QStringLiteral(" menor"));
}

}  // namespace

SharePreviewDialog::SharePreviewDialog(const QString& fileName,
                                       const wamp::SharePreview& preview, QWidget* parent)
    : QDialog(parent), preview_(preview) {
  setWindowTitle(tr("Pré-visualização da importação — Amplia"));
  setMinimumSize(760, 460);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(12, 12, 12, 12);
  layout->setSpacing(8);

  auto* title = new QLabel(this);
  QFont titleFont = title->font();
  titleFont.setBold(true);
  title->setFont(titleFont);
  title->setText(tr("Importar %1").arg(fileName));
  layout->addWidget(title);

  auto* summary = new QLabel(this);
  summary->setWordWrap(true);
  // Conforme o palpite erra menos que a regra: escrever "1 obra(s)" numa tela de conferência
  // é o tipo de descuido que faz o usuário desconfiar do número do lado.
  const auto counted = [](int value, const QString& one, const QString& many) {
    return value == 1 ? one : many;
  };
  summary->setText(tr("%1 no arquivo: %2, %3, %4.")
                       .arg(counted(preview.works, tr("1 obra"), tr("%1 obras").arg(preview.works)),
                            counted(preview.inherit, tr("1 seria herdada"),
                                    tr("%1 seriam herdadas").arg(preview.inherit)),
                            counted(preview.alreadyMeasured, tr("1 já medida aqui"),
                                    tr("%1 já medidas aqui").arg(preview.alreadyMeasured)),
                            counted(preview.unmatched, tr("1 não encontrada nesta biblioteca"),
                                    tr("%1 não encontradas nesta biblioteca")
                                        .arg(preview.unmatched))));
  layout->addWidget(summary);

  auto* explanation = new QLabel(this);
  explanation->setWordWrap(true);
  explanation->setText(
      tr("Escolhemos uma leitura por obra, com a confiança reduzida a 70%: é um ponto de "
         "partida, não uma medição feita aqui. O que já foi medido nesta biblioteca não é "
         "tocado."));
  layout->addWidget(explanation);

  auto* tree = new QTreeWidget(this);
  tree->setRootIsDecorated(false);
  tree->setUniformRowHeights(true);
  tree->setAlternatingRowColors(true);
  tree->setColumnCount(6);
  tree->setHeaderLabels({tr("Situação"), tr("Artista"), tr("Título"), tr("BPM"), tr("Tom"),
                         tr("Confiança")});
  constexpr int kShown = 200;
  const int total = static_cast<int>(preview.rows.size());
  const int shown = qMin(kShown, total);
  // Encher a tabela pode custar: sete mil obras de um dataset da biblioteca inteira. O
  // "mostrar todas" só paga esse custo quando o usuário pede, e sem repintar linha a linha.
  const auto appendRows = [this, tree](int from, int to) {
    tree->setUpdatesEnabled(false);
    for (int i = from; i < to; ++i) {
      const wamp::SharePreviewRow& row = preview_.rows[static_cast<std::size_t>(i)];
      auto* item = new QTreeWidgetItem(tree);
      item->setText(0, outcomeText(row.outcome));
      item->setText(1, QString::fromStdString(row.artist));
      item->setText(2, QString::fromStdString(row.title));
      item->setText(3, QString::number(row.bpm, 'f', 1));
      item->setText(4, keyText(row.keyPc, row.keyMajor));
      item->setText(5, QString::number((row.confidence * 100.0), 'f', 0) + QStringLiteral("%"));
      if (row.outcome != wamp::ShareOutcome::Inherit) {
        item->setForeground(0, palette().brush(QPalette::Disabled, QPalette::Text));
        for (int column = 1; column < 6; ++column) {
          item->setForeground(column, palette().brush(QPalette::Disabled, QPalette::Text));
        }
      }
    }
    tree->setUpdatesEnabled(true);
  };
  appendRows(0, shown);
  tree->header()->setStretchLastSection(false);
  tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  tree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
  tree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
  tree->header()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
  tree->header()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
  layout->addWidget(tree, 1);

  // A nota das linhas recusadas vale a pena em qualquer tamanho de tabela; a contagem de
  // quantas estão à mostra só vale enquanto existe o que expandir.
  QString invalidNote;
  if (preview.invalidLines > 0) {
    invalidNote =
        preview.invalidLines == 1
            ? tr("1 linha do arquivo foi recusada e não entra.")
            : tr("%1 linhas do arquivo foram recusadas e não entram.")
                  .arg(preview.invalidLines);
  }
  auto* noteRow = new QHBoxLayout;
  auto* note = new QLabel(this);
  note->setWordWrap(true);
  const QString truncationNote =
      total > shown ? tr("Mostrando as %1 primeiras de %2 obras.").arg(shown).arg(total)
                    : QString();
  note->setText(truncationNote.isEmpty() ? invalidNote
                                         : (invalidNote.isEmpty() ? truncationNote
                                                                  : truncationNote + QStringLiteral(" ") +
                                                                        invalidNote));
  note->setVisible(!note->text().isEmpty());
  noteRow->addWidget(note, 1);
  auto* showAll = new QPushButton(tr("Mostrar todas as %1 obras").arg(total), this);
  showAll->setVisible(total > shown);
  noteRow->addWidget(showAll);
  layout->addLayout(noteRow);
  connect(showAll, &QPushButton::clicked, this,
          [appendRows, showAll, note, invalidNote, shown, total]() {
            appendRows(shown, total);
            // A partir daqui a tabela é a lista inteira: sobra só o aviso de recusa.
            note->setText(invalidNote);
            note->setVisible(!note->text().isEmpty());
            showAll->setVisible(false);
          });

  // Rodapé próprio em vez de QDialogButtonBox: no Fusion ele põe o botão de aceitar à
  // esquerda, e a leitura natural é "Cancelar" à esquerda e a ação principal à direita.
  auto* footer = new QHBoxLayout;
  footer->addStretch(1);
  auto* cancel = new QPushButton(tr("Cancelar"), this);
  auto* accept = new QPushButton(tr("Importar"), this);
  footer->addWidget(cancel);
  footer->addWidget(accept);
  accept->setDefault(true);
  // Sem obra para herdar, o botão de gravar não leva a lugar nenhum: mostra o que falta.
  accept->setEnabled(preview.inherit > 0);
  if (preview.inherit == 0) {
    accept->setToolTip(tr("Nada a herdar: as obras do arquivo já estão medidas ou não existem "
                          "nesta biblioteca."));
  }
  connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
  connect(accept, &QPushButton::clicked, this, &QDialog::accept);
  layout->addLayout(footer);
}

bool SharePreviewDialog::confirm(const QString& fileName, const wamp::SharePreview& preview,
                                 QWidget* parent) {
  SharePreviewDialog dialog(fileName, preview, parent);
  return dialog.exec() == QDialog::Accepted;
}

}  // namespace wamp::ui
