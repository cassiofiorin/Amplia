add_library(wamp-core STATIC
  src/decoder_ffmpeg.cpp
  src/audio_analyzer.cpp
  src/track_analysis.cpp
  src/equalizer.cpp
  src/eq_preset.cpp
  src/file_info.cpp
  src/audio_output_factory.cpp
  src/metadata.cpp
  src/metadata_scanner.cpp
  src/player_engine.cpp
  src/playlist.cpp
  src/playlist_file.cpp
  src/replay_gain.cpp
)

target_include_directories(wamp-core
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(WIN32)
  target_sources(wamp-core PRIVATE src/wasapi_output.cpp)
  target_link_libraries(wamp-core PUBLIC PkgConfig::FFMPEG Threads::Threads ole32 uuid avrt)
else()
  target_sources(wamp-core PRIVATE src/pipewire_output.cpp)
  target_link_libraries(wamp-core PUBLIC PkgConfig::FFMPEG PkgConfig::PIPEWIRE Threads::Threads)
endif()

amplia_warnings(wamp-core)
