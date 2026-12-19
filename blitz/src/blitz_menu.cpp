// blitz - ReXGlue Recompiled Project
//
// Options menu / launcher. See blitz_menu.h (credits darkuni's MIT-licensed menu).

#include "blitz_menu.h"
#include "blitz_campaign.h"
#include "blitz_juice.h"
#include "blitz_lan_records.h"
#include "blitz_lan_play.h"
#include "blitz_resume.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

#include <imgui.h>

#include <rex/app/app.h>
#include <rex/logging/log_category.h>
#include <rex/path_settings.h>
#include <rex/settings_registry.h>
#include <rex/ui/ui_system.h>

#include "blitz_look.h"
#include "blitz_settings.h"
#include "blitz_tools.h"
#include "blitz_ui.h"
#include "blitz_updater.h"


uint64_t LanXuid();  // blitz_lan.cpp: this PC's LAN player
namespace blitz::lan {
void ApplyName();          // blitz_lan.cpp: show a changed name in game
uint32_t ActiveBonus();    // blitz_lan.cpp: the bonus mode the LAN session plays now (0 none)
const char* BonusModeName(uint32_t mode);
}

namespace blitz {
namespace {

using namespace blitz::ui;


// ------------------------------------------------------------------ settings helpers
rex::SettingsRegistry& Reg() { return rex::GetSettingsRegistry(); }

std::string GetText(const char* name) {
  if (auto s = Reg().Find(name); s && *s) return (*s)->GetText();
  return {};
}
bool GetBool(const char* name) { return GetText(name) == "true"; }
int GetInt(const char* name) { return std::atoi(GetText(name).c_str()); }
double GetF64(const char* name) { return std::atof(GetText(name).c_str()); }
bool RestartPending(const char* name) {
  if (auto s = Reg().Find(name); s && *s) return (*s)->IsRestartPending();
  return false;
}
void Set(const char* name, const std::string& value) {
  if (auto r = Reg().SetText(name, value); !r) {
    REXLOG_WARN("blitz menu: could not set {} = {}", name, value);
  }
}
void SetBool(const char* name, bool v) { Set(name, v ? "true" : "false"); }
void SetInt(const char* name, int v) { Set(name, std::to_string(v)); }
void SetF64(const char* name, double v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", v);
  Set(name, buf);
}

void Save() {
  const auto path = REX_PATHS().config_file.Get();
  if (auto r = Reg().Save(path); !r) {
    REXLOG_WARN("blitz menu: could not save settings");
  }
}

// ------------------------------------------------------------------ rows
enum Row {
  kStartGame,
  kUpdates,
  kDisplayMode,
  kRenderRes,
  kFrameRate,
  kAntiAlias,
  kUpscaling,
  kFiltering,
  kAspect,
  kScreenShape,
  kVolume,
  kMuteUnfocused,
  kAudioBuffer,
  kFpsCounter,
  kSmartWait,
  kLauncherAtStart,
  kSkipIntro,
  kUnlockAll,
  kCheats, kMatchJuice, kMatchEffect, kSaveEditor, kWeeklyJuice, kJuiceChoice, kKeepJuice, kCampaignSlot, kFranchiseCheat, kRosterCheat, kMoneyCheat, kRepCheat, kFillGear, kBestGear, kSaveGrace, kTeamPro, kTeamCon, kSeasonStats, kStatField, kCheatApply, kClash, kUnleashed, kGraceBuff, kMyScore, kTheirScore, kEndMatch, kCheatBack,
  kLanRecords, kLanName, kLanBonus, kLanOverall, kLanRank, kLanOpponent, kLanRecord, kLanPoints,
  kLanRematch, kLanHistory, kLanResult, kLanMode, kLanLast,
  kBugReport,
  kCloseMenu,
  kQuit,
};

const char* MeterSetting(Row row) {
  return row == kClash ? "blitz.unlimited_clash" : "blitz.unlimited_unleashed";
}

const std::vector<Row> kLauncherRows = {
    kStartGame, kUpdates, kDisplayMode, kRenderRes,  kFrameRate, kAntiAlias,  kUpscaling, kFiltering,
    kAspect,    kScreenShape, kVolume,  kMuteUnfocused, kAudioBuffer, kFpsCounter,
    kSmartWait, kLauncherAtStart, kSkipIntro, kUnlockAll, kBugReport, kQuit};
const std::vector<Row> kInGameRows = {
    kCheats, kLanRecords, kDisplayMode, kRenderRes,  kFrameRate,  kAntiAlias,   kUpscaling, kFiltering,
    kAspect,      kScreenShape, kVolume,     kMuteUnfocused, kAudioBuffer,  kFpsCounter,
    kSmartWait, kLauncherAtStart, kSkipIntro, kUnlockAll, kBugReport, kCloseMenu, kQuit};

constexpr const char* kRestartSettings[] = {"gpu.resolution_scale_x", "gpu.xenos.swap_post_effect",
                                            "blitz.aspect_ratio",
                                            "apu.max_queued_frames"};

constexpr int kMaxScale = 4;
// The menu offers only the scales that held 60 fps on an RTX 4070 SUPER (2026-11-27):
// the game's speed follows its frame rate, so a heavier scale plays in slow motion.
// Higher ones still work from blitz.toml or the command line and show as custom.
constexpr int kMenuMaxScale = 2;
const char* const kRenderLabels[] = {"1x  1280x720 (original)", "2x  2560x1440", "3x  3840x2160",
                                     "4x  5120x2880"};

const char* const kAAValues[] = {"none", "fxaa", "fxaa_extreme"};
const char* const kAALabels[] = {"Off", "FXAA", "FXAA (extreme)"};
constexpr int kAACount = 3;

// gpu.anisotropic_override: -1 game, 0 off, 1..5 = 1x..16x. "Off" is not offered:
// it can only look worse than the game's own filtering.
const int kAnisoValues[] = {-1, 2, 3, 4, 5};
const char* const kAnisoLabels[] = {"Game default", "2x", "4x", "8x", "16x"};
constexpr int kAnisoCount = 5;

const int kAudioFrames[] = {8, 16, 32, 64};
const char* const kAudioLabels[] = {"Small (8)", "Medium (16)", "Large (32)", "Max (64)"};
constexpr int kAudioCount = 4;

// gpu.xenos.present_effect: how the picture is scaled to the window.
const char* const kUpscaleValues[] = {"bilinear", "fsr", "cas"};
const char* const kUpscaleLabels[] = {"Off", "AMD FSR 1", "AMD CAS"};
constexpr int kUpscaleCount = 3;

const char* const kShapeValues[] = {"16:9", "21:9", "32:9"};
const char* const kShapeLabels[] = {"16:9 (original)", "21:9 ultrawide", "32:9 super ultrawide"};
constexpr int kShapeCount = 3;

int UpscaleIndex() {
  const std::string v = GetText("gpu.xenos.present_effect");
  for (int i = 0; i < kUpscaleCount; i++)
    if (v == kUpscaleValues[i]) return i;
  return 0;
}
int ShapeIndex() {
  const std::string v = GetText("blitz.aspect_ratio");
  for (int i = 0; i < kShapeCount; i++)
    if (v == kShapeValues[i]) return i;
  return 0;
}
int AAIndex() {
  const std::string v = GetText("gpu.xenos.swap_post_effect");
  for (int i = 0; i < kAACount; i++)
    if (v == kAAValues[i]) return i;
  return 0;
}
int AnisoIndex() {
  const int v = GetInt("gpu.anisotropic_override");
  for (int i = 0; i < kAnisoCount; i++)
    if (kAnisoValues[i] == v) return i;
  return 0;
}
int AudioIndex() {
  const int v = GetInt("apu.max_queued_frames");
  int best = 0;
  for (int i = 0; i < kAudioCount; i++)
    if (kAudioFrames[i] <= v) best = i;
  return best;
}
int ScaleIndex() { return std::clamp(GetInt("gpu.resolution_scale_x"), 1, kMaxScale) - 1; }

const char* Label(Row row) {
  switch (row) {
    case kStartGame: return "START GAME";
    case kUpdates: return "Updates";
    case kDisplayMode: return "Display mode";
    case kRenderRes: return "Render resolution";
    case kFrameRate: return "Frame rate";
    case kAntiAlias: return "Anti-aliasing";
    case kUpscaling: return "Upscaling";
    case kScreenShape: return "Screen shape";
    case kFiltering: return "Texture filtering";
    case kAspect: return "Aspect ratio";
    case kVolume: return "Volume";
    case kMuteUnfocused: return "Mute in background";
    case kAudioBuffer: return "Audio buffer";
    case kFpsCounter: return "FPS counter";
    case kSmartWait: return "CPU waits";
    case kLauncherAtStart: return "Launcher at startup";
    case kSkipIntro: return "Intro video";
    case kCheats: return "Cheats";
    case kMatchJuice: return "Match juice effects";
    case kStatField:
    case kMatchEffect: return "";  // Named by the selected table entry.
    case kWeeklyJuice: return "Juice of the Week";
    case kKeepJuice: return "Keep current juice";
    case kJuiceChoice: return "";
    case kSaveEditor: return "Save editing";
    case kCampaignSlot: return "Campaign";
    case kFranchiseCheat: return "Max Franchise ratings";
    case kRosterCheat: return "Max roster ratings";
    case kMoneyCheat: return "Max money";
    case kRepCheat: return "Reputation";
    case kFillGear: return "Fill sponsor slots";
    case kBestGear: return "Max sponsor rewards";
    case kClash: return "Unlimited Clash meter";
    case kUnleashed: return "Unlimited Unleashed";
    case kGraceBuff: return "Grace match boost";
    case kSaveGrace: return "Grace stamina (+10%)";
    case kTeamPro: return "Team pro";
    case kTeamCon: return "Team con";
    case kSeasonStats: return "Franchise stats";
    case kEndMatch: return "End match";
    case kMyScore: return "Home score";
    case kTheirScore: return "Away score";
    case kCheatApply: return "Apply and reload";
    case kCheatBack: return "Back";
    case kLanRecords: return "LAN records";
    case kLanName: return "Your name";
    case kLanBonus: return "Host bonus mode";
    case kLanOverall: return "Your LAN record";
    case kLanRank: return "Leaderboard rank";
    case kLanOpponent: return "Opponent";
    case kLanRecord: return "Head-to-head record";
    case kLanPoints: return "Points for / against";
    case kLanLast: return "Last played";
    case kLanRematch: return "Rematch";
    case kLanHistory: return "Match history";
    case kLanResult: return "Result";
    case kLanMode: return "Match mode";
    case kUnlockAll: return "Unlock all extras";
    case kBugReport: return "Make a bug report";
    case kCloseMenu: return "Close menu";
    case kQuit: return "Quit";
  }
  return "";
}

const char* Note(Row row) {
  switch (row) {
    case kUpdates: {
      static std::string note;  // outlives this frame's call
      switch (updater::GetState()) {
        case updater::State::kAvailable:
          note = "Enter: download " + updater::Latest() + " and restart. Settings, saves and the game stay.";
          break;
        case updater::State::kDownloading:
        case updater::State::kInstalling: note = "Updating: the launcher restarts when it is done."; break;
        case updater::State::kFailed: note = updater::Message() + ". Enter to try again."; break;
        default:
          note = GetBool("blitz.check_updates") ? "Checks GitHub for a newer release at startup. Enter checks now."
                                                : "Off: no update checks. Enter checks once now.";
      }
      return note.c_str();
    }
    case kStartGame: return "Start Blitz: The League II with these settings.";
    case kDisplayMode: return "Borderless fullscreen or a window.";
    case kRenderRes: return "Below 60 fps the game is in slow motion: pick the highest that holds 60.";
    case kFrameRate: return "30: full game speed on PCs that can't hold 60 (two game steps per frame).";
    case kAntiAlias: return "FXAA smooths jagged edges.";
    case kUpscaling: return "Sharper scaling to your screen. FSR shines at 1x on a big screen.";
    case kScreenShape: return "Ultrawide widens the 3D view; the HUD is stretched to fit.";
    case kFiltering: return "Anisotropic filtering: sharper textures at an angle.";
    case kAspect: return "Keep the game's shape with bars, or stretch to the window.";
    case kVolume: return "Master volume.";
    case kMuteUnfocused: return "Silence the game when its window is in the background.";
    case kAudioBuffer: return "Bigger fixes crackles, smaller has less delay.";
    case kFpsCounter: return "Show frame rate in the corner (also F3).";
    case kSmartWait: return "Smart: idle threads sleep (less CPU, cooler laptops). Console: as the Xbox.";
    case kLauncherAtStart: return "Off starts the game directly. Press F1 or hold Start for options.";
    case kSkipIntro: return "Skip goes straight to loading instead of the opening logo video.";
    case kUnlockAll: return "Bonus modes, TD codes, concept art and movies. Your save keeps what you earned.";
    case kBugReport: return "Packs the newest logs and your settings (user names hidden) into one file for a GitHub issue.";
    case kCloseMenu: return "Back to the game.";
    default: return nullptr;
  }
  return nullptr;
}

std::string Value(Row row) {
  switch (row) {
    case kUpdates:
      switch (updater::GetState()) {
        case updater::State::kChecking: return "Checking...";
        case updater::State::kUpToDate:
          return std::string(GetBool("blitz.check_updates") ? "Up to date (" : "Off (up to date, ") +
                 updater::Version() + ")";
        case updater::State::kAvailable: return "Version " + updater::Latest() + " - install";
        case updater::State::kDownloading: return "Downloading " + std::to_string(updater::Progress()) + "%";
        case updater::State::kInstalling: return "Installing...";
        case updater::State::kReady: return "Restarting...";
        case updater::State::kFailed: return "Could not update - retry";
        default: return GetBool("blitz.check_updates") ? "Check at startup" : "Off";
      }
    case kClash:
    case kUnleashed: {
      const int team = GetInt(MeterSetting(row));
      return team == 1 ? "Home" : team == 2 ? "Away" : "Off";
    }
    case kDisplayMode: return GetBool("ui.fullscreen") ? "Fullscreen" : "Windowed";
    case kRenderRes:
      return std::string(kRenderLabels[ScaleIndex()]) +
             (ScaleIndex() + 1 > kMenuMaxScale ? " (custom)" : "");
    case kFrameRate: return GetText("blitz.frame_mode") == "30" ? "30 fps" : "60 fps (original)";
    case kAntiAlias: return kAALabels[AAIndex()];
    case kUpscaling: return kUpscaleLabels[UpscaleIndex()];
    case kScreenShape: return kShapeLabels[ShapeIndex()];
    case kFiltering: return kAnisoLabels[AnisoIndex()];
    case kAspect: return GetBool("gpu.xenos.present_letterbox") ? "Keep shape" : "Stretch";
    case kVolume:
      return std::to_string(static_cast<int>(std::lround(GetF64("apu.gain") * 100.0))) + "%";
    case kMuteUnfocused: return GetBool("apu.mute_unfocused") ? "On" : "Off";
    case kAudioBuffer: return kAudioLabels[AudioIndex()];
    case kFpsCounter: return GetBool("blitz.show_fps") ? "On" : "Off";
    case kSmartWait: return GetBool("blitz.smart_wait") ? "Smart" : "Console";
    case kLauncherAtStart: return GetBool("blitz.launcher") ? "On" : "Off";
    case kSkipIntro: return GetBool("blitz.skip_intro") ? "Skip" : "Play";
    case kUnlockAll: return GetBool("blitz.unlock_all") ? "On" : "Off";
    case kGraceBuff: return GetBool("blitz.grace_buff") ? "On" : "Off";
    default: return {};
  }
}

bool IsOptionRow(Row row) {
  return row != kLanRecords && row != kMatchJuice && row != kJuiceChoice && row != kKeepJuice && row != kCheats && row != kSaveEditor && row != kCheatApply && row != kCheatBack && row != kEndMatch &&
         row != kStartGame && row != kBugReport && row != kCloseMenu && row != kQuit;
}

// Setting that decides the "applies after restart" marker for a row.
const char* RestartSetting(Row row) {
  switch (row) {
    case kRenderRes: return "gpu.resolution_scale_x";
    case kAntiAlias: return "gpu.xenos.swap_post_effect";
    case kScreenShape: return "blitz.aspect_ratio";
    case kAudioBuffer: return "apu.max_queued_frames";
    default: return nullptr;
  }
}

template <typename T>
int Wrap(int i, int dir, T count) {
  return (i + dir + static_cast<int>(count)) % static_cast<int>(count);
}

constexpr const char* kHint =
    "Up/Down select, Left/Right change, Enter/A choose.  * = after restart";

// ================================================================== menu
class BlitzMenu final : public rex::ui::IDialog {
 public:
  BlitzMenu(rex::ui::IUISystem& ui, std::atomic<LauncherChoice>* launcher)
      : ui_(ui), launcher_(launcher), rows_(launcher ? kLauncherRows : kInGameRows) {}

