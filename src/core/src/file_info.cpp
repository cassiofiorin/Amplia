#include "wamp/file_info.h"

#include <chrono>
#include <filesystem>

namespace wamp {
namespace fs = std::filesystem;

std::int64_t fileSizeBytes(const std::string& path) {
  std::error_code error;
  const auto size = fs::file_size(path, error);
  if (error) return 0;
  return static_cast<std::int64_t>(size);
}

std::int64_t fileModifiedMs(const std::string& path) {
  std::error_code error;
  const auto time = fs::last_write_time(path, error);
  if (error) return 0;
#if defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
  const auto system = std::chrono::clock_cast<std::chrono::system_clock>(time);
#else
  // libstdc++ anterior ao GCC 13 não tem `clock_cast`. No Linux o relógio do arquivo
  // compartilha a época do relógio do sistema, então converter a duração basta — é o
  // que o `clock_cast` faz nesse caso. O empacotamento Debian 12/glibc 2.36 depende
  // disto (ver docs/EMPACOTAMENTO.md).
  const auto system = std::chrono::system_clock::time_point(
      std::chrono::duration_cast<std::chrono::system_clock::duration>(time.time_since_epoch()));
#endif
  return std::chrono::duration_cast<std::chrono::milliseconds>(system.time_since_epoch())
      .count();
}

}  // namespace wamp
