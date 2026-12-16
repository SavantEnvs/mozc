// A non-owning EngineInterface that forwards every call to one long-lived
// Engine. SessionHandlerInterpreter (and the SessionHandler inside it) take
// ownership of their engine; wrapping the shared Engine lets a harness build a
// fresh interpreter -- new SessionHandler, session, config and request -- for
// every input without paying the ~1 s Engine construction each time.
#ifndef MOZC_MAYHEM_FUZZ_SHARED_ENGINE_H_
#define MOZC_MAYHEM_FUZZ_SHARED_ENGINE_H_

#include <memory>
#include <string>
#include <vector>

#include "absl/strings/string_view.h"
#include "engine/engine_converter_interface.h"
#include "engine/engine_interface.h"

namespace mozc_fuzz {

class SharedEngine final : public mozc::EngineInterface {
 public:
  explicit SharedEngine(mozc::EngineInterface* engine) : engine_(engine) {}

  std::unique_ptr<mozc::engine::EngineConverterInterface>
  CreateEngineConverter() const override {
    return engine_->CreateEngineConverter();
  }
  absl::string_view GetDataVersion() const override {
    return engine_->GetDataVersion();
  }
  bool Reload() override { return engine_->Reload(); }
  bool Sync() override { return engine_->Sync(); }
  bool Wait() override { return engine_->Wait(); }
  bool ReloadAndWait() override { return engine_->ReloadAndWait(); }
  bool ClearUserHistory() override { return engine_->ClearUserHistory(); }
  bool ClearUserPrediction() override {
    return engine_->ClearUserPrediction();
  }
  bool AddUserHistory(absl::string_view key, absl::string_view value) override {
    return engine_->AddUserHistory(key, value);
  }
  std::vector<std::string> GetPosList() const override {
    return engine_->GetPosList();
  }
  bool MaybeReloadEngine(mozc::EngineReloadResponse* response) override {
    return engine_->MaybeReloadEngine(response);
  }
  bool SendEngineReloadRequest(
      const mozc::EngineReloadRequest& request) override {
    return engine_->SendEngineReloadRequest(request);
  }
  bool SendSupplementalModelReloadRequest(
      const mozc::EngineReloadRequest& request) override {
    return engine_->SendSupplementalModelReloadRequest(request);
  }

 private:
  mozc::EngineInterface* engine_;
};

}  // namespace mozc_fuzz

#endif  // MOZC_MAYHEM_FUZZ_SHARED_ENGINE_H_
