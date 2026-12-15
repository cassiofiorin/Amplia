cmake_minimum_required(VERSION 3.25)
project(Amplia VERSION 1.3.3 LANGUAGES CXX)

# O MSVC assume a pagina de codigo local (CP1252) para o fonte; sem /utf-8 os literais
# acentuados saem em mojibake e comparacoes de texto (apostrofo tipografico, travessao)
# falham nos testes.
if(MSVC)
  add_compile_options(/utf-8)
endif()

# Versão mostrada na barra de status: número do projeto + commit curto, quando houver git.
execute_process(
  COMMAND git rev-parse --short HEAD
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  OUTPUT_VARIABLE AMPLIA_GIT_HASH
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET)
if(NOT AMPLIA_GIT_HASH)
  set(AMPLIA_GIT_HASH "sem-git")
endif()

# Token dos ganchos de teste: derivado do commit, muda a cada build publicada.
# A regra está documentada em src/ui/test_hooks.h.in — de propósito fora do README.
# O build Flatpak copia o fonte sem .git e não consegue calcular o token; nesse caso o
# script passa -DAMPLIA_TEST_TOKEN=<token> e o valor daqui não é usado.
set(AMPLIA_TEST_TOKEN "" CACHE STRING "Token dos ganchos de teste (vazio: deriva do commit)")
if(NOT AMPLIA_TEST_TOKEN)
  execute_process(
    COMMAND git rev-parse HEAD
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE AMPLIA_GIT_FULL
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(NOT AMPLIA_GIT_FULL)
    set(AMPLIA_GIT_FULL "sem-git")
  endif()
  string(SHA256 AMPLIA_GIT_SHA "${AMPLIA_GIT_FULL}")
  string(SUBSTRING "${AMPLIA_GIT_SHA}" 0 16 AMPLIA_TEST_TOKEN)
endif()

# Os ganchos de teste são opcionais: desligados, eles não existem no binário.
option(AMPLIA_TEST_HOOKS "Ganchos de teste por variável de ambiente (off na release)" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)

# Avisos por compilador: no GCC/Clang vale -Wall -Wextra (-Wpedantic onde deu certo);
# no MSVC o `-Wall` vira /Wall, que liga até aviso de cabeçalho de sistema e torna o
# build inútil — o equivalente prático é /W4.
function(amplia_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive-)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endfunction()

find_package(Threads REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

# O LinguistTools (lrelease/lupdate) só é preciso para embutir as traduções. Sem ele o
# programa compila e roda em português; avisa em vez de derrubar o configure — é o que
# acontece num runner de CI enxuto ou numa máquina que só quer compilar.
find_package(Qt6 QUIET COMPONENTS LinguistTools)
if(NOT Qt6LinguistTools_FOUND)
  message(WARNING "LinguistTools não encontrado: o build sai sem traduções embutidas.")
endif()
# Dependências nativas: no Linux vêm do pkg-config; no Windows, do vcpkg (D-172).
# Os aliases `PkgConfig::*` existem para o resto do build não saber a diferença.
if(WIN32)
  # O port do FFmpeg no vcpkg não publica config package: publica `FindFFMPEG.cmake`
  # avulso em share\ffmpeg, e o wrapper da vcpkg.cmake só funciona em modo módulo.
  list(APPEND CMAKE_MODULE_PATH "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/ffmpeg")
  find_package(FFMPEG REQUIRED)
  find_package(TagLib CONFIG REQUIRED)
  find_package(SQLite3 REQUIRED)
  find_package(cppwinrt CONFIG REQUIRED)

  # O vcpkg exporta o FFmpeg de três jeitos conforme a versão do port: alvo único
  # (FFMPEG::FFMPEG ou FFmpeg::FFmpeg), alvos por biblioteca (FFMPEG::avcodec ou
  # FFmpeg::avcodec) ou só as variáveis do FindFFMPEG (FFMPEG_LIBRARIES/INCLUDE_DIRS).
  # O build aceita os três; o spike no Windows diz qual apareceu.
  set(AMPLIA_FFMPEG_TARGETS "")
  foreach(name FFMPEG::FFMPEG FFmpeg::FFmpeg)
    if(TARGET ${name})
      list(APPEND AMPLIA_FFMPEG_TARGETS ${name})
    endif()
  endforeach()
  if(NOT AMPLIA_FFMPEG_TARGETS)
    foreach(part avcodec avformat avutil swresample)
      foreach(prefix FFMPEG FFmpeg)
        if(TARGET ${prefix}::${part})
          list(APPEND AMPLIA_FFMPEG_TARGETS ${prefix}::${part})
        endif()
      endforeach()
    endforeach()
  endif()

  add_library(PkgConfig::FFMPEG INTERFACE IMPORTED)
  if(AMPLIA_FFMPEG_TARGETS)
    target_link_libraries(PkgConfig::FFMPEG INTERFACE ${AMPLIA_FFMPEG_TARGETS})
  elseif(FFMPEG_LIBRARIES)
    message(STATUS "FFmpeg: usando as variáveis do FindFFMPEG do vcpkg (sem alvos CMake)")
    target_include_directories(PkgConfig::FFMPEG INTERFACE ${FFMPEG_INCLUDE_DIRS})
    target_link_libraries(PkgConfig::FFMPEG INTERFACE ${FFMPEG_LIBRARIES})
    if(FFMPEG_DEFINITIONS)
      target_compile_definitions(PkgConfig::FFMPEG INTERFACE ${FFMPEG_DEFINITIONS})
    endif()
  else()
    message(FATAL_ERROR "FFmpeg do vcpkg sem alvos nem variáveis conhecidas; veja docs/WINDOWS.md")
  endif()

  add_library(PkgConfig::TAGLIB INTERFACE IMPORTED)
  if(TARGET TagLib::tag)
    target_link_libraries(PkgConfig::TAGLIB INTERFACE TagLib::tag TagLib::tag_c)
  else()
    target_link_libraries(PkgConfig::TAGLIB INTERFACE TagLib::taglib)
  endif()

  add_library(PkgConfig::SQLITE3 INTERFACE IMPORTED)
  if(TARGET unofficial::sqlite3::sqlite3)
    target_link_libraries(PkgConfig::SQLITE3 INTERFACE unofficial::sqlite3::sqlite3)
  else()
    target_link_libraries(PkgConfig::SQLITE3 INTERFACE SQLite::SQLite3)
  endif()
else()
  find_package(PkgConfig REQUIRED)

  pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavformat libavcodec libswresample libavutil)
  pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
  pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
endif()

add_subdirectory(src/core)
add_subdirectory(src/platform)
add_subdirectory(src/scrobble)
add_subdirectory(src/library)
add_subdirectory(src/tags)
add_subdirectory(src/ui)

add_subdirectory(tools)

# Testes puros (sem Qt, sem áudio): rodam em qualquer runner, inclusive no CI.
enable_testing()
add_subdirectory(tests)
