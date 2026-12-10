#pragma once

#include <QDialog>

class QListWidget;
class QTextBrowser;

namespace wamp::ui {

/// Texto da ajuda no idioma ativo, em Markdown. Vem de `help/ajuda-<código>.md` embutido
/// nos recursos: quem traduz mexe num arquivo de texto, nunca no código.
QString helpText();

/// Idiomas da ferramenta em texto corrido ("PT-BR (Nativo) Fulano; EN (Nativo) Beltrano"),
/// lidos de `help/idiomas.txt`. Português e inglês são nativos, não traduções; idioma sem
/// nome mostra "aberta", que é o convite ao pull request.
QString translationCredits();

/// Janela da ajuda: índice à esquerda e o Markdown do idioma ativo à direita. O índice é
/// montado do próprio texto (títulos de nível 1 e 2), então traduzir a ajuda já o traduz.
class HelpDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit HelpDialog(QWidget* parent = nullptr);

 private:
  void buildIndex();

  QTextBrowser* view_ = nullptr;
  QListWidget* index_ = nullptr;
};

}  // namespace wamp::ui