  bool NeedsContinuousPaint() const override { return true; }
  bool WantsExclusiveInput() const override { return true; }  // the game doesn't see the pad
  bool OnToggle() override { return false; }
  void OnShow() override {
    if (!launcher_) { page_ = Page::Options; rows_ = kInGameRows; sel_ = 0; }
    editing_ = false;
    status_.clear();
    quit_armed_ = false;
    wait_release_ = true;  // swallow the press that opened the menu
    closing_ = false;
  }
  void OnClose() override {}

  bool Draw(ImGuiIO& io) override {
    if (io.DisplaySize.x <= 0 || io.DisplaySize.y <= 0) return true;
    if (closing_) return true;  // the posted ShowOverlay(false) below removes us
    bool keep_open = true;

    // ---- input
    int move = 0, activate = 0;
    back_pressed_ = false;
    const double now = ImGui::GetTime();
    const InputState in = ReadInput(launcher_ != nullptr);
    if (editing_) {
      EditName(in, now);
    } else if (wait_release_) {
      if (!in.up && !in.down && !in.left && !in.right && !in.accept && !in.back) {
        wait_release_ = false;
      }
    } else {
      if (up_.Update(in.up, now)) move = -1;
      if (down_.Update(in.down, now)) move = 1;
      if (left_.Update(in.left, now)) activate = -1;
      if (right_.Update(in.right, now)) activate = 2;  // 2 = change only, never "choose"
      if (accept_.Update(in.accept, now, false)) activate = 1;
      back_pressed_ = back_.Update(in.back, now, false);
      if (back_pressed_ && !launcher_ && !popup_) {
        if (page_ != Page::Options) GoBack(); else keep_open = false;
      }
    }
    if (move && !popup_) {
      sel_ = Wrap(sel_, move, static_cast<int>(rows_.size()));
      cheat_confirm_ = false;
      quit_armed_ = false;
    }

    // ---- layout
    look::EnsureFonts();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##blitz_menu", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Back can change pages during input. Size the panel from the rows we will draw.
    constexpr float width = 920.f, row_height = 24.f * 1.32f;
    const float header = launcher_ ? 150.f : 78.f;
    const float height = header + (rows_.size() + (launcher_ ? 0.3f : 0.f) + 3.8f) * row_height;
    const float scale = std::min(io.DisplaySize.x / (width + 44.f),
                                 io.DisplaySize.y / std::max(900.f, height + 28.f));
    Painter p{dl, look::Body() ? look::Body() : ImGui::GetFont(), 24.0f * scale};
    const float lh = row_height * scale, title_h = header * scale;
    const float pw = width * scale, ph = height * scale;
    const float px = (io.DisplaySize.x - pw) / 2;
    const float py = (io.DisplaySize.y - ph) / 2;
    const float left = px + 34 * scale, right = px + pw - 34 * scale;
    const float value_x = left + (right - left) * 0.40f;
    auto fit = [&](float x, float y, float available, const char* text, ImU32 color, float size = 1.f) {
      if (available <= 0) return;
      const float measured = p.TextWidth(text, size);
      if (measured <= available) {
        p.Text(x, y, text, color, size);
        return;
      }
      // ImGui rounds baked font sizes to pixels. Check the fitted width too.
      float pixels = std::max(1.f, std::floor(p.size * size * available / measured));
      while (pixels > 1 && p.TextWidth(text, pixels / p.size) > available) --pixels;
      dl->PushClipRect(ImVec2(x, y - 1), ImVec2(x + available, y + lh), true);
      p.Text(x, y + (p.size * size - pixels) / 2, text, color, pixels / p.size);
      dl->PopClipRect();
    };

    if (launcher_) {
      // Nothing is running behind the launcher yet: draw the whole scene.
      look::Backdrop(dl, io.DisplaySize, static_cast<float>(now), scale);
    } else {
      p.Rect(0, 0, io.DisplaySize.x, io.DisplaySize.y, kShade);
    }
    look::Panel(dl, ImVec2(px, py), ImVec2(px + pw, py + ph), scale);
    look::Title(dl, px + pw / 2, py + (launcher_ ? 14 : 12) * scale, scale, launcher_ ? 0.9f : 0.45f);

    // a newer release: the popup takes the input until answered
    const updater::State ust = updater::GetState();
    if (launcher_ && ust == updater::State::kAvailable && !offered_) {
      offered_ = true;
      popup_ = true;
      popup_sel_ = 0;
    }
    if (popup_) {
      if (activate == -1) popup_sel_ = 0;
      if (activate == 2) popup_sel_ = 1;
    }

    const int juice_mask = page_ == Page::MatchJuice ? Settings().match_juice.Get() : 0;
    int home = 0, away = 0;
    const bool has_score = page_ == Page::Cheats && live::ReadMatchScore(home, away);
    if (page_ == Page::LanRecords && now >= next_rank_refresh_) {
      rank_ = LanValue(kLanRank);
      next_rank_refresh_ = now + 1.0;
    }
    float y = py + title_h;
    for (int i = 0; i < static_cast<int>(rows_.size()); i++) {
      const Row row = rows_[i];
      const float rx = px + 22 * scale, rw = pw - 44 * scale, ry = y - 4 * scale;
      if (!popup_ && !editing_ && ImGui::IsMouseHoveringRect(ImVec2(rx, ry), ImVec2(rx + rw, ry + lh))) {
        const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        const bool secondary = ImGui::IsMouseClicked(ImGuiMouseButton_Right);
        if (clicked || secondary || io.MouseDelta.x != 0 || io.MouseDelta.y != 0) {
          if (sel_ != i) { quit_armed_ = false; cheat_confirm_ = false; }
          sel_ = i;
        }
        if (clicked) activate = 1;
        if (secondary) activate = -1;
      }

      ImU32 text_col = row == kStartGame ? look::Game().accent : look::Game().dim;
      if (i == sel_) text_col = look::Selected(dl, ImVec2(rx, ry), ImVec2(rx + rw, ry + lh), scale);
      const char* label = row == kStatField ? campaign::statFields[i].name : row == kJuiceChoice ? campaign::juiceNames[i] : row == kMatchEffect ? juice::effects[i].name : Label(row);
      const bool option = IsOptionRow(row);
      const float label_end = option || row == kQuit ? value_x - 20 * scale : right;
      fit(left, y, label_end - left, label, text_col);
      if (option) {
        std::string value = Value(row);
        if (row == kMatchEffect) value = (juice_mask & (1 << i)) ? "On" : "Off";
        if (row == kWeeklyJuice) {
          const int id = slots_.empty() ? -1 : juice_.value_or(slots_[slot_].weeklyJuice);
          value = campaign::knownJuice(id) ? campaign::juiceNames[id-campaign::firstJuice] : "Choose";
        }
        if (row == kCampaignSlot) value = slots_.empty() ? "Empty" :
            std::to_string(slots_[slot_].index + 1) + "  " + slots_[slot_].team;
        if (row == kFranchiseCheat) value = ratings_ == campaign::Ratings::Franchise ? "On" : "Off";
        if (row == kRosterCheat) value = ratings_ == campaign::Ratings::Roster ? "On" : "Off";
        if (row == kMoneyCheat) value = money_ ? "On" : "Off";
        if (row == kFillGear || row == kBestGear) {
          const bool on = row == kFillGear ? fill_gear_ : best_gear_;
          if (slots_.empty() || !slots_[slot_].gearOffset) value = "Not found";
          else if (on) value = "On";
          else value = "Off (" + std::to_string(slots_[slot_].gearUnlocked) + "/" +
                       std::to_string(campaign::gearCategories * campaign::gearItems) + " unlocked)";
        }
        if (row == kMyScore || row == kTheirScore) {
          value = has_score ? std::to_string(row == kMyScore ? home : away) : "No match";
        }
        if (row == kSaveGrace) {
          if (slots_.empty() || !slots_[slot_].staminaOffset) value = "Unavailable";
          else if (save_grace_) value = *save_grace_ ? "Enable" : "Remove";
          else if (slots_[slot_].gracePinned) value = "Keep (pinned)";
          else value = slots_[slot_].staminaBonus == 10 ? "Keep (+10%)" : "Keep";
        }
        if (row == kRepCheat) value = RepValue();
        if (row == kTeamPro || row == kTeamCon) value = TraitValue(row == kTeamPro);
        if (row == kSeasonStats) value = StatsValue();
        if (row == kStatField) value = StatValue(i);
        if (row == kLanRank) value = rank_;
        else if (row == kLanOverall) value = overall_;
        else if (row >= kLanName && row <= kLanLast) value = LanValue(row);
        std::string v = "< " + value + " >";
        if (const char* rs = RestartSetting(row); rs && RestartPending(rs)) v += "  *";
        ImU32 vc = i == sel_ ? text_col : look::Game().text;
        if (row == kUpdates && i != sel_ && (ust == updater::State::kAvailable || ust == updater::State::kFailed))
          vc = look::Game().accent;
        fit(value_x, y, right - value_x, v.c_str(), vc);
      } else if (row == kQuit && i == sel_ && quit_armed_) {
        fit(value_x, y, right - value_x, "Press again to quit", text_col);
      }
      y += lh;
      if (row == kStartGame) y += lh * 0.3f;  // gap under Start game
    }

    // ---- act
    if (popup_) {
      if (activate == 1) {
        if (popup_sel_ == 0) updater::StartInstall();
        popup_ = false;
        wait_release_ = true;
      } else if (back_pressed_) {
        popup_ = false;
        wait_release_ = true;
      }
      activate = 0;
    }
    if (editing_) activate = 0;  // the name editor has the input (mouse clicks too)
    if (activate != 0) {
      const Row row = rows_[sel_];
      if (row == kCheats && activate == 1) {
        OpenCheats();
      } else if (row == kLanRecords && activate == 1) {
        OpenLanRecords();
      } else if (row == kMatchJuice && activate == 1) {
        page_ = Page::MatchJuice;
        rows_.assign(juice::effects.size(), kMatchEffect);
        rows_.push_back(kCheatBack);
        sel_ = 0;
      } else if (row == kMatchEffect) {
        SetInt("blitz.match_juice",GetInt("blitz.match_juice") ^ (1 << sel_));
        Save();
      } else if (row == kSaveEditor && activate == 1) {
        slots_.clear();
        status_.clear();
        try {
          slots_ = campaign::list(REX_PATHS().user_root.Get());
        } catch (const std::exception& e) { status_ = e.what(); }
        slot_ = 0;
        if (const auto active = resume::Current()) {
          for (size_t i=0;i<slots_.size();++i)
            if (slots_[i].index==active->slot && slots_[i].team==active->team) { slot_=static_cast<int>(i); break; }
        }
        page_ = Page::SaveEditor;
        money_ = cheat_confirm_ = fill_gear_ = best_gear_ = false;
        ratings_ = campaign::Ratings::Off;
        juice_.reset();
        rep_.reset();
        save_grace_.reset();
        pro_.reset();
        con_.reset();
        stats_ = {};
        stat_step_ = 10;
        LoadRepLevels();
        LoadTraitNames();
        rows_ = SaveRows();
        sel_ = 0;
      } else if (page_ != Page::Options) {
        if (row != kCheatApply) { cheat_confirm_ = false; status_.clear(); }
        if (row == kCheatBack && activate == 1) GoBack();
        else if (row == kLanName && activate == 1) StartNameEdit();
        else if (row == kLanBonus) {
          SetInt("blitz.lan_bonus_mode", Wrap(GetInt("blitz.lan_bonus_mode"), activate < 0 ? -1 : 1, 7));
          Save();
        }
        else if (row == kLanRematch && activate == 1) lan::ToggleRematch();
        else if (row == kLanHistory && !history_.empty()) {
          historyIndex_ = Wrap(historyIndex_, activate < 0 ? -1 : 1, history_.size());
        }
        else if (row == kLanOpponent && !opponents_.empty()) {
          const int n = static_cast<int>(opponents_.size());
          opponent_ = (opponent_ + (activate < 0 ? n - 1 : 1)) % n;
        }
        else if (row == kMyScore || row == kTheirScore) {
          int mine = 0, theirs = 0;
          if (!live::ReadMatchScore(mine, theirs)) status_ = "Only during a match.";
          else {
            int& v = row == kMyScore ? mine : theirs;
            v = std::clamp(v + (activate == 1 ? 7 : activate < 0 ? -1 : 1), 0, 99);
            live::WriteMatchScore(mine, theirs);
          }
        }
        else if (row == kEndMatch && activate == 1) {
          live::endMatchRequested.store(true);
          keep_open = false;
        }
        else if (row == kGraceBuff) {
          SetBool("blitz.grace_buff", !GetBool("blitz.grace_buff"));
          Save();
        }
        else if (row == kClash || row == kUnleashed) {
          const char* setting = MeterSetting(row);
          SetInt(setting, Wrap(GetInt(setting), activate < 0 ? -1 : 1, 3));
          Save();
        }
        else if (page_ == Page::SaveEditor && slots_.empty()) status_ = "No saved campaigns.";
        else if (row == kCampaignSlot) {
          slot_ = Wrap(slot_, activate < 0 ? -1 : 1, slots_.size());
          juice_.reset();
          rep_.reset();
          save_grace_.reset();
          pro_.reset();
          con_.reset();
          stats_ = {};
          if (ratings_ == campaign::Ratings::Franchise && slots_[slot_].franchiseRatings.empty())
            ratings_ = campaign::Ratings::Off;
          if (!slots_[slot_].gearOffset) fill_gear_ = best_gear_ = false;
        } else if (row == kWeeklyJuice && activate > 0) {
          const int id = juice_.value_or(slots_[slot_].weeklyJuice);
          rows_.assign(campaign::juiceNames.size(), kJuiceChoice);
          rows_.push_back(kKeepJuice);
          rows_.push_back(kCheatBack);
          sel_ = campaign::knownJuice(id) ? id-campaign::firstJuice : 0;
          page_ = Page::Juice;
        } else if ((row == kJuiceChoice || row == kKeepJuice) && activate == 1) {
          if (row == kKeepJuice) juice_.reset(); else juice_ = campaign::firstJuice + sel_;
          GoBack();
        }
        else if (row == kSaveGrace) {
          if (!slots_[slot_].staminaOffset) status_ = "Campaign stamina reward not found.";
          else {
            int mode = save_grace_ ? (*save_grace_ ? 1 : 2) : 0;
            mode = Wrap(mode, activate < 0 ? -1 : 1, 3);
            save_grace_ = mode ? std::optional<bool>{mode == 1} : std::nullopt;
          }
        }
        else if (row == kTeamPro || row == kTeamCon) {
          const auto& names = row == kTeamPro ? traits_.pros : traits_.cons;
          if (!slots_[slot_].traitOffset) status_ = "Team pro and con were not found in this campaign.";
          else if (names.empty()) status_ = kNoTraitNames;
          else {
            // positions: -1 = keep, 0..n-1 = pro or con id
            auto& pick = row == kTeamPro ? pro_ : con_;
            const int n = static_cast<int>(names.size());
            const int next = Wrap(pick.value_or(-1) + 1, activate < 0 ? -1 : 1, n + 1) - 1;
            if (next < 0) pick.reset(); else pick = next;
          }
        }
        else if (row == kSeasonStats) {
          if (!slots_[slot_].statsOffset) status_ = "Franchise season stats were not found in this campaign.";
          else if (activate > 0) {
            page_ = Page::Stats;
            rows_.assign(campaign::statFields.size(), kStatField);
            rows_.push_back(kCheatBack);
            sel_ = 0;
          }
        }
        else if (row == kStatField) {
          if (activate == 1) stat_step_ = stat_step_ >= 1000 ? 1 : stat_step_ * 10;
          else {
            const int was = slots_[slot_].stats[sel_];
            const int next = std::clamp(stats_[sel_].value_or(was) + (activate < 0 ? -stat_step_ : stat_step_),
                                        0, campaign::statMax);
            if (next == was) stats_[sel_].reset(); else stats_[sel_] = next;
          }
        }
        else if (row == kMoneyCheat) money_ = !money_;
        else if (row == kFillGear || row == kBestGear) {
          if (!slots_[slot_].gearOffset) status_ = "Sponsor gear was not found in this campaign.";
          else if (row == kFillGear) fill_gear_ = !fill_gear_;
          else best_gear_ = !best_gear_;
        }
        else if (row == kRepCheat) {
          if (!slots_[slot_].repOffset) status_ = "Reputation was not found in this campaign.";
          else if (levels_.empty()) status_ = kNoRepLevels;
          else {
            // positions: -1 = keep, 0..n-1 = level index
            const int n = static_cast<int>(levels_.size());
            const int at = rep_ ? *rep_ : -1;
            const int next = Wrap(at + 1, activate < 0 ? -1 : 1, n + 1) - 1;
            if (next < 0) rep_.reset(); else rep_ = next;
          }
        }
        else if (row == kRosterCheat || row == kFranchiseCheat) {
          if (slots_[slot_].ratings.empty()) status_ = "Roster layout is unsupported.";
          else if (row == kFranchiseCheat && slots_[slot_].franchiseRatings.empty())
            status_ = "No Franchise player found in this campaign.";
          else {
            const auto target = row == kFranchiseCheat ? campaign::Ratings::Franchise : campaign::Ratings::Roster;
            ratings_ = ratings_ == target ? campaign::Ratings::Off : target;
          }
        } else if (row == kCheatApply && activate == 1) {
          if (!money_ && ratings_ == campaign::Ratings::Off && !juice_ && !rep_ && !save_grace_ && !fill_gear_ && !best_gear_ && !pro_ && !con_ &&
              std::none_of(stats_.begin(), stats_.end(), [](const auto& v) { return v.has_value(); }))
            status_ = "Choose a cheat first.";
          else if (ratings_ != campaign::Ratings::Off && slots_[slot_].ratings.empty()) status_ = "Roster layout is unsupported.";
          else if (!cheat_confirm_) { cheat_confirm_ = true; status_ = "Unsaved play will be lost. Choose again to reload."; }
          else {
            closing_ = true;
            ui_.PostTask([&ui = ui_, request = campaign::Request{slots_[slot_], money_, ratings_, juice_,
                                         RepRequest(), fill_gear_, best_gear_, save_grace_, pro_, con_, stats_}] {
              ui.ShowOverlay(kMenuOverlayName, false);
              resume::QueueReload(request);
            });
          }
        }
      } else if (row == kUpdates && activate == 1) {
        const updater::State st = updater::GetState();
        if (st == updater::State::kAvailable || (st == updater::State::kFailed && !updater::Latest().empty()))
          updater::StartInstall();
        else if (st != updater::State::kChecking && !updater::Busy())
          updater::StartCheck();
      } else if (IsOptionRow(row)) {
        Change(row, activate > 0 ? 1 : -1);
      } else if (activate == 1) {
        switch (row) {
          case kStartGame:
            if (updater::Busy()) break;  // the update may replace files the game needs
            Save();
            launcher_->store(LauncherChoice::kStart);
            keep_open = false;
            break;
          case kBugReport: {
            std::string error;
            const std::filesystem::path report = MakeBugReport(error);
            status_ = report.empty() ? "Bug report failed: " + error
                                     : "Saved logs/bug_reports/" + report.filename().string() +
                                           ": attach it to your GitHub issue.";
            break;
          }
          case kCloseMenu: keep_open = false; break;
          case kQuit:
            if (updater::GetState() == updater::State::kInstalling) break;  // let it finish
            if (quit_armed_ || launcher_) {
              if (launcher_) launcher_->store(LauncherChoice::kQuit);
              rex::app::RequestShutdown(0);
              keep_open = false;
            } else {
              quit_armed_ = true;
            }
            break;
          default: break;
        }
      }
    }
    // the update is in place: the new version starts, this one goes
    if (launcher_ && keep_open && updater::GetState() == updater::State::kReady) {
      Save();
      launcher_->store(LauncherChoice::kUpdated);
      keep_open = false;
    }

    const char* note = Note(rows_[sel_]);
    if (rows_[sel_] == kMatchEffect) note = juice::effects[sel_].description;
    if (rows_[sel_] == kMatchJuice) note = "Toggle on-field effects for your campaign team.";
    if (rows_[sel_] == kFranchiseCheat) note = "Set all nine ratings to 100 for Franchise alone.";
    if (rows_[sel_] == kRosterCheat) note = "Max all nine ratings for the saved campaign roster.";
    if (rows_[sel_] == kMyScore || rows_[sel_] == kTheirScore)
      note = "During a match: Left/Right change by 1, Enter adds 7. Takes effect at once.";
    if (rows_[sel_] == kEndMatch)
      note = "During a match: clock goes to 0:01 in the 4th quarter and the game ends after the play.";
    if (rows_[sel_] == kGraceBuff)
      note = "Apply the +10% team stamina reward at the start of every campaign match.";
    if (rows_[sel_] == kTeamPro || rows_[sel_] == kTeamCon)
      note = traits_.pros.empty() ? kNoTraitNames : "Change your campaign team's pro or con. Keep leaves it as it is.";
    if (rows_[sel_] == kSeasonStats) note = "Edit your Franchise player's stats for this season.";
    if (rows_[sel_] == kLanRecords) note = "Invite your last opponent to a rematch, browse match history or change LAN settings.";
    if (rows_[sel_] == kLanName)
      note = editing_ ? "Type, Backspace deletes, Enter saves, Esc cancels. Pad: Up/Down letter, Left/Right move, A saves, B cancels."
                      : "Enter to change the name other players and the game show. Empty uses your profile's name.";
    else if (rows_[sel_] == kLanBonus)
      note = "Left/Right: the bonus mode of the next LAN game you host. Players who join play it too.";
    else if (rows_[sel_] == kLanRematch)
      note = "Enter to invite, accept or cancel within 3 minutes. Once ready, host first, then guest searches.";
    else if (rows_[sel_] >= kLanHistory && rows_[sel_] <= kLanMode)
      note = "Browse your last 100 completed ranked matches with Left/Right on Match history. Your score is first.";
    else if (rows_[sel_] >= kLanOverall && rows_[sel_] <= kLanLast)
      note = rows_[sel_] == kLanOpponent ? "Left/Right: everyone you have played on the LAN, most recent first."
           : rows_[sel_] == kLanRank ? "Overall LAN leaderboard (Xbox LIVE > Leaderboards in the game shows it too)."
                                     : "Saved in user/lan-records.txt after every ranked LAN match.";
    std::string stat_note;
    if (rows_[sel_] == kStatField) {
      stat_note = "Left/Right change by " + std::to_string(stat_step_) +
                  ". Enter changes the step. Apply from the save editor.";
      note = stat_note.c_str();
    }
    if (rows_[sel_] == kSaveGrace) note = "Keep the championship stamina perk for this campaign. Takes effect at match setup.";
    if (rows_[sel_] == kClash || rows_[sel_] == kUnleashed)
      note = "Choose your team. Takes effect during play.";
    if (rows_[sel_] == kMoneyCheat) note = "Set this campaign's balance to $16,777,215.";
    if (rows_[sel_] == kRepCheat) note = levels_.empty() ? kNoRepLevels : "Set this campaign's reputation level. The top level fills the bar.";
    if (rows_[sel_] == kFillGear) note = "Unlock every sponsor gear item in all five categories.";
    if (rows_[sel_] == kBestGear) note = "Unlock all sponsor gear and equip the top item in each category.";
    if (rows_[sel_] == kCheatApply) note = "Apply edits and return to your campaign.";
    if (rows_[sel_] == kWeeklyJuice) note = "Choose the juice offered for this campaign week.";
    if (rows_[sel_] == kSaveEditor) note = "Edit campaign money, ratings, reputation, sponsor gear, juice, team pro/con and stats.";
    if (rows_[sel_] == kCheats) note = "Edit campaign saves or choose live match cheats.";
    std::string bottom = !status_.empty() ? status_ : (note ? std::string(note) : std::string());
    if (bottom.empty() && rows_[sel_] == kQuit) bottom = launcher_ ? "Exit without playing." : "Exit the game.";
    if (rows_[sel_] == kStartGame && updater::Busy()) bottom = "Wait for the update to finish.";
    const ImU32 hint = look::Game().hint;
    dl->AddLine(ImVec2(px + 30 * scale, y + lh * 0.15f), ImVec2(px + pw - 30 * scale, y + lh * 0.15f),
                IM_COL32(200, 210, 215, 40), 1.0f);
    float note_scale = 0.78f;
    while (note_scale > 0.5f &&
           p.font->CalcTextSizeA(p.size * note_scale, FLT_MAX, right - left, bottom.c_str()).y > 2 * lh)
      note_scale *= 0.9f;
    dl->PushClipRect(ImVec2(left, y), ImVec2(right, y + 2.5f * lh), true);
    dl->AddText(p.font, p.size * note_scale, ImVec2(left, y + lh * 0.4f),
                status_.empty() ? hint : look::Game().accent, bottom.c_str(), nullptr, right - left);
    dl->PopClipRect();
    const char* close_hint = launcher_ ? kHint : "Hold Start for options.   B / Esc to go back.";
    const std::string ver = std::string("v") + updater::Version();
    const float version_x = right - p.TextWidth(ver.c_str(), 0.75f);
    fit(left, y + lh * 2.6f, version_x - left - 20 * scale, close_hint, hint, 0.75f);
    p.Text(version_x, y + lh * 2.6f, ver.c_str(), hint, 0.75f);
    if (popup_) DrawPopup(dl, io, p, scale);
    ImGui::End();
    if (!keep_open && !launcher_) {
      // The in-game menu is an overlay: close it through the overlay registry, as F1 and
      // the Guide chord do. Returning false here would only drop the dialog, and the
      // registry would never lift the input block it took for WantsExclusiveInput(), so
      // the game would read a neutral pad for the rest of the session (looked like a
      // freeze after B / Esc / "Close menu"; 1.2.7 and earlier).
      closing_ = true;
      ui_.PostTask([&ui = ui_] { ui.ShowOverlay(kMenuOverlayName, false); });
      return true;
    }
    return keep_open;
  }

