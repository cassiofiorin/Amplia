﻿# Integração com o sistema: MPRIS2 no Linux (sd-bus), SMTC no Windows (D-172).
add_library(wamp-platform STATIC
  src/media_server.cpp
  include/wamp/media_server.h
)

target_include_directories(wamp-platform
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(wamp-platform
  PUBLIC
    wamp-core
    Qt6::Core
)

if(WIN32)
  target_sources(wamp-platform PRIVATE
    src/smtc_server.cpp
    include/wamp/smtc_server.h
  )
  # C++/WinRT (vcpkg): o pacote exporta o alvo Microsoft::CppWinRT (não `cppwinrt`).
  # E o SMTC precisa do windowsapp.lib, o guarda-chuva das API sets de fábrica do
  # WinRT: sem ele o link quebra em RoGetActivationFactory.
  target_link_libraries(wamp-platform PUBLIC Microsoft::CppWinRT windowsapp ole32)
else()
  target_sources(wamp-platform PRIVATE
    src/mpris_server.cpp
    include/wamp/mpris_server.h
  )
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)
  target_link_libraries(wamp-platform PUBLIC PkgConfig::SYSTEMD)
endif()

if(NOT WIN32)
  amplia_warnings(wamp-platform)
endif()
