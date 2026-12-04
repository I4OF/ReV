// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Shared by libmain.so and libgtav_fast.so without adding a dependency between them.
// This records native startup, never proof that the game reached a playable scene.
#include <string>
#include <string_view>

#if defined(__ANDROID__) || defined(THOR_BOOT_LOG_TEST)
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace gtav::native::thor_boot {
namespace detail {
constexpr size_t kLogLimit = 128 * 1024;
constexpr size_t kMessageLimit = 8192;

// java.util.Properties.load(InputStream) reads Latin-1 plus Unicode escapes.
// Encode UTF-8 text as ASCII properties so paths and multiline dlerror messages survive.
static inline std::string Escape(std::string_view value) {
  std::string out;
  auto unicode = [&out](uint32_t c) {
    static constexpr char hex[] = "0123456789abcdef";
    out += "\\u";
    for (int shift = 12; shift >= 0; shift -= 4) out += hex[(c >> shift) & 15];
  };
  for (size_t i = 0; i < value.size();) {
    uint32_t c = static_cast<unsigned char>(value[i++]);
    if (c >= 0x80) {
      unsigned more = c >= 0xf0 && c <= 0xf4 ? 3 : c >= 0xe0 && c <= 0xef ? 2
                          : c >= 0xc2 && c <= 0xdf ? 1 : 0;
      uint32_t decoded = more ? c & ((1u << (6 - more)) - 1) : 0xfffd;
      bool valid = more != 0 && i + more <= value.size();
      for (unsigned j = 0; valid && j < more; ++j) {
        unsigned next = static_cast<unsigned char>(value[i + j]);
        valid = (next & 0xc0) == 0x80;
        decoded = (decoded << 6) | (next & 0x3f);
      }
      if (valid) {
        i += more;
        valid = decoded <= 0x10ffff && !(decoded >= 0xd800 && decoded <= 0xdfff)
            && decoded >= (more == 1 ? 0x80u : more == 2 ? 0x800u : 0x10000u);
      }
      c = valid ? decoded : 0xfffd;
    }
    if (c > 0xffff) {
      c -= 0x10000;
      unicode(0xd800 | (c >> 10));
      unicode(0xdc00 | (c & 0x3ff));
    } else if (c < 0x20 || c >= 0x7f) {
      unicode(c);
    } else {
      if (c == '\\' || c == '=' || c == ':' || c == '#' || c == '!' || c == ' ') out += '\\';
      out += char(c);
    }
  }
  return out;
}

static inline bool WriteAll(int fd, std::string_view value) {
  while (!value.empty()) {
    ssize_t n = write(fd, value.data(), value.size());
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    value.remove_prefix(size_t(n));
  }
  return true;
}

static inline std::string ReadSmall(const std::string& path) {
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) return {};
  char buffer[65536];
  ssize_t n;
  do { n = read(fd, buffer, sizeof(buffer)); } while (n < 0 && errno == EINTR);
  close(fd);
  return n > 0 ? std::string(buffer, size_t(n)) : std::string();
}

static inline bool ContainsLine(const std::string& text, const std::string& line) {
  return text.starts_with(line + "\n") || text.find("\n" + line + "\n") != std::string::npos;
}

static inline bool Write(std::string_view state, std::string_view message, int exit_code) {
  const char* path_env = std::getenv("GTAV_BOOT_LOG");
  if (!path_env || !*path_env) return false;
  std::string path(path_env);
  const char* session_env = std::getenv("GTAV_SESSION_ID");
  std::string session = Escape(session_env ? std::string_view(session_env).substr(0, 256) : "");
  std::string escaped_message = Escape(message.substr(0, kMessageLimit));
  std::string when = std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count());
  std::string line = when + " session=" + session + " state=" +
      std::string(state.empty() ? "note" : state) + " " + escaped_message + "\n";

  // flock coordinates separate inline copies in the shim and host. A C++ static mutex
  // would not reliably be shared by two DSOs loaded with different visibility.
  int fd = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0) return false;
  struct CloseFile { int fd; ~CloseFile() { close(fd); } } close_log{fd};
  if (flock(fd, LOCK_EX) != 0) return false;
  struct stat st{};
  bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode);
  if (ok && st.st_size + static_cast<off_t>(line.size()) > static_cast<off_t>(kLogLimit))
    ok = ftruncate(fd, 0) == 0;
  if (ok) ok = lseek(fd, 0, SEEK_END) >= 0;
  if (ok) ok = WriteAll(fd, line) && fsync(fd) == 0;

  if (ok && !state.empty()) {
    std::string status_path = path + ".status";
    std::string previous = ReadSmall(status_path);
    // SDL's ordinary close path can _Exit(0). Never replace a renderer failure with
    // a nominal zero return or later startup note from another thread in this session.
    bool keep_failure = ContainsLine(previous, "session=" + session)
                     && ContainsLine(previous, "state=failed");
    if (!keep_failure) {
      std::string data = "version=1\nsession=" + session + "\nstate=" + std::string(state)
          + "\nmessage=" + escaped_message + "\nwhen=" + when + "\n";
      if (exit_code >= 0 || state == "returned") data += "exit_code=" + std::to_string(exit_code) + "\n";
      std::string temporary = status_path + ".part";
      int status_fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
      if (status_fd < 0) ok = false;
      else {
        ok = WriteAll(status_fd, data) && fsync(status_fd) == 0;
        if (close(status_fd) != 0) ok = false;
        if (ok) ok = rename(temporary.c_str(), status_path.c_str()) == 0;
        if (!ok) unlink(temporary.c_str());
        else {
          size_t slash = path.rfind('/');
          int parent = open((slash == std::string::npos ? "." : path.substr(0, slash)).c_str(),
                            O_RDONLY | O_CLOEXEC | O_DIRECTORY);
          if (parent >= 0) { fsync(parent); close(parent); }
        }
      }
    }
  }
  flock(fd, LOCK_UN);
  return ok;
}
}  // namespace detail

static inline bool Report(std::string_view state, std::string_view message, int exit_code = -1) noexcept {
  try { return detail::Write(state, message, exit_code); }
  catch (...) { return false; }  // diagnostics must not turn a recoverable startup error into a crash
}
static inline void Note(std::string_view message) noexcept { Report({}, message); }
}  // namespace gtav::native::thor_boot
#else
namespace gtav::native::thor_boot {
static inline bool Report(std::string_view, std::string_view, int = -1) noexcept { return false; }
static inline void Note(std::string_view) noexcept {}
}
#endif