  // "VERSION x IS OUT": Update now / Later
  void DrawPopup(ImDrawList* dl, ImGuiIO& io, const Painter& p, float scale) {
    dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 160));
    std::string what = updater::Message();
    if (const size_t c = what.find(": "); c != std::string::npos && c < 12) what = what.substr(c + 2);
    const std::string head = "VERSION " + updater::Latest() + " IS OUT";
    const std::string line1 = std::string("You have ") + updater::Version() + (what.empty() ? "." : ".  New: " + what);
    const char* line2 = "Update now downloads it and restarts. Settings, saves and the game stay.";
    const float pw = 920 * scale, wrap = pw - 80 * scale;
    const float line_height = p.font->CalcTextSizeA(p.size * 0.85f, FLT_MAX, wrap, line1.c_str()).y;
    const float body_height = std::min(line_height, 420 * scale);
    const float ph = 240 * scale + body_height;
    const ImVec2 p0((io.DisplaySize.x - pw) / 2, (io.DisplaySize.y - ph) / 2), p1(p0.x + pw, p0.y + ph);
    look::Panel(dl, p0, p1, scale);
    ImFont* heavy = look::Heavy() ? look::Heavy() : ImGui::GetFont();
    const float hs = 44 * scale, cx = (p0.x + p1.x) / 2;
    look::Outlined(dl, heavy, hs,
                   ImVec2(cx - heavy->CalcTextSizeA(hs, FLT_MAX, 0, head.c_str()).x / 2, p0.y + 26 * scale),
                   look::Game().accent, head.c_str(), 2.5f * scale);
    const float top = p0.y + 92 * scale;
    dl->PushClipRect(ImVec2(p0.x, top - 1), ImVec2(p1.x, top + body_height + 1), true);
    dl->AddText(p.font, p.size * 0.85f, ImVec2(cx - std::min(wrap, p.TextWidth(line1.c_str(), 0.85f)) / 2, top),
                look::Game().text, line1.c_str(), nullptr, wrap);
    dl->PopClipRect();
    p.Text(cx - p.TextWidth(line2, 0.85f) / 2, top + body_height + 12 * scale, line2, look::Game().dim, 0.85f);
    const char* labels[2] = {"UPDATE NOW", "LATER"};
    const float bw = 210 * scale, bh = 48 * scale, gap = 40 * scale, by = p1.y - 76 * scale;
    for (int i = 0; i < 2; i++) {
      const ImVec2 a(cx - bw - gap / 2 + i * (bw + gap), by), b(a.x + bw, by + bh);
      if (ImGui::IsMouseHoveringRect(a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) popup_sel_ = i;
      if (RowClicked(a.x, a.y, bw, bh, ImGuiMouseButton_Left)) {
        if (i == 0) updater::StartInstall();
        popup_ = false;
        wait_release_ = true;
      }
      ImU32 col = look::Game().dim;
      if (i == popup_sel_) col = look::Selected(dl, a, b, scale);
      else dl->AddRect(a, b, IM_COL32(200, 210, 215, 70), 0, 0, std::max(1.0f, scale));
      p.Text(a.x + (bw - p.TextWidth(labels[i])) / 2, by + (bh - p.size) / 2, labels[i], col);
    }
  }

