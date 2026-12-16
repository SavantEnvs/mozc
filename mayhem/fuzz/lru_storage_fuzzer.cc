// Fuzzes the on-disk LRU storage format used for user-profile files
// (storage::LruStorage, e.g. the segment/boundary learning .db files):
// the input is written to a scratch file which LruStorage::Create opens
// (mmap + header validation), then every entry is read and a few
// lookups/inserts/touches run over the attacker-shaped table.
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "storage/lru_storage.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const char* tmp = std::getenv("TMPDIR");
  std::string path = std::string(tmp && *tmp ? tmp : "/tmp") + "/lru_fuzz_XXXXXX";
  std::vector<char> buf(path.begin(), path.end());
  buf.push_back('\0');
  const int fd = mkstemp(buf.data());
  if (fd < 0) abort();
  for (size_t off = 0; off < size;) {
    const ssize_t n = write(fd, data + off, size - off);
    if (n <= 0) abort();
    off += n;
  }
  close(fd);

  std::unique_ptr<mozc::storage::LruStorage> lru =
      mozc::storage::LruStorage::Create(buf.data());
  if (lru != nullptr) {
    uint64_t fp;
    std::string value;
    uint32_t last_access_time;
    for (size_t i = 0; i < lru->size(); ++i) {
      lru->Read(i, &fp, &value, &last_access_time);
    }
    (void)lru->Lookup("key");
    (void)lru->Touch("key");
    const std::string v(lru->value_size(), 'v');
    lru->Insert("key", v.data());
    lru->Insert("another", v.data());
    (void)lru->Lookup("another");
  }
  unlink(buf.data());
  return 0;
}
