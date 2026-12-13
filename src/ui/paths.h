#pragma once

#include <QString>

// Diretórios graváveis do Amplia num lugar só.
//
// Fora do modo portátil são os caminhos padrão do Qt (AppData/Cache no Windows, XDG no
// Linux). No modo portátil tudo vive embaixo de uma pasta "data" ao lado do executável:
// o marcador é um arquivo "portable.txt" na pasta do exe (ou AMPLIA_PORTABLE definida).
// O zip portátil do release já traz esse marcador; o instalador não.
namespace wamp::paths {

/// Verdadeiro quando o marcador do modo portátil está presente.
bool portable();

/// Dados (biblioteca, capas, temas, presets). No portátil: <exe>/data.
QString dataDir();

/// Configuração (amplia.ini). No portátil: o próprio dataDir.
QString configDir();

/// Cache (capas, autotag, geometria). No portátil: <exe>/data/cache.
QString cacheDir();

/// Caminho do amplia.ini (não cria o diretório).
QString configFile();

}  // namespace wamp::paths
