// Shared helpers for the wondertrader fuzz harnesses: stage the input as a scratch file in
// $TMPDIR (the readers under test take a file path), and remove it after the call so each
// input's result depends only on that input.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <string>

static inline std::string fuzz_tmpdir() {
  const char* t = getenv("TMPDIR");
  return (t && *t) ? std::string(t) : std::string("/tmp");
}

// Writes data to a fresh $TMPDIR/wtfuzzXXXXXX<suffix> file; returns its path ("" on failure).
static inline std::string fuzz_write_temp(const uint8_t* data, size_t size, const char* suffix) {
  std::string tmpl = fuzz_tmpdir() + "/wtfuzzXXXXXX" + suffix;
  std::string buf(tmpl);
  int fd = mkstemps(&buf[0], (int)strlen(suffix));
  if (fd < 0) return "";
  size_t off = 0;
  while (off < size) {
    ssize_t n = write(fd, data + off, size - off);
    if (n <= 0) { close(fd); unlink(buf.c_str()); return ""; }
    off += (size_t)n;
  }
  close(fd);
  return buf;
}
