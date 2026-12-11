// Arquivo do dataset — a parte que toca disco, separada da interface.
//
// A interface só escolhe nome de arquivo e mostra o resumo; ler e escrever ficam aqui para o
// teste (e os ganchos de execução) usarem exatamente o mesmo caminho do menu.
#pragma once

#include <QString>

#include <vector>

#include "wamp/share.h"

namespace wamp::ui {

/// Teto de tamanho do arquivo importado. O arquivo é dado de fora: 32 MiB dão mais de um
/// milhão de linhas — se passar disso, não é um dataset de análises, é outra coisa.
inline constexpr qint64 kShareFileMaxBytes = 32LL * 1024 * 1024;
/// Teto de linhas, pelo mesmo motivo: cada linha vira uma struct na memória.
inline constexpr int kShareFileMaxLines = 2000000;
/// O teto que importa de verdade: cada obra vira uma linha na tabela da pré-visualização e
/// uma decisão em memória. Sem este limite, um arquivo hostil de 32 MB com 200 mil obras
/// gastaria centenas de MB antes de o usuário ver qualquer coisa.
inline constexpr int kShareFileMaxWorks = 200000;

/// Escreve cabeçalho + linhas em UTF-8, com `QSaveFile` (nada aparece pela metade).
bool writeShareFile(const QString& path, const std::vector<wamp::ShareRow>& rows,
                    QString* error);

/// Lê o arquivo e devolve as linhas de dados; `broken` conta as que não eram parseáveis.
/// O cabeçalho é obrigatório e da versão conhecida — arquivo de outra versão é recusado
/// inteiro, nunca importado pela metade.
bool readShareFile(const QString& path, std::vector<wamp::ShareRow>* rows, int* broken,
                   QString* error, qint64 maxBytes = kShareFileMaxBytes);

}  // namespace wamp::ui
