#include "blitz_resume.h"
#include "blitz_campaign.h"
#include <rex/path_settings.h>
#include <rex/logging/log_category.h>
#include "generated/default/blitz2_funcs.h"
#include <rex/ppc/hook.h>
#include <utility>
#include <atomic>
#include <cstring>
#include <chrono>
#include <mutex>
#include <string_view>

namespace blitz::resume {
namespace {
using Clock = std::chrono::steady_clock;
std::mutex current_mutex;
std::optional<Campaign> current;
bool in_clubhouse = false;
bool in_main_menu = false;

std::atomic<bool> returning{false};
Campaign destination;
std::mutex reload_mutex;
std::optional<campaign::Request> reload_request;
std::string reload_error;
bool started_navigation = false;
Clock::time_point deadline, next_action;
// Screen engine -> stack -> current named screen, as in sub_823F8798.
std::string_view Screen(u8* base) {
  const u32 engine = REX_LOAD_U32(0x8299A1C0);
  if (!engine) return {};
  const u32 stack = REX_LOAD_U32(engine + 280);
  if (!stack) return {};
  const u32 depth = REX_LOAD_U32(stack + 424);
  if (depth >= 32) return {};
  const u32 entry = REX_LOAD_U32(stack + 428 + 4 * depth);
  if (!entry) return {};
  const auto name = reinterpret_cast<const char*>(base + entry + 5);
  return {name, strnlen(name, 64)};
}

int Option(PPCContext& ctx, u8* base, u32 id) {
  ctx.r3.u64 = REX_LOAD_U32(0x8299A1C0);
  ctx.r4.u64 = id;
  sub_82400360(ctx, base);
  return ctx.r3.s32;
}
std::optional<Campaign> CampaignAt(u8* base, int slot) {
  // The profile summary has five 288-byte records. +596 is the team
  // name accessor sub_82404998 and +20 is the count from sub_82407928.
  const u32 profile = REX_LOAD_U32(0x829B39C4);
  if (!profile || slot < 0 || slot >= 5 || static_cast<u32>(slot) >= REX_LOAD_U32(profile + 20))
    return {};
  std::string name;
  for (u32 i = 0; i < 16; ++i) {
    const u32 c = REX_LOAD_U16(profile + 596 + slot * 288 + 2 * i);
    if (!c) break;
    name += c < 128 ? static_cast<char>(c) : '?';
  }
  return Campaign{static_cast<unsigned>(slot), std::move(name)};
}
// Feed a short button press through the game's ordinary pad poll. This lets
// Blitz assign the primary player and finish its storage prompts as usual.
std::atomic<u16> button{0};
std::atomic<bool> start_keystroke{false};
std::atomic<Clock::rep> release_at{0};
void Press(u16 key) {
  release_at.store((Clock::now() + std::chrono::milliseconds(120)).time_since_epoch().count());
  if (key == 0x10) start_keystroke.store(true);
  button.store(key);
}

void LoadSlot(PPCContext ctx, u8* base, const campaign::Request& request) {
  const u32 profile = REX_LOAD_U32(0x829B39C4);
  const auto slot = request.slot.index;
  const auto active = CampaignAt(base, slot);
  campaign::require(active && active->team == request.slot.team, "Selected team differs from the loaded profile.");
  // The normal Continue action reads this slot descriptor in sub_8240B8B0.
  constexpr u32 capacity = 0x16800;
  const u32 offset = 0x29A0 + slot * capacity;
  const u32 descriptor = profile + 5368 + slot * 24;
  const u32 payload = REX_LOAD_U32(descriptor + 4);
  const u32 flags = REX_LOAD_U32(profile + 848 + 288 * slot);
  campaign::require(REX_LOAD_U32(descriptor) == capacity && payload == profile + offset &&
                    (flags & 0x84) == 0x84, "Unrecognized campaign slot in memory.");
  const size_t start = 0x440 + offset;
  // Cached campaign bytes can change during play. Identify the account separately
  // and take the serialized campaign from the checksum-verified disk image.
  for (const auto& account : std::filesystem::directory_iterator(REX_PATHS().user_root.Get())) {
    auto file = account.path() / "4D5707E8" / "00000001" / "BTLSave" / "Profiles";
    if (std::filesystem::is_regular_file(file) && file != request.slot.file) {
      const auto original = campaign::read(request.slot.file);
      campaign::require(start + capacity <= original.size() &&
                        std::memcmp(base + payload, original.data() + start, capacity) == 0,
                        "Could not match the selected save to the loaded account.");
      break;
    }
  }
  auto image = campaign::commit(request);
  campaign::require(start + capacity <= campaign::payloadEnd(image), "Incomplete campaign slot.");
  std::memcpy(base + payload, image.data() + start, capacity);
  for (u32 pos : {0x6DC + slot * 288, 0x18FC + slot * 4})
    REX_STORE_U32(profile + pos - 0x440, campaign::number(image, pos));
  ctx.r3.u64 = profile;
  sub_82404308(ctx, base);
  REX_STORE_U32(profile + 16, ctx.r3.u32);
  if (REX_LOAD_U32(profile + 28) == slot) {
    sub_8240B968(ctx, base);
    REXLOG_INFO("blitz: reloaded active campaign slot {} in clubhouse", slot);
  } else {
    REXLOG_INFO("blitz: refreshed stored campaign slot {}", slot);
  }
}

void Update(PPCContext& saved, u8* base, u32 manager) {
  if (!manager) return;
  const auto screen = Screen(base);
  const bool clubhouse = screen == "cm_clubhouse";
  const bool main_menu = screen == "m_mode_select";
  std::lock_guard request_guard(reload_mutex);
  if (reload_request) {
    if (clubhouse) {
      try {
        LoadSlot(saved, base, *reload_request);
      } catch (const std::exception& e) {
        reload_error = e.what();
      }
      reload_request.reset();
      returning.store(false);
    } else if (!started_navigation && !screen.empty() && !screen.starts_with("cm_") &&
               !screen.starts_with("a_") && !main_menu && screen != "m_campaign_team_select") {
      reload_error = "Open the campaign clubhouse and apply again.";
      REXLOG_WARN("blitz: campaign reload unavailable on screen '{}'", screen);
      reload_request.reset();
    } else if (!started_navigation && !screen.empty()) {
      REXLOG_INFO("blitz: campaign reload requested on screen '{}'", screen);
      destination = Current().value_or(Campaign{reload_request->slot.index, reload_request->slot.team});
      button.store(0);
      start_keystroke.store(false);
      next_action = Clock::now();

      started_navigation = true;
      returning.store(true);
    } else if (started_navigation && !returning.load()) {
      reload_error = "Could not open the selected campaign. Open its clubhouse and apply again.";
      reload_request.reset();
    }
  }
  if (clubhouse && !in_clubhouse) {
    // sub_824073E0 reads the active slot used for campaign cash and saves.
    const u32 profile = REX_LOAD_U32(0x829B39C4);
    std::lock_guard guard(current_mutex);
    current = profile ? CampaignAt(base, REX_LOAD_U32(profile + 28)) : std::nullopt;
  } else if (main_menu && !in_main_menu) {
    std::lock_guard guard(current_mutex);
    current.reset();
  }
  in_clubhouse = clubhouse;
  in_main_menu = main_menu;
  if (!returning.load()) return;
  if (clubhouse || Clock::now() >= deadline) {
    returning.store(false);
    return;
  }
  if (Clock::now() < next_action) return;
  next_action = Clock::now() + std::chrono::milliseconds(400);
  PPCContext ctx = saved;
  if (screen == "a_blitz_logo") {
    if (Option(ctx, base, 550948) == 0) Press(0x10);  // Start
  } else if (screen.starts_with("cm_")) {
    Press(0x2000);  // Back out of a campaign submenu to its clubhouse.
  } else if (screen == "m_mode_select") {
    const auto found = CampaignAt(base, destination.slot);
    if (!found || found->team != destination.team) {
      returning.store(false);
      return;
    }
    const int mode = Option(ctx, base, 550789);
    if (mode == 1)
      Press(8);  // Quick Play -> Campaign
    else if (mode == 2) {
      const int dialog = Option(ctx, base, 65);
      if (dialog == 0 || (dialog == 2 && Option(ctx, base, 553901) == 0))
        Press(0x1000);  // Open Campaign or confirm Continue.
    }
  } else if (screen == "m_campaign_team_select") {
    // The campaign preview uses sub_82405478(2) for the highlighted slot.
    const u32 slot = REX_LOAD_U32(0x8299A500);
    const auto preview = CampaignAt(base, slot);
    if (!preview) {
      returning.store(false);
      return;
    }
    if (slot != destination.slot)
      Press(slot < destination.slot ? 2 : 1);
    else if (preview->team == destination.team) {
      Press(0x1000);
      next_action = Clock::now() + std::chrono::seconds(1);
    } else
      returning.store(false);
  }
}
}  // namespace
bool GracePinnedForActiveSlot(u8* base) {
  const u32 profile = REX_LOAD_U32(0x829B39C4);
  if (!profile) return false;
  const u32 slot = REX_LOAD_U32(profile + 28);
  const auto active = CampaignAt(base, slot);
  if (!active) return false;
  try {
    std::vector<std::filesystem::path> profiles;
    for (const auto& account : std::filesystem::directory_iterator(REX_PATHS().user_root.Get())) {
      auto file = account.path() / "4D5707E8" / "00000001" / "BTLSave" / "Profiles";
      if (std::filesystem::is_regular_file(file)) profiles.push_back(file);
    }
    for (const auto& file : profiles) {
      if (!std::filesystem::is_regular_file(campaign::graceMarker(file,slot,active->team))) continue;
      if (profiles.size()==1) return true;
      const u32 offset = 0x29A0 + slot * 0x16800;
      auto image = campaign::read(file);
      if (0x440 + offset + 0x16800 <= image.size() &&
          !std::memcmp(base + profile + offset, image.data() + 0x440 + offset, 0x16800)) return true;
    }
  } catch (const std::exception& e) {
    REXLOG_WARN("blitz: cannot read campaign perk setting: {}", e.what());
  }
  return false;
}
void QueueReload(campaign::Request request) {
  std::lock_guard guard(reload_mutex);
  if (reload_request) return;
  reload_request = std::move(request);
  deadline = Clock::now() + std::chrono::seconds(45);
  started_navigation = false;
}
std::string TakeReloadError() {
  std::lock_guard guard(reload_mutex);
  if (reload_request && Clock::now() >= deadline) {
    returning.store(false);
    reload_request.reset();
    reload_error = "Open the campaign clubhouse and apply again.";
  }
  return std::exchange(reload_error, {});
}
std::optional<Campaign> Current() {
  std::lock_guard guard(current_mutex);
  return current;
}
// The sign-in screen reads the controller index from the keystroke queue,
// independently of the button-state poll. Report the same Start on player 0.
REX_HOOK_RAW(sub_824924A0) {
  if (returning.load() && ctx.r3.u32 == 0 && ctx.r5.u32 && start_keystroke.exchange(false)) {
    const u32 event = ctx.r5.u32;
    REX_STORE_U64(event, 0);
    REX_STORE_U16(event, 0x5814);
    REX_STORE_U16(event + 4, 1);
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_824924A0(ctx, base);
}

REX_HOOK_RAW(sub_82492390) {
  const u32 player = ctx.r3.u32, state = ctx.r4.u32;
  __imp__sub_82492390(ctx, base);
  if (!returning.load() || !state || ctx.r3.u32 != 0) return;
  const u16 keys = player == 0 && Clock::now().time_since_epoch().count() < release_at.load()
                       ? button.load()
                       : 0;
  // XInput clients can ignore a changed button mask on an unchanged packet number.
  static std::atomic<u32> sequence{0};
  REX_STORE_U32(state, sequence.fetch_add(1) + 1);
  REX_STORE_U16(state + 4, keys);
  REX_STORE_U16(state + 6, 0);
  REX_STORE_U64(state + 8, 0);
}

REX_HOOK_RAW(sub_823FA918) {
  const u32 manager = ctx.r4.u32;
  Update(ctx, base, manager);
  __imp__sub_823FA918(ctx, base);
}
}  // namespace blitz::resume