 private:
  void Change(Row row, int dir) {
    status_.clear();
    switch (row) {
      case kDisplayMode: SetBool("ui.fullscreen", !GetBool("ui.fullscreen")); break;
      case kRenderRes: {
        const int s = Wrap(ScaleIndex(), dir, kMenuMaxScale) + 1;
        SetInt("gpu.resolution_scale_x", s);
        SetInt("gpu.resolution_scale_y", s);
        break;
      }
      case kFrameRate: Set("blitz.frame_mode", GetText("blitz.frame_mode") == "30" ? "60" : "30"); break;
      case kAntiAlias:
        Set("gpu.xenos.swap_post_effect", kAAValues[Wrap(AAIndex(), dir, kAACount)]);
        break;
      case kUpscaling:
        Set("gpu.xenos.present_effect", kUpscaleValues[Wrap(UpscaleIndex(), dir, kUpscaleCount)]);
        break;
      case kScreenShape:
        Set("blitz.aspect_ratio", kShapeValues[Wrap(ShapeIndex(), dir, kShapeCount)]);
        break;
      case kFiltering:
        SetInt("gpu.anisotropic_override", kAnisoValues[Wrap(AnisoIndex(), dir, kAnisoCount)]);
        break;
      case kAspect:
        SetBool("gpu.xenos.present_letterbox", !GetBool("gpu.xenos.present_letterbox"));
        break;
      case kVolume: {
        int step = static_cast<int>(std::lround(GetF64("apu.gain") * 10.0));
        step = std::clamp(step + dir, 0, 20);  // 0%..200%
        SetF64("apu.gain", step / 10.0);
        break;
      }
      case kMuteUnfocused: SetBool("apu.mute_unfocused", !GetBool("apu.mute_unfocused")); break;
      case kAudioBuffer:
        SetInt("apu.max_queued_frames", kAudioFrames[Wrap(AudioIndex(), dir, kAudioCount)]);
        break;
      case kFpsCounter: {
        const bool on = !GetBool("blitz.show_fps");
        SetBool("blitz.show_fps", on);
        ui_.ShowOverlay("debug", on);
        break;
      }
      case kSmartWait: SetBool("blitz.smart_wait", !GetBool("blitz.smart_wait")); break;
      case kLauncherAtStart: SetBool("blitz.launcher", !GetBool("blitz.launcher")); break;
      case kUpdates: {
        const bool on = !GetBool("blitz.check_updates");
        SetBool("blitz.check_updates", on);
        if (on && updater::GetState() == updater::State::kIdle) updater::StartCheck();
        break;
      }
      case kSkipIntro: SetBool("blitz.skip_intro", !GetBool("blitz.skip_intro")); break;
      case kUnlockAll: SetBool("blitz.unlock_all", !GetBool("blitz.unlock_all")); break;
      default: return;
    }
    if (const char* rs = RestartSetting(row); rs && RestartPending(rs)) {
      status_ = launcher_ ? "Applies when you start the game (it relaunches once)."
                          : "Applies the next time you start the game.";
    }
    Save();
  }

