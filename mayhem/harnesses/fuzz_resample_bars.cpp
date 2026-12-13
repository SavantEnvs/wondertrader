// Fuzzes WtDtHelper resample_bars(barFile, ..., period, times, sessInfo): the .dsb bar file goes
// through proc_block_data, then the bars in [from, end] are cut out with lower_bound and resampled
// by WTSDataFactory::extractKlineData against a trading session.
// Input: byte 0 picks the base period (m1 / m5 / d) and the session (day-only or with a night
// section crossing midnight); byte 1 picks the resample multiple `times` (1..32); bytes 2..9 pick
// the from/end window inside the valid range the API checks for; the rest is the .dsb file.
// The session JSON is fixed (it is the caller's template, parsed with rapidjson, not file data).
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdexcept>
#include "fuzz_common.h"
#include "fuzz_dtfile.h"
#include "WtDtHelper/WtDtHelper.h"

static const char* kSessDay =
    "{\"offset\":0,\"auction\":{\"from\":859,\"to\":900},\"sections\":["
    "{\"from\":900,\"to\":1015},{\"from\":1030,\"to\":1130},{\"from\":1330,\"to\":1500}]}";
static const char* kSessNight =
    "{\"offset\":300,\"auction\":{\"from\":2059,\"to\":2100},\"sections\":["
    "{\"from\":2100,\"to\":230},{\"from\":900,\"to\":1015},{\"from\":1030,\"to\":1130},"
    "{\"from\":1330,\"to\":1500}]}";

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 10) return -1;
  static const char* periods[3] = {"m1", "m5", "d"};
  uint8_t sel = data[0];
  const char* period = periods[sel % 3];
  bool isDay = (sel % 3) == 2;
  const char* sess = (sel & 0x80) ? kSessNight : kSessDay;
  uint32_t times = 1 + (data[1] % 32);
  uint32_t a, b;
  memcpy(&a, data + 2, 4);
  memcpy(&b, data + 6, 4);
  // resample_bars requires dates (yyyymmdd < 1e8) for "d" and yyyymmddHHMM (>= 1e8) for minutes;
  // map the two words into that range (an out-of-range window is just rejected by the API).
  uint64_t from, end;
  if (isDay) {
    from = 19900101 + a % 1100000;
    end = 19900101 + b % 1100000;
  } else {
    from = 199001010000ULL + a % 1100000000ULL * 10;
    end = 199001010000ULL + b % 1100000000ULL * 10;
  }
  std::string path = fuzz_write_temp(data + 10, size - 10, ".dsb");
  if (path.empty()) return 0;
  try {
    resample_bars(path.c_str(), cb_bars, cb_count, from, end, period, times, sess, cb_log, false);
  } catch (const std::exception&) {
    // As in fuzz_dsb: WTSCmpHelper::uncompress_data reports a corrupt block by throwing.
  }
  unlink(path.c_str());
  return 0;
}
