// Fuzzes the user prediction history a profile carries: the input is the
// decoded payload of the user-history file (`user://.history.db`, a serialized
// user_history_predictor::UserHistory). The file on disk is AES-encrypted with
// a per-profile key (EncryptedStringStorage), so mutated file bytes would never
// get past decryption; the harness writes the input through
// EncryptedStringStorage::Save, the way the engine saves it, and the engine
// then loads it through its own path: Engine::ReloadAndWait ->
// UserHistoryPredictor::Reload -> UserHistoryStorage::Load (decrypt, parse,
// next-entry migration, LRU rebuild). A fixed session script then makes the
// predictor use the loaded entries: desktop and mobile suggestions, prediction,
// zero-query next-entry suggestions after a commit, learning on commit and
// UNDO_OR_REWIND (UserHistoryPredictor::Revert, the partial-revert code of
// upstream commit 674b062). Entry fields such as inner_segment_boundary come
// straight from the input.
//
// State: per input, a new SessionHandlerInterpreter (session, config, request)
// is built and destroyed, and the history is cleared afterwards
// (ClearAllHistory, which also rewrites the file). Kept across inputs: the
// Engine built once from the read-only test data set (~1 s to build).
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "absl/flags/declare.h"
#include "absl/flags/flag.h"
#include "absl/log/globals.h"
#include "absl/strings/string_view.h"
#include "base/config_file_stream.h"
#include "base/system_util.h"
#include "data_manager/testing/test_data_manager.h"
#include "engine/engine.h"
#include "mayhem_fuzz/shared_engine.h"
#include "prediction/user_history_predictor.pb.h"
#include "session/session_handler_tool.h"
#include "storage/encrypted_string_storage.h"

ABSL_DECLARE_FLAG(bool, use_history_rewriter);

namespace {

mozc::EngineInterface* g_engine = nullptr;
std::string* g_history_path = nullptr;

constexpr const char* kScript[] = {
    "SEND_KEY\tON",
    "SEND_KEYS\ta",
    "SEND_KEY\tTab",
    "SEND_KEY\tEnter",
    "UNDO_OR_REWIND",
    "SEND_KEYS\tk",
    "SEND_KEY\tTab",
    "SEND_KEY\tTab",
    "SEND_KEY\tEnter",
    "SEND_KEYS\tsi",
    "SEND_KEY\tDown",
    "SEND_KEY\tEscape",
    "RESET_CONTEXT",
    "SET_MOBILE_REQUEST",
    "SWITCH_COMPOSITION_MODE\tHIRAGANA",
    "SEND_KEYS\ta",
    "SUBMIT_CANDIDATE\t0",
    "UNDO_OR_REWIND",
    "SEND_KEYS\tt",
    "SUBMIT_CANDIDATE\t0",
    "SUBMIT_CANDIDATE\t1",
};

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
  const char* tmp = std::getenv("TMPDIR");
  std::string dir = std::string(tmp && *tmp ? tmp : "/tmp") + "/mozc_hist_XXXXXX";
  std::vector<char> buf(dir.begin(), dir.end());
  buf.push_back('\0');
  if (mkdtemp(buf.data()) == nullptr) abort();
  mozc::SystemUtil::SetUserProfileDirectory(buf.data());
  absl::SetFlag(&FLAGS_use_history_rewriter, true);
  absl::SetMinLogLevel(absl::LogSeverityAtLeast::kInfinity);
  absl::SetStderrThreshold(absl::LogSeverityAtLeast::kInfinity);
  g_history_path = new std::string(
      mozc::ConfigFileStream::GetFileName("user://.history.db"));
  auto engine = mozc::Engine::CreateEngine(
      std::make_unique<const mozc::testing::TestDataManager>());
  if (!engine.ok()) abort();
  g_engine = engine->release();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const absl::string_view payload(reinterpret_cast<const char*>(data), size);
  // UserHistoryStorage::Load drops anything that is not a UserHistory message
  // (ParseFromString, user_history_storage.cc); don't spend a session on it.
  mozc::user_history_predictor::UserHistory proto;
  if (!proto.ParseFromString(payload)) return -1;
  // Encryptor::EncryptString refuses empty data, so an empty history is never
  // written as a payload (base/encryptor.cc).
  if (payload.empty()) return -1;

  if (!mozc::storage::EncryptedStringStorage(*g_history_path).Save(payload)) {
    abort();  // The profile directory is ours; a failed write is a harness bug.
  }
  g_engine->ReloadAndWait();

  auto handler = std::make_unique<mozc::session::SessionHandlerInterpreter>(
      std::make_unique<mozc_fuzz::SharedEngine>(g_engine));
  for (const char* line : kScript) {
    const std::vector<std::string> args = handler->Parse(line);
    (void)handler->Eval(args);
  }
  handler.reset();
  g_engine->ClearUserPrediction();
  return 0;
}
