add_executable(wamp
  click_slider.h
  main.cpp
  main_window.cpp
  title_bar.cpp
  title_bar.h
  window_chrome.cpp
  window_chrome.h
  windows_taskbar.cpp
  windows_taskbar.h
  batch_analysis.cpp
  batch_analysis_dialog.cpp
  unmeasured_dialog.cpp
  unmeasured_dialog.h
  cover_cache.cpp
  share_file.cpp
  share_preview_dialog.cpp
  share_preview_dialog.h
  main_window.h
  main_window_common.h
  main_window_helpers.h
  main_window_helpers.cpp
  main_window_events.cpp
  main_window_playback.cpp
  main_window_settings.cpp
  main_window_theme.cpp
  main_window_tools.cpp
  main_window_tray.cpp
  main_window_visual.cpp
  main_window_bookmarks.cpp
  bookmarks.h
  bookmarks.cpp
  bookmark_dialog.h
  bookmark_dialog.cpp
  queue_controller.h
  queue_controller.cpp
  library_controller.h
  library_controller.cpp
  playlist_controller.h
  playlist_controller.cpp
  display_panel.cpp
  display_panel.h
  equalizer_dialog.cpp
  eq_curve_view.cpp
  check_style.cpp
  library_window.cpp
  confirm_dialog.cpp
  library_window.h
  icons.cpp
  paths.cpp
  paths.h
  round_button.cpp
  eq_curve_view.h
  file_info_dialog.cpp
  batch_tag_dialog.cpp
  batch_tag_dialog.h
  batch_review_dialog.cpp
  batch_review_dialog.h
  autotag_json.h
  tag_search_dialog.cpp
  tag_search_dialog.h
  musicbrainz.cpp
  musicbrainz.h
  tag_journal.cpp
  tag_journal.h
  equalizer_dialog.h
  file_info_dialog.h
  jump_dialog.cpp
  playlist_delegate.cpp
  playlist_delegate.h
  preferences_dialog.cpp
  preferences_dialog.h
  theme.cpp
  theme_store.cpp
  theme_editor.cpp
  theme_editor.h
  theme.h
  translator.cpp
  translator.h
  help_dialog.cpp
  help_dialog.h
  about_dialog.cpp
  about_dialog.h
  updater.cpp
  updater.h
)

# Versão exibida na barra de status: número do projeto + commit. Header gerado evita
# a dança de aspas das definições de compilação (-DAMPLIA_VERSION=0.1.0 perdia as aspas).
# Canal da versão (o sufixo tinha "rc2" em 0.9.0-rc2). Vazio = versão publicada.
set(AMPLIA_RELEASE "")
configure_file(version.h.in ${CMAKE_CURRENT_BINARY_DIR}/version.h @ONLY)

set_target_properties(wamp PROPERTIES OUTPUT_NAME amplia)

if(WIN32)
  # Sem console na dupla-clique; ícone, versão e manifesto de DPI no executável.
  # O .rc e o manifesto são gerados dos .in para a versão acompanhar o
  # project(VERSION).
  configure_file(
    "${CMAKE_SOURCE_DIR}/packaging/windows/amplia.manifest.in"
    "${CMAKE_CURRENT_BINARY_DIR}/amplia.manifest"
    @ONLY)
  set(AMPLIA_WINDOWS_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/amplia.manifest")
  set(AMPLIA_WINDOWS_ICON "${CMAKE_SOURCE_DIR}/packaging/windows/amplia.ico")
  configure_file(
    "${CMAKE_SOURCE_DIR}/packaging/windows/amplia.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/amplia.rc"
    @ONLY)
  target_sources(wamp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/amplia.rc")
  set_target_properties(wamp PROPERTIES WIN32_EXECUTABLE TRUE)
  # ITaskbarList3 (botões/capa na miniatura da barra de tarefas) e a criação dos ícones.
  target_link_libraries(wamp PRIVATE shell32 ole32)
# O .rc já embute o manifesto (DPI/visão); o linker do MSVC geraria outro e o
# CVTRES recusa o duplicado (CVT1100) na hora de montar o exe.
if(MSVC)
  target_link_options(wamp PRIVATE /MANIFEST:NO)
endif()
endif()

configure_file(test_hooks.h.in ${CMAKE_CURRENT_BINARY_DIR}/test_hooks.h @ONLY)
# Quem compila arquivos de src/ui (o app e as ferramentas de teste) precisa do header
# gerado e, no build de desenvolvimento, da definição que liga os ganchos.
add_library(wamp-test-hooks INTERFACE)
target_include_directories(wamp-test-hooks INTERFACE ${CMAKE_CURRENT_BINARY_DIR})
if(AMPLIA_TEST_HOOKS)
  target_compile_definitions(wamp-test-hooks INTERFACE AMPLIA_TEST_HOOKS)
endif()

target_link_libraries(wamp PRIVATE wamp-test-hooks wamp-core wamp-platform wamp-library wamp-tags wamp-scrobble Qt6::Widgets Qt6::Network)
amplia_warnings(wamp)
target_include_directories(wamp PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

install(TARGETS wamp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# No Windows a instalação é do Inno Setup (packaging/windows/amplia.iss); os
# destinos de desktop/ícone/licença abaixo são só do Linux.
if(NOT WIN32)
install(FILES
  "${CMAKE_SOURCE_DIR}/packaging/io.github.cassiofiorin.Amplia.desktop"
  DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES
  "${CMAKE_SOURCE_DIR}/packaging/io.github.cassiofiorin.Amplia.svg"
  DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

# Licença e avisos no lugar que o Flatpak espera ($FLATPAK_DEST/share/licenses/<app-id>).
# O metainfo do AppStream NÃO entra por aqui: o flatpak-builder 1.4 roda `appstreamcli
# compose` quando encontra um metainfo instalado, e essa etapa depende de um addon que a
# nossa máquina não tem (o build local quebraria). O metainfo viaja pelo manifesto de
# empacotamento, que é onde o Flathub o instala. Ver packaging/*.metainfo.xml.
install(FILES
  "${CMAKE_SOURCE_DIR}/COPYING"
  "${CMAKE_SOURCE_DIR}/NOTICE"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/io.github.cassiofiorin.Amplia")

endif()  # NOT WIN32

# Traduções: o .ts vive em i18n/ e o lrelease embute o .qm no binário. O caminho avulso
# (AppDataLocation/i18n) é tentado antes, para quem traduz sem recompilar.
set(AMPLIA_TS_FILES
  "${CMAKE_SOURCE_DIR}/i18n/amplia_en.ts"
)
if(Qt6LinguistTools_FOUND)
  qt_add_translations(wamp TS_FILES ${AMPLIA_TS_FILES} RESOURCE_PREFIX "/i18n")
endif()

# Ajuda: Markdown puro em help/, embutido nos recursos. Quem traduz edita um arquivo de
# texto — nenhum código é tocado, e o README linka o mesmo arquivo.
qt_add_resources(wamp "help"
  PREFIX "/help"
  BASE "${CMAKE_SOURCE_DIR}/help"
  FILES
    "${CMAKE_SOURCE_DIR}/help/ajuda-pt.md"
    "${CMAKE_SOURCE_DIR}/help/ajuda-en.md"
    "${CMAKE_SOURCE_DIR}/help/idiomas.txt"
)