  rex::ui::IUISystem& ui_;
  std::atomic<LauncherChoice>* launcher_;
  enum class Page { Options, Cheats, SaveEditor, Juice, MatchJuice, Stats, LanRecords };
  std::optional<int> juice_;
  std::optional<int> rep_;  // index into levels_; empty = keep
  std::vector<campaign::RepLevel> levels_;
  static constexpr const char* kNoRepLevels =
      "Rep levels are read from the game: view your campaign's rep once, then reopen this menu.";
  void LoadRepLevels() {
    const auto root = REX_PATHS().user_root.Get();
    levels_ = campaign::repLevels();
    try {
      if (levels_.empty()) {
        levels_ = campaign::loadRepLevels(root);
        campaign::setRepLevels(levels_);
      } else if (campaign::loadRepLevels(root).size() != levels_.size()) {
        campaign::saveRepLevels(root, levels_);
      }
    } catch (...) {}
  }
  campaign::TraitNames traits_;
  std::optional<int> pro_, con_;  // empty = keep
  std::array<std::optional<int>, campaign::statFields.size()> stats_{};  // empty = keep
  int stat_step_ = 10;
  std::string StatValue(int i) const {
    if (slots_.empty() || i < 0 || i >= static_cast<int>(stats_.size())) return "";
    const int was = slots_[slot_].stats[i];
    return stats_[i] ? std::to_string(*stats_[i]) + "  (was " + std::to_string(was) + ")" : std::to_string(was);
  }
  std::string StatsValue() const {
    if (slots_.empty() || !slots_[slot_].statsOffset) return "Not found";
    const auto n = std::count_if(stats_.begin(), stats_.end(), [](const auto& v) { return v.has_value(); });
    return n ? std::to_string(n) + " changed" : "Keep";
  }
  static constexpr const char* kNoTraitNames =
      "Pro and con names are read from the game: open your campaign hub once, then reopen this menu.";
  void LoadTraitNames() {
    const auto root = REX_PATHS().user_root.Get();
    traits_ = campaign::traitNames();
    try {
      const auto saved = campaign::loadTraitNames(root);
      if (traits_.pros.empty()) {
        traits_ = saved;
        campaign::setTraitNames(traits_);
      } else if (saved.pros != traits_.pros || saved.cons != traits_.cons) {
        campaign::saveTraitNames(root, traits_);
      }
    } catch (...) {}
  }
  std::string TraitName(bool pro, int id) const {
    const auto& names = pro ? traits_.pros : traits_.cons;
    if (id >= 0 && id < static_cast<int>(names.size())) return names[id];
    if (id == 20) return "None";
    return "#" + std::to_string(id);
  }
  std::string TraitValue(bool pro) const {
    if (slots_.empty() || !slots_[slot_].traitOffset) return "Not found";
    if (const auto& pick = pro ? pro_ : con_) return TraitName(pro, *pick);
    return "Keep (" + TraitName(pro, pro ? slots_[slot_].pro : slots_[slot_].con) + ")";
  }
  std::string RepValue() const {
    if (slots_.empty() || !slots_[slot_].repOffset) return "Not found";
    const int n = static_cast<int>(levels_.size());
    if (rep_) return "Level " + std::to_string(*rep_) + (*rep_ == n - 1 ? " (max)" : "");
    if (levels_.empty()) return "Keep";
    const int now = campaign::repLevelOf(levels_, slots_[slot_].rep);
    return now < 0 ? "Keep (off the scale)" : "Keep (Level " + std::to_string(now) + ")";
  }
  std::optional<float> RepRequest() const {
    if (!rep_ || levels_.empty()) return std::nullopt;
    const auto& l = levels_[*rep_];
    // The top level is written at its upper bound, which the game accepts as a full bar.
    return static_cast<float>(*rep_ + 1 == static_cast<int>(levels_.size()) ? l.max : l.min);
  }
  static const std::vector<Row>& SaveRows() {
    static const std::vector<Row> rows = {kCampaignSlot, kFranchiseCheat, kRosterCheat,
                                          kMoneyCheat, kRepCheat, kFillGear, kBestGear, kWeeklyJuice, kSaveGrace, kTeamPro, kTeamCon, kSeasonStats, kCheatApply, kCheatBack};
    return rows;
  }
  Page page_ = Page::Options;
  void OpenCheats() {
    page_ = Page::Cheats;
    rows_ = {kSaveEditor, kMatchJuice, kClash, kUnleashed, kMyScore, kTheirScore, kEndMatch, kCheatBack};
    sel_ = 0;
    cheat_confirm_ = false;
    status_.clear();
  }
  void OpenLanRecords() {
    page_ = Page::LanRecords;
    opponents_ = lan_records::Opponents(LanXuid());
    opponent_ = 0;
    overall_ = LanValue(kLanOverall);
    next_rank_refresh_ = 0;
    history_ = lan_records::History(LanXuid());
    historyIndex_ = 0;
    rows_ = {kLanRematch, kLanName, kLanBonus, kLanOverall, kLanRank, kLanOpponent, kLanRecord,
             kLanPoints, kLanLast, kLanHistory, kLanResult, kLanMode, kCheatBack};
    sel_ = 0;
    status_.clear();
  }
  std::string LanValue(Row row) const {
    const auto* o = opponents_.empty() ? nullptr : &opponents_[opponent_];
    auto record = [](uint32_t w, uint32_t l, uint32_t t) {
      std::string r = std::to_string(w) + "-" + std::to_string(l);
      return t ? r + "-" + std::to_string(t) : r;
    };
    switch (row) {
      case kLanBonus: {
        std::string v = lan::BonusModeName(static_cast<uint32_t>(GetInt("blitz.lan_bonus_mode")));
        if (v == "none") v = "Off";
        if (const uint32_t now = lan::ActiveBonus()) v += std::string("  (this match: ") + lan::BonusModeName(now) + ")";
        return v;
      }
      case kLanName: {
        if (editing_) {
          std::string v = name_;
          if (cursor_ < v.size()) v = v.substr(0, cursor_) + "[" + v[cursor_] + "]" + v.substr(cursor_ + 1);
          else v += "[ ]";
          return v;
        }
        const std::string set = GetText("blitz.lan_name");
        if (!set.empty()) return set;
        const std::string profile = lan_records::Name(LanXuid());
        return profile.empty() ? "Profile name" : profile + " (profile)";
      }
      case kLanOverall: {
        uint32_t w = 0, l = 0, t = 0;
        for (const auto& x : opponents_) { w += x.wins; l += x.losses; t += x.ties; }
        return opponents_.empty() ? "No ranked LAN matches yet" : record(w, l, t);
      }
      case kLanRank: {
        const auto local = LanXuid();
        const auto board = lan_records::Board(lan_records::kViewOverall);
        for (const auto& e : board)
          if (e.xuid == local)
            return "#" + std::to_string(e.rank) + " of " + std::to_string(board.size()) + "  (rating " +
                   std::to_string(e.rating) + ")";
        return "Unranked";
      }
      case kLanRematch: return lan::RematchLabel();
      case kLanHistory:
      case kLanResult:
      case kLanMode: {
        if (history_.empty()) return row == kLanHistory ? "No completed matches yet" : "-";
        const auto& match = history_[historyIndex_];
        if (row == kLanMode) return match.bonus ? lan::BonusModeName(match.bonus) : "Standard";
        if (row == kLanResult) {
          std::string result = match.result > 0 ? "Win" : match.result < 0 ? "Loss" : "Tie";
          auto name = lan_records::Name(match.opponent);
          if (name.empty()) name = "Player " + std::to_string(match.opponent & 0xFFFF);
          return result + "  " + std::to_string(match.scored) + " - " +
                 std::to_string(match.allowed) + "  vs " + name;
        }
        const std::time_t when = match.when;
        std::tm tm{};
        localtime_s(&tm, &when);
        char date[32];
        std::strftime(date, sizeof date, "%Y-%m-%d  %H:%M", &tm);
        return std::to_string(historyIndex_ + 1) + "/" + std::to_string(history_.size()) + "   " + date;
      }
      case kLanOpponent: {
        if (!o) return "None yet";
        char t[24];
        std::snprintf(t, sizeof t, "Player %04X", unsigned(o->xuid & 0xFFFF));
        return (o->name.empty() ? std::string(t) : o->name) + "  (" + std::to_string(opponent_ + 1) + "/" +
               std::to_string(opponents_.size()) + ")";
      }
      case kLanRecord: return o ? record(o->wins, o->losses, o->ties) : "-";
      case kLanPoints: return o ? std::to_string(o->pointsFor) + " - " + std::to_string(o->pointsAgainst) : "-";
      case kLanLast: {
        if (!o || !o->lastPlayed) return "-";
        const std::time_t when = static_cast<std::time_t>(o->lastPlayed);
        std::tm tm{};
        localtime_s(&tm, &when);
        char t[32];
        std::strftime(t, sizeof t, "%Y-%m-%d %H:%M", &tm);
        return t;
      }
      default: return "";
    }
  }
  std::vector<lan_records::Opponent> opponents_;
  std::string overall_, rank_;
  double next_rank_refresh_ = 0;
  int opponent_ = 0;
  std::vector<lan_records::Match> history_;
  int historyIndex_ = 0;

