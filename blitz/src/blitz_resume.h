#pragma once
#include <optional>
#include <cstdint>
#include <string>

namespace blitz::campaign { struct Request; }
namespace blitz::resume {
struct Campaign {
  unsigned slot;
  std::string team;
};
std::optional<Campaign> Current();
bool GracePinnedForActiveSlot(uint8_t* base);
void QueueReload(campaign::Request request);
std::string TakeReloadError();
}  // namespace blitz::resume
