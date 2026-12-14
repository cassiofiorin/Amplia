# Testes que não abrem áudio, janela nem rede — os únicos que podem rodar no CI.
add_executable(amplia-work-key-test work_key_test.cpp)
target_link_libraries(amplia-work-key-test PRIVATE wamp-library)
amplia_warnings(amplia-work-key-test)
add_test(NAME work_key COMMAND amplia-work-key-test)

add_executable(amplia-shuffle-history-test shuffle_history_test.cpp)
target_link_libraries(amplia-shuffle-history-test PRIVATE wamp-core)
amplia_warnings(amplia-shuffle-history-test)
add_test(NAME shuffle_history COMMAND amplia-shuffle-history-test)

add_executable(amplia-autotag-test autotag_test.cpp)
target_link_libraries(amplia-autotag-test PRIVATE wamp-library)
amplia_warnings(amplia-autotag-test)
add_test(NAME autotag COMMAND amplia-autotag-test)

# O analisador de resposta do MusicBrainz não abre socket: recebe JSON gravado. Precisa do
# QtCore/QtNetwork por causa dos tipos, mas nenhuma janela.
add_executable(amplia-musicbrainz-parse-test
  musicbrainz_parse_test.cpp
  ${CMAKE_SOURCE_DIR}/src/ui/musicbrainz.cpp)
target_include_directories(amplia-musicbrainz-parse-test PRIVATE
  ${CMAKE_SOURCE_DIR}/src/ui
  ${CMAKE_SOURCE_DIR}/src/library/include)
target_link_libraries(amplia-musicbrainz-parse-test PRIVATE Qt6::Core Qt6::Network wamp-library)
amplia_warnings(amplia-musicbrainz-parse-test)
add_test(NAME musicbrainz_parse COMMAND amplia-musicbrainz-parse-test)

# O diário do autotag é JSON e disco, sem janela: precisa do QtCore e de um diretório temporário.
add_executable(amplia-tag-journal-test
  tag_journal_test.cpp
  ${CMAKE_SOURCE_DIR}/src/ui/tag_journal.cpp)
target_include_directories(amplia-tag-journal-test PRIVATE ${CMAKE_SOURCE_DIR}/src/ui)
target_link_libraries(amplia-tag-journal-test PRIVATE Qt6::Core)
amplia_warnings(amplia-tag-journal-test)
add_test(NAME tag_journal COMMAND amplia-tag-journal-test)

# O carimbo de "tag corrigida pelo app" (D-153) precisa de banco de verdade: abre um temporário.
add_executable(amplia-tag-fixed-test tag_fixed_at_test.cpp)
target_link_libraries(amplia-tag-fixed-test PRIVATE wamp-library)
add_test(NAME tag_fixed_at COMMAND amplia-tag-fixed-test)

# "Remover faixas repetidas" (item 31) compara caminho exato e preserva a faixa atual: núcleo puro.
add_executable(amplia-playlist-dedupe-test
  playlist_dedupe_test.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/playlist.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/playlist_file.cpp)
target_include_directories(amplia-playlist-dedupe-test PRIVATE ${CMAKE_SOURCE_DIR}/src/core/include)
amplia_warnings(amplia-playlist-dedupe-test)
add_test(NAME playlist_dedupe COMMAND amplia-playlist-dedupe-test)

add_executable(amplia-playlist-file-test
  playlist_file_test.cpp
  ${CMAKE_SOURCE_DIR}/src/core/src/playlist_file.cpp)
target_include_directories(amplia-playlist-file-test PRIVATE ${CMAKE_SOURCE_DIR}/src/core/include)
amplia_warnings(amplia-playlist-file-test)
add_test(NAME playlist_file COMMAND amplia-playlist-file-test)

add_executable(amplia-analysis-plan-test analysis_plan_test.cpp)
target_link_libraries(amplia-analysis-plan-test PRIVATE wamp-library)
add_test(NAME analysis_plan COMMAND amplia-analysis-plan-test)

# Formato do dataset compartilhado (F5): linha, parser, sanidade e consenso — tudo puro.
add_executable(amplia-share-test share_test.cpp)
target_link_libraries(amplia-share-test PRIVATE wamp-library)
add_test(NAME share COMMAND amplia-share-test)

add_executable(amplia-share-preview-test share_preview_test.cpp)
target_link_libraries(amplia-share-preview-test PRIVATE wamp-library)
add_test(NAME share_preview COMMAND amplia-share-preview-test)
