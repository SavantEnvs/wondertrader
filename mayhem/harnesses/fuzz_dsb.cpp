// Fuzzes the WtDtHelper C API readers of history and realtime data files:
//  - .dsb history files (read_dsb_*): BlockHeader/BlockHeaderV2 parsing, zstd decompression of
//    the block, old-struct-version conversion;
//  - .dmb realtime block files (read_dmb_bars/read_dmb_ticks): RTKlineBlock/RTTickBlock headers.
// The first input byte picks the reader; the rest is the file content. The callbacks read every
// item they are handed (as a consumer such as the Python wrapper does), so a count in the file
// that runs past the data is caught: an overread in touch_items (fuzz_dtfile.h) is the API
// handing out a count larger than its buffer (read_dmb_* pass the file's _size unchecked).
#include <stdint.h>
#include <stddef.h>
#include <stdexcept>
#include "fuzz_common.h"
#include "fuzz_dtfile.h"
#include "WtDtHelper/WtDtHelper.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) return -1;
  uint8_t sel = data[0] % 7;
  std::string path = fuzz_write_temp(data + 1, size - 1, sel < 5 ? ".dsb" : ".dmb");
  if (path.empty()) return 0;
  try {
    switch (sel) {
      case 0: read_dsb_bars(path.c_str(), cb_bars, cb_count, cb_log); break;
      case 1: read_dsb_ticks(path.c_str(), cb_ticks, cb_count, cb_log); break;
      case 2: read_dsb_order_details(path.c_str(), cb_orddtl, cb_count, cb_log); break;
      case 3: read_dsb_order_queues(path.c_str(), cb_ordque, cb_count, cb_log); break;
      case 4: read_dsb_transactions(path.c_str(), cb_trans, cb_count, cb_log); break;
      case 5: read_dmb_bars(path.c_str(), cb_bars, cb_count, cb_log); break;
      case 6: read_dmb_ticks(path.c_str(), cb_ticks, cb_count, cb_log); break;
    }
  } catch (const std::exception&) {
    // WTSCmpHelper::uncompress_data rejects a corrupt block by throwing (std::runtime_error on a
    // size mismatch; std::length_error from std::string::resize when the header claims an
    // impossible size). Exceptions are its error channel, not memory errors.
  }
  unlink(path.c_str());
  return 0;
}
