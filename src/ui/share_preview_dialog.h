// Pré-visualização da importação — a ideia da caixa de importação de CSV do LibreOffice:
// mostrar o que o arquivo significa e o que vai acontecer com ele antes de gravar nada.
#pragma once

#include <QDialog>
#include <QString>

#include "wamp/tag_cache.h"

class QLabel;
class QTreeWidget;

namespace wamp::ui {

class SharePreviewDialog final : public QDialog {
  Q_OBJECT

 public:
  SharePreviewDialog(const QString& fileName, const wamp::SharePreview& preview,
                     QWidget* parent = nullptr);

  /// Abre e devolve true quando o usuário confirma a importação.
  static bool confirm(const QString& fileName, const wamp::SharePreview& preview,
                      QWidget* parent = nullptr);

 private:
  const wamp::SharePreview preview_;
};

}  // namespace wamp::ui
