// Fuzzes the contract-code string parsers in Share/CodeHelper.hpp (public static API used to
// interpret codes from configs, data files, broker quotes and strategies). The input is split at
// NUL bytes into a code, an exchange and a product id.
//
// CodeHelper has two families: std* functions take a *standard* code "EXCHG.PID[.CODE]" (the
// format documented at CodeHelper::extractStdCode), raw* functions take a broker's raw instrument
// id (no '.', e.g. rb2105, IO2013-C-4000, ZC010P11600). The harness routes the code to the family
// whose contract it fits by the presence of '.', and skips an empty code (an instrument id is never
// empty). Anything else, including malformed codes of the right family, goes straight in.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <string>
#include "Share/CodeHelper.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string s((const char*)data, size);
  std::string parts[3];
  size_t start = 0;
  for (int i = 0; i < 3; i++) {
    size_t e = s.find('\0', start);
    if (e == std::string::npos) { parts[i] = s.substr(start); start = s.size(); }
    else { parts[i] = s.substr(start, e - start); start = e + 1; }
  }
  const char* code = parts[0].c_str();
  const char* exchg = parts[1].c_str();
  const char* pid = parts[2].c_str();
  if (*code == '\0') return -1;
  volatile size_t sink = 0;
  if (strchr(code, '.') != nullptr) {
    CodeHelper::CodeInfo ci = CodeHelper::extractStdCode(code, NULL);
    sink += strlen(ci._code) + strlen(ci._exchg) + strlen(ci._product);
    sink += CodeHelper::isStdMonthlyFutCode(code);
    sink += CodeHelper::stdCodeToStdCommID2(code).size();
    sink += CodeHelper::stdCodeToStdHotCode(code).size();
    sink += CodeHelper::stdCodeToStd2ndCode(code).size();
    // extractStdChnFutOptCode / stdFutOptCodeToRawCode are only for codes isStdChnFutOptCode
    // accepts (that is how extractStdCode dispatches to them).
    if (CodeHelper::isStdChnFutOptCode(code)) {
      CodeHelper::CodeInfo oi = CodeHelper::extractStdChnFutOptCode(code);
      sink += strlen(oi._code);
      sink += CodeHelper::stdFutOptCodeToRawCode(code).size();
    }
  } else {
    sink += CodeHelper::isMonthlyCode(code);
    sink += CodeHelper::indexCodeMonth(code);
    sink += CodeHelper::rawMonthCodeToRawCommID(code).size();
    sink += CodeHelper::rawMonthCodeToStdCode(code, exchg, false).size();
    sink += CodeHelper::rawMonthCodeToStdCode(code, exchg, true).size();
    sink += CodeHelper::rawFlatCodeToStdCode(code, exchg, pid).size();
    // rawFutOptCodeToStdCode is left out: its caller (the broker parsers) only passes ids it
    // already knows are options, and its fallback branch indexes the id as one ("ZC010P11600"),
    // so any non-option id (rb2105) breaks it at once; CodeHelper has no public raw-option
    // predicate to route on.
  }
  return 0;
}