  // ---- name editor: keyboard typing, or a controller picking letters
  static constexpr size_t kMaxName = 15;
  static constexpr const char* kNameChars =
      " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  bool editing_ = false;
  std::string name_;
  size_t cursor_ = 0;
  std::array<bool, 256> keys_{};
  void StartNameEdit() {
    editing_ = true;
    name_ = GetText("blitz.lan_name");
    if (name_.empty()) name_ = lan_records::Name(LanXuid());
    name_ = name_.substr(0, kMaxName);
    cursor_ = name_.size();
    for (int vk = 0; vk < 256; ++vk) keys_[vk] = KeyDown(vk);  // the key that opened it is already down
    status_.clear();
  }
  void InsertChar(char c) {
    if (name_.size() >= kMaxName) return;
    name_.insert(name_.begin() + static_cast<std::ptrdiff_t>(cursor_), c);
    ++cursor_;
  }
  void EditName(const InputState& in, double now) {
    const bool front = OurWindowInFront();
    auto pressed = [&](int vk) {
      const bool down = front && KeyDown(vk);
      const bool edge = down && !keys_[vk];
      keys_[vk] = down;
      return edge;
    };
    bool save = false, cancel = false;
    const bool shift = front && KeyDown(VK_SHIFT);
    for (int vk = 'A'; vk <= 'Z'; ++vk)
      if (pressed(vk)) InsertChar(static_cast<char>(shift ? vk : vk - 'A' + 'a'));
    for (int vk = '0'; vk <= '9'; ++vk)
      if (pressed(vk)) InsertChar(static_cast<char>(vk));
    for (int vk = VK_NUMPAD0; vk <= VK_NUMPAD9; ++vk)
      if (pressed(vk)) InsertChar(static_cast<char>('0' + vk - VK_NUMPAD0));
    if (pressed(VK_SPACE)) InsertChar(' ');
    if (pressed(VK_OEM_MINUS)) InsertChar(shift ? '_' : '-');
    if (pressed(VK_BACK) && cursor_ > 0) name_.erase(--cursor_, 1);
    if (pressed(VK_DELETE) && cursor_ < name_.size()) name_.erase(cursor_, 1);
    if (pressed(VK_HOME)) cursor_ = 0;
    if (pressed(VK_END)) cursor_ = name_.size();
    if (pressed(VK_RETURN)) save = true;
    if (pressed(VK_ESCAPE)) cancel = true;
    // Controller (and arrow keys). The keyboard's Space/Enter/Esc/Backspace were handled above.
    const bool kb_accept = front && (KeyDown(VK_SPACE) || KeyDown(VK_RETURN));
    const bool kb_back = front && (KeyDown(VK_ESCAPE) || KeyDown(VK_BACK));
    if (accept_.Update(in.accept && !kb_accept, now, false)) save = true;
    if (back_.Update(in.back && !kb_back, now, false)) cancel = true;
    if (left_.Update(in.left, now) && cursor_ > 0) --cursor_;
    if (right_.Update(in.right, now) && cursor_ < name_.size()) ++cursor_;
    const bool up = up_.Update(in.up, now), down = down_.Update(in.down, now);
    if ((up || down) && (cursor_ < name_.size() || name_.size() < kMaxName)) {
      if (cursor_ == name_.size()) name_.push_back(' ');
      const std::string chars = kNameChars;
      const size_t at = chars.find(name_[cursor_]);
      const int n = static_cast<int>(chars.size());
      const int i = at == std::string::npos ? 0 : static_cast<int>(at);
      name_[cursor_] = chars[static_cast<size_t>((i + (up ? 1 : n - 1)) % n)];
    }
    if (cancel) { editing_ = false; wait_release_ = true; return; }
    if (save) {
      const size_t a = name_.find_first_not_of(' ');
      const std::string name = a == std::string::npos ? "" : name_.substr(a, name_.find_last_not_of(' ') - a + 1);
      Set("blitz.lan_name", name);
      Save();
      lan::ApplyName();
      status_ = name.empty() ? "Name cleared: your profile's name is back."
                             : "Saved. Other players see it from your next match.";
      editing_ = false;
      wait_release_ = true;
    }
  }
  void GoBack() {
    if (page_ == Page::LanRecords) {
      page_ = Page::Options;
      rows_ = kInGameRows;
      sel_ = static_cast<int>(std::find(rows_.begin(), rows_.end(), kLanRecords) - rows_.begin());
      status_.clear();
      return;
    }
    if (page_ == Page::Juice || page_ == Page::Stats) {
      const Row from = page_ == Page::Juice ? kWeeklyJuice : kSeasonStats;
      page_ = Page::SaveEditor;
      rows_ = SaveRows();
      sel_ = static_cast<int>(std::find(rows_.begin(),rows_.end(),from)-rows_.begin());
      return;
    }
    if (page_ == Page::MatchJuice) { OpenCheats(); sel_ = 1; return; }
    if (page_ == Page::SaveEditor) { OpenCheats(); return; }
    page_ = Page::Options;
    rows_ = kInGameRows;
    sel_ = 0;
    status_.clear();
  }
  std::vector<Row> rows_;
  std::vector<campaign::Slot> slots_;
  int slot_ = 0;
  campaign::Ratings ratings_ = campaign::Ratings::Off;
  std::optional<bool> save_grace_;
  bool money_ = false, cheat_confirm_ = false, fill_gear_ = false, best_gear_ = false;
  int sel_ = 0;
  bool quit_armed_ = false;
  bool wait_release_ = true;
  bool closing_ = false;  // in-game close posted, waiting for the overlay registry
  bool back_pressed_ = false;
  bool offered_ = false;  // the update popup was shown for the release found
  bool popup_ = false;
  int popup_sel_ = 0;     // 0 Update now, 1 Later
  std::string status_;
  Repeater up_, down_, left_, right_, accept_, back_;
};

// ------------------------------------------------------------------ chord watcher
std::atomic<bool> g_watch_running{false};
std::thread g_watch_thread;

}  // namespace

