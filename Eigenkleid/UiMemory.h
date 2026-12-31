// Eigenkleid: a user interface without a display that keeps the requests and posts prepared events, for tests.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_UiMemory_H
#define Eigenkleid_UiMemory_H

#include "Ui.h"

namespace Eigenkleid {
namespace ui {

// Calls the functions after each refresh and each request, on the thread of the interpreter; it can read the objects
// and post events. A real program posts them from its own thread.
class MemoryBackend : public Backend {
 public:
  std::function<void()> onRefresh;
  std::function<void(const Request&)> onRequest;

  void refresh() override {
    ++m_refreshes;
    if (onRefresh) onRefresh();
  }
  void request(const Request& r) override {
    m_requests.push_back(r);
    if (onRequest) onRequest(r);
  }
  void cancel(uint64_t id) override { m_cancelled.push_back(id); }

  size_t refreshes() const { return m_refreshes; }
  const std::vector<Request>& requests() const { return m_requests; }
  const std::vector<uint64_t>& cancelled() const { return m_cancelled; }

 private:
  size_t m_refreshes = 0;
  std::vector<Request> m_requests;
  std::vector<uint64_t> m_cancelled;
};

}  // namespace ui
}  // namespace Eigenkleid

#endif  // Eigenkleid_UiMemory_H
