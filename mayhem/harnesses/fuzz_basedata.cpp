// Fuzzes WTSBaseDataMgr's base-data loaders (sessions, commodities, contracts, holidays): the
// JSON/YAML files every WonderTrader engine loads at startup, then queries the loaded state.
// Input: byte 0 picks the format (.json/.yaml) and which loader the remaining bytes feed; the
// other loaders are fed the shipped sample files so cross-references are exercised.
#include <stdint.h>
#include <stddef.h>
#include "fuzz_common.h"
#include "WTSTools/WTSBaseDataMgr.h"
#include "Includes/WTSContractInfo.hpp"
#include "Includes/WTSSessionInfo.hpp"
#include "yaml.h"

static std::string g_dir;

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
  const char* d = getenv("WT_FUZZ_COMMON");
  g_dir = d ? d : "/mayhem/dist/common";
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) return -1;
  uint8_t sel = data[0] % 4;
  const char* suffix = (data[0] & 0x80) ? ".yaml" : ".json";
  std::string path = fuzz_write_temp(data + 1, size - 1, suffix);
  if (path.empty()) return 0;
  std::string sess = g_dir + "/sessions.json", comm = g_dir + "/commodities.json",
              cont = g_dir + "/contracts.json", hol = g_dir + "/holidays.json";
  WTSBaseDataMgr* mgr = new WTSBaseDataMgr();
  try {
    mgr->loadSessions(sel == 0 ? path.c_str() : sess.c_str());
    mgr->loadCommodities(sel == 1 ? path.c_str() : comm.c_str());
    mgr->loadContracts(sel == 2 ? path.c_str() : cont.c_str());
    mgr->loadHolidays(sel == 3 ? path.c_str() : hol.c_str());
  } catch (const YAML::Exception&) {
    // The YAML branch of WTSCfgLoader lets yaml-cpp's documented parse exception through.
    delete mgr;
    unlink(path.c_str());
    return 0;
  }
  volatile uint64_t sink = 0;
  WTSArray* ay = mgr->getContracts();
  if (ay) {
    for (auto it = ay->begin(); it != ay->end(); ++it) {
      WTSContractInfo* ci = (WTSContractInfo*)(*it);
      sink += strlen(ci->getCode());
      WTSCommodityInfo* commInfo = mgr->getCommodity(ci->getExchg(), ci->getProduct());
      if (commInfo) {
        WTSSessionInfo* s = mgr->getSession(commInfo->getSession());
        if (s) sink += s->getTradingMins() + s->getOpenTime() + s->getCloseTime();
        sink += mgr->getTradingDate(commInfo->getFullPid(), 20210104, 930);
        sink += mgr->isHoliday(commInfo->getFullPid(), 20210101);
      }
    }
    ay->release();
  }
  sink += mgr->getContractSize();
  delete mgr;
  unlink(path.c_str());
  return 0;
}