std::unique_ptr<rex::ui::IDialog> MakeMenu(rex::ui::IUISystem& ui) {
  return std::make_unique<BlitzMenu>(ui, nullptr);
}

std::unique_ptr<rex::ui::IDialog> MakeLauncher(rex::ui::IUISystem& ui,
                                               std::atomic<LauncherChoice>& choice) {
  return std::make_unique<BlitzMenu>(ui, &choice);
}

bool AnyRestartPending() {
  for (const char* name : kRestartSettings) {
    if (RestartPending(name)) return true;
  }
  return RestartPending("gpu.resolution_scale_y");
}

class LanPing final : public rex::ui::DialogBase {
 public:
  bool NeedsContinuousPaint() const override { return false; }
  bool Draw(ImGuiIO& io) override {
    const auto label = lan::PingLabel();
    if (label.empty()) return true;
    const float scale = std::clamp(io.DisplaySize.y / 900.f, .65f, 2.5f);
    const float size = 18 * scale, pad = 8 * scale;
    auto* font = ImGui::GetFont();
    const auto width = font->CalcTextSizeA(size, FLT_MAX, 0, label.c_str()).x;
    const float x = io.DisplaySize.x - width - 4 * pad;
    auto* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled({x, 2 * pad}, {x + width + 2 * pad, 4 * pad + size}, IM_COL32(0,0,0,170), 4 * scale);
    dl->AddText(font, size, {x + pad, 3 * pad}, IM_COL32(245,245,245,255), label.c_str());
    return true;
  }
};

