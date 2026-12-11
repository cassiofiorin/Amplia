#pragma once

#include <QDialog>
#include <vector>

namespace wamp {
class TagCache;
}

class QLabel;
class QPushButton;
class QTreeWidget;

namespace wamp::ui {

/// Lista as faixas que a avaliação não conseguiu medir, agrupadas pelo motivo. É o "por que
/// não tem BPM aqui" respondido de uma vez, com a saída de tentar de novo.
class UnmeasuredDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit UnmeasuredDialog(wamp::TagCache* cache, QWidget* parent = nullptr);

 private:
  void resetAndClose();
  void load();

  wamp::TagCache* cache_ = nullptr;
  std::vector<std::string> paths_;
  QLabel* summary_ = nullptr;
  QLabel* hint_ = nullptr;
  QTreeWidget* tree_ = nullptr;
  QPushButton* retry_ = nullptr;
};

}  // namespace wamp::ui
