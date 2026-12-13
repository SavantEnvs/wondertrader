// Fuzzes the backtester's history reader, WtDataStorage WtBtDtReader (createBtDtReader(), the
// plugin entry point), through its public IBtDtReader API. It reads .dsb files from the layout
// <path>/his/<period|ticks|orders|queue|trans>/<exchg>/[<date>/]<code>.dsb and decodes them with
// WtDataStorage's own copy of proc_block_data (WtDataReader.cpp), separate from WtDtHelper's.
// The first input byte picks the reader; the rest is the file. The reader and its empty directory
// tree are created once; the data file is written before and removed after every input.
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdexcept>
#include <boost/filesystem.hpp>
#include "fuzz_common.h"
#include "Includes/IBtDtReader.h"
#include "Includes/WTSVariant.hpp"

USING_NS_WTP;
extern "C" IBtDtReader* createBtDtReader();

namespace {
struct NullSink : public IBtDtReaderSink {
  void reader_log(WTSLogLevel, const char*) override {}
};
NullSink g_sink;
IBtDtReader* g_reader = nullptr;
std::string g_base;
volatile uint64_t g_sum;

const char* kExchg = "SHFE";
const char* kCode = "rb";
const uint32_t kDate = 20200102;
// One file location per reader (selector order).
std::string file_for(uint8_t sel) {
  switch (sel) {
    case 0: return g_base + "/his/min1/SHFE/rb.dsb";
    case 1: return g_base + "/his/min5/SHFE/rb.dsb";
    case 2: return g_base + "/his/day/SHFE/rb.dsb";
    case 3: return g_base + "/his/ticks/SHFE/20200102/rb.dsb";
    case 4: return g_base + "/his/orders/SHFE/20200102/rb.dsb";
    case 5: return g_base + "/his/queue/SHFE/20200102/rb.dsb";
    default: return g_base + "/his/trans/SHFE/20200102/rb.dsb";
  }
}
}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
  std::string tmpl = fuzz_tmpdir() + "/wtbtXXXXXX";
  if (mkdtemp(&tmpl[0]) == nullptr) abort();
  g_base = tmpl;
  for (uint8_t s = 0; s < 7; s++)
    boost::filesystem::create_directories(boost::filesystem::path(file_for(s)).parent_path());
  WTSVariant* cfg = WTSVariant::createObject();
  cfg->append("path", g_base.c_str());
  g_reader = createBtDtReader();
  g_reader->init(cfg, &g_sink);
  cfg->release();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) return -1;
  uint8_t sel = data[0] % 7;
  std::string path = file_for(sel);
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return 0;
  fwrite(data + 1, 1, size - 1, f);
  fclose(f);
  std::string buf;
  bool ok = false;
  try {
    switch (sel) {
      case 0: ok = g_reader->read_raw_bars(kExchg, kCode, KP_Minute1, buf); break;
      case 1: ok = g_reader->read_raw_bars(kExchg, kCode, KP_Minute5, buf); break;
      case 2: ok = g_reader->read_raw_bars(kExchg, kCode, KP_DAY, buf); break;
      case 3: ok = g_reader->read_raw_ticks(kExchg, kCode, kDate, buf); break;
      case 4: ok = g_reader->read_raw_order_details(kExchg, kCode, kDate, buf); break;
      case 5: ok = g_reader->read_raw_order_queues(kExchg, kCode, kDate, buf); break;
      case 6: ok = g_reader->read_raw_transactions(kExchg, kCode, kDate, buf); break;
    }
  } catch (const std::exception&) {
    // WTSCmpHelper::uncompress_data reports a corrupt block by throwing (as in fuzz_dsb).
  }
  if (ok) {
    // The backtester (HisDataReplayer) uses the returned buffer as an array of structs.
    uint64_t s = 0;
    for (size_t i = 0; i < buf.size(); i += 8) s += (uint8_t)buf[i];
    g_sum += s;
  }
  unlink(path.c_str());
  return 0;
}