void StartMenuChordWatcher(rex::ui::IUISystem& ui) {
  if (g_watch_running.exchange(true)) return;
  ui.PostTask([&ui] { ui.AddDialog(std::make_unique<LanPing>()); });
  g_watch_thread = std::thread([&ui] {
    bool was_down = false;
    bool start_down = false;
    bool opened = false;
    std::chrono::steady_clock::time_point pressed_at;
    while (g_watch_running.load()) {
      lan::PollPeer();
      const auto buttons = ReadMenuButtons();
      const auto now = std::chrono::steady_clock::now();
      if (buttons.start && !start_down) { pressed_at = now; opened = false; }
      if (buttons.chord && !was_down) {
        opened = true;
        ui.PostTask([&ui] { ui.ToggleOverlay(kMenuOverlayName); });
      }
      else if (buttons.start && !opened && now - pressed_at >= std::chrono::milliseconds(750)) {
        ui.PostTask([&ui] { ui.ShowOverlay(kMenuOverlayName, true); });
        opened = true;
      }
      start_down = buttons.start;
      was_down = buttons.chord;
      std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
  });
}

void StopMenuChordWatcher() {
  if (!g_watch_running.exchange(false)) return;
  if (g_watch_thread.joinable()) g_watch_thread.join();
}

}  // namespace blitz
