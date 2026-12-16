// Fuzzes the mozc session engine (SessionHandler::EvalCommand reached through
// session::SessionHandlerInterpreter, the scenario-script driver behind
// session_handler_main). Each input is a scenario script: one command per
// line (SEND_KEYS, SEND_KEY, SELECT_CANDIDATE, SUBMIT_CANDIDATE,
// UNDO_OR_REWIND, SET_CONFIG, SET_REQUEST, ...), exactly the format of
// data/test/session/scenario/*.txt. This drives the composer, converter,
// predictor (incl. user-history revert), rewriters and session output.
//
// Per input, like upstream's session_handler_scenario_test (one interpreter per
// scenario): a new SessionHandlerInterpreter is built, so the SessionHandler,
// the session (composition mode, selection text), the interpreter's config and
// request copies and the request held by the handler all start from defaults.
// Its destructor deletes the session and resets the global config and the
// user history (ClearState). The engine's user prediction history is cleared
// before each input (ClearAllHistory, which also rewrites the history file).
//
// State kept across inputs on purpose: the Engine (converter, dictionaries,
// rewriters), built once from the read-only test data set; building it per
// input would cost ~1 s. The fresh interpreter reaches it through SharedEngine.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "absl/container/flat_hash_set.h"
#include "absl/flags/declare.h"
#include "absl/flags/flag.h"
#include "absl/log/globals.h"
#include "absl/status/status.h"
#include "absl/strings/str_split.h"
#include "absl/strings/string_view.h"
#include "absl/types/span.h"
#include "base/system_util.h"
#include "data_manager/testing/test_data_manager.h"
#include "engine/engine.h"
#include "google/protobuf/descriptor.h"
#include "mayhem_fuzz/shared_engine.h"
#include "protocol/commands.pb.h"
#include "protocol/config.pb.h"
#include "session/session_handler_tool.h"

ABSL_DECLARE_FLAG(bool, use_history_rewriter);

namespace {

mozc::EngineInterface* g_engine = nullptr;

// Commands that act on the IME. EXPECT_* lines only compare the last output
// inside the test tool, and MERGE_DECODER_EXPERIMENT_PARAMS CHECK-fails on a
// malformed text proto inside the test tool itself (session_handler_tool.cc),
// not in mozc; both are left out.
const absl::flat_hash_set<absl::string_view>& AllowedCommands() {
  static const auto* const kAllowed = new absl::flat_hash_set<absl::string_view>{
      "RESET_CONTEXT",         "SEND_KEYS",
      "SEND_KANA_KEYS",        "SEND_KEY",
      "SEND_KEY_WITH_OPTION",  "TEST_SEND_KEY",
      "TEST_SEND_KEY_WITH_OPTION", "UPDATE_COMPOSITION",
      "SELECT_CANDIDATE",      "SELECT_CANDIDATE_BY_VALUE",
      "SUBMIT_CANDIDATE",      "SUBMIT_CANDIDATE_BY_VALUE",
      "UNDO_OR_REWIND",        "DELETE_CANDIDATE_FROM_HISTORY",
      "SWITCH_COMPOSITION_MODE", "SET_DEFAULT_REQUEST",
      "SET_MOBILE_REQUEST",    "SET_HANDWRITING_REQUEST",
      "SET_REQUEST",           "SET_CONFIG",
      "SET_SELECTION_TEXT",    "UPDATE_MOBILE_KEYBOARD",
      "CLEAR_ALL",             "CLEAR_USER_PREDICTION",
  };
  return *kAllowed;
}

// The test tool's field-path setters (SetOrAddFieldValueFromString and
// ParseProtobufFromString, session_handler_tool.cc) take every name but the
// last as a singular message field and call Reflection::MutableMessage on it
// without checking, and read value[0] without checking for an empty value.
// A path breaking that is a crash in the test tool, not in mozc: skip it.
bool ToolCanSetPath(const google::protobuf::Descriptor* d,
                    absl::Span<const absl::string_view> names,
                    absl::string_view value) {
  if (names.empty() || value.empty()) return false;
  for (size_t i = 0; i + 1 < names.size(); ++i) {
    const google::protobuf::FieldDescriptor* f = d->FindFieldByName(names[i]);
    if (f == nullptr || f->is_repeated() ||
        f->cpp_type() != google::protobuf::FieldDescriptor::CPPTYPE_MESSAGE) {
      return false;
    }
    d = f->message_type();
  }
  return true;
}

bool ToolCanEval(const std::vector<std::string>& args) {
  const std::string& cmd = args[0];
  if (cmd == "SET_CONFIG" || cmd == "SET_REQUEST") {
    if (args.size() < 3) return true;  // Rejected by the tool's own check.
    const std::vector<absl::string_view> names(args.begin() + 1,
                                               args.end() - 1);
    return ToolCanSetPath(cmd == "SET_CONFIG"
                              ? mozc::config::Config::descriptor()
                              : mozc::commands::Request::descriptor(),
                          names, args.back());
  }
  if (cmd == "SEND_KEY_WITH_OPTION" || cmd == "TEST_SEND_KEY_WITH_OPTION") {
    for (size_t i = 2; i < args.size(); ++i) {
      const absl::string_view text = args[i];
      const size_t sep = text.find('=');
      const std::vector<absl::string_view> names = absl::StrSplit(
          text.substr(0, sep), '.', absl::SkipEmpty());
      if (!ToolCanSetPath(mozc::commands::Input::descriptor(), names,
                          text.substr(sep + 1))) {
        return false;
      }
    }
  }
  return true;
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
  const char* tmp = std::getenv("TMPDIR");
  std::string dir = std::string(tmp && *tmp ? tmp : "/tmp") + "/mozc_fuzz_XXXXXX";
  std::vector<char> buf(dir.begin(), dir.end());
  buf.push_back('\0');
  if (mkdtemp(buf.data()) == nullptr) abort();
  mozc::SystemUtil::SetUserProfileDirectory(buf.data());
  absl::SetFlag(&FLAGS_use_history_rewriter, true);
  // Logging only slows the fuzzer down (constant, set once).
  absl::SetMinLogLevel(absl::LogSeverityAtLeast::kInfinity);
  absl::SetStderrThreshold(absl::LogSeverityAtLeast::kInfinity);
  auto engine = mozc::Engine::CreateEngine(
      std::make_unique<const mozc::testing::TestDataManager>());
  if (!engine.ok()) abort();
  g_engine = engine->release();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  g_engine->ClearUserPrediction();
  auto handler = std::make_unique<mozc::session::SessionHandlerInterpreter>(
      std::make_unique<mozc_fuzz::SharedEngine>(g_engine));
  const absl::string_view script(reinterpret_cast<const char*>(data), size);
  for (absl::string_view line : absl::StrSplit(script, '\n')) {
    const std::vector<std::string> args = handler->Parse(line);
    if (args.empty() || !AllowedCommands().contains(args[0])) continue;
    if (!ToolCanEval(args)) continue;
    // The result (bad arguments, failed MOZC_ASSERTs) is irrelevant here.
    (void)handler->Eval(args);
  }
  handler.reset();
  return 0;
}
