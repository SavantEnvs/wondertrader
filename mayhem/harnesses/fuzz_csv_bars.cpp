// Fuzzes WtDtHelper trans_csv_bars(csvFolder, binFolder, period): CsvReader parsing of a bar CSV,
// date/time field conversion, and the zstd-compressed .dsb write. The first input byte picks the
// period (m1 / m5 / d); the rest is the CSV file. Both folders are fresh per input and removed after.
#include <stdint.h>
#include <stddef.h>
#include <stdexcept>
#include <boost/filesystem.hpp>
#include "fuzz_common.h"
#include "fuzz_dtfile.h"
#include "WtDtHelper/WtDtHelper.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) return -1;
  static const char* periods[3] = {"m1", "m5", "d"};
  const char* period = periods[data[0] % 3];
  std::string tmpl = fuzz_tmpdir() + "/wtcsvXXXXXX";
  if (mkdtemp(&tmpl[0]) == nullptr) return 0;
  std::string in = tmpl + "/in", out = tmpl + "/out";
  boost::system::error_code ec;
  boost::filesystem::create_directories(in, ec);
  FILE* f = fopen((in + "/CFFEX.IF.HOT_m1.csv").c_str(), "wb");
  if (f) {
    fwrite(data + 1, 1, size - 1, f);
    fclose(f);
    trans_csv_bars(in.c_str(), out.c_str(), period, cb_log);
  }
  boost::filesystem::remove_all(tmpl, ec);
  return 0;
}
