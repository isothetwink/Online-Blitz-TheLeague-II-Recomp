// blitz2 (Blitz: The League II) - ReXGlue Recompiled Project

#include "generated/default/blitz2_funcs.h"

#include <rex/ppc/hook.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <time.h>
#endif
#include <immintrin.h>

#include "blitz_settings.h"
#include "blitz_campaign.h"
#include "blitz_juice.h"
#include "blitz_lan_play.h"
#include <memory>
#include "blitz_resume.h"

#include <rex/logging/log_category.h>
#include <rex/kernel/heap.h>
#include <rex/kernel/object/kernel_thread.h>

// ---------------------------------------------------------------------------
// Optional intro skip (blitz.skip_intro).
//
// sub_825A9A48 is CRI Sofdec's mwPlyStartFname(handle, fname) (found by its
// "mwPlyStartFname: handle is invalid" / "fname is NULL" error strings). At boot
// the game plays d:\movies\X_LOGO_W.sfd through it. When that file can't be
// opened the game simply moves on to loading, so the skip renames the request
// in place to a file that doesn't exist (same length). Every other movie
// (injuries, cutscenes, trailers) plays as normal.
// ---------------------------------------------------------------------------
namespace { std::atomic<bool> skip_reload_intro{false}; }

REX_DETOUR(sub_825A9A48, void, (u32 handle, char* fname)) {
  if (fname && (skip_reload_intro.load() || blitz::Settings().skip_intro.Get())) {
    if (char* hit = std::strstr(fname, "X_LOGO_W.")) hit[7] = 'Z';  // X_LOGO_Z.sfd
  }
  original(handle, fname);
}

// ---------------------------------------------------------------------------
// Unlock all extras (blitz.unlock_all).
//
// The player's profile object (12740 bytes, [0x829BA184 + 4 * player]) holds
// 353 item slots of 28 bytes from +8, one per unlockable, reached only through
// sub_8241D510(profile, index). Slot +0 / +4 = 3 / 0 means unlocked (checked
// against the user's save: Beer Chug, Butterfingaz), FFFFFFFF = locked;
// slot +20 -> obj, obj+12 -> reward record, record +244 = type (0 bonus
// modes, 1 movies, 2 concept art, 15 touchdown codes; 6 trophies, 10
// accolades, 11-14 challenges are left alone).
//
// With the setting on, callers that only READ a slot get a copy of it marked
// 3 / 0 (shadow slots in guest system-heap memory). Callers that earn, set or
// buy an item (they call the state setter sub_8241E208 or store into the
// slot) and two unclassified ones keep the real slot, so the save holds only
// what was really earned and switching off puts everything back.
// ---------------------------------------------------------------------------
namespace {
constexpr u32 kUnlockSlots = 353;
// Return addresses (ctx.lr) of the accessor calls that write through the slot
// pointer or aren't classified yet, by enclosing function: sub_822B2F30 ->
// 822B2F4C; 822B3950 -> 822B3984, 822B39A8; 822C7068 -> 822C7D2C; 823E65E8 ->
// 823E679C; 8243D470 -> 8243D83C, 8243D880; unclassified 823E1A08 -> 823E1AA8,
// 8243CFF8 -> 8243D220. Every other one of the 30 call sites only reads.
constexpr u32 kSlotWriterCallers[] = {
    0x822B2F4C, 0x822B3984, 0x822B39A8, 0x822C7D2C, 0x823E679C,
    0x8243D83C, 0x8243D880, 0x823E1AA8, 0x8243D220,
};
std::atomic<u32> g_shadow_slots{0};
std::mutex g_shadow_mutex;

bool UnlockType(u32 type) { return type == 0 || type == 1 || type == 2 || type == 15; }

u32 ShadowSlots() {
  u32 s = g_shadow_slots.load(std::memory_order_acquire);
  if (s) return s;
  std::lock_guard<std::mutex> lock(g_shadow_mutex);
  s = g_shadow_slots.load(std::memory_order_relaxed);
  if (!s) {
    auto* thread = rex::kernel::KernelThread::GetCallingThread();
    if (!thread) return 0;
    s = thread->GetAddressSpace()->SystemHeapAlloc(kUnlockSlots * 28);
    g_shadow_slots.store(s, std::memory_order_release);
  }
  return s;
}

std::mutex g_unlock_log_mutex;
std::unordered_map<u32, u32> g_unlock_callers;
}  // namespace

// The meter update supplies the team index in r28 at these two game-code queries.
REX_HOOK_RAW(sub_8222EE18) {
  if (ctx.r28.u32 < 2) {
    const int team = static_cast<int>(ctx.r28.u32) + 1;
    if ((ctx.lr == 0x82236194 && ctx.r3.u32 == 176 && blitz::Settings().unlimited_clash.Get() == team) ||
        (ctx.lr == 0x822361BC && ctx.r3.u32 == 177 && blitz::Settings().unlimited_unleashed.Get() == team)) {
      ctx.r3.u64 = 1;
      return;
    }
  }
  __imp__sub_8222EE18(ctx, base);
}

REX_HOOK_RAW(sub_8241D510) {
  const u32 index = ctx.r4.u32 & 0xFFFF;
  const u32 caller = static_cast<u32>(ctx.lr);
  __imp__sub_8241D510(ctx, base);
  const u32 slot = ctx.r3.u32;
  if (!slot || !blitz::Settings().unlock_all.Get() || index >= kUnlockSlots) return;
  for (const u32 writer : kSlotWriterCallers)
    if (caller == writer) return;
  if (REX_LOAD_U32(slot) == 3 && REX_LOAD_U32(slot + 4) == 0) return;
  const u32 obj = REX_LOAD_U32(slot + 20);
  if (!obj) return;
  const u32 rec = REX_LOAD_U32(obj + 12);
  if (!rec || !UnlockType(REX_LOAD_U32(rec + 244))) return;
  const u32 shadows = ShadowSlots();
  if (!shadows) return;
  const u32 copy = shadows + index * 28;
  // +0/+4 only ever hold 3/0, so a reader on another thread never sees the
  // real state mid-refresh; the other words follow the real slot.
  REX_STORE_U32(copy, 3);
  REX_STORE_U32(copy + 4, 0);
  for (u32 off = 8; off < 28; off += 4) REX_STORE_U32(copy + off, REX_LOAD_U32(slot + off));
  ctx.r3.u64 = copy;
  {
    std::lock_guard<std::mutex> lock(g_unlock_log_mutex);
    if (g_unlock_callers[caller]++ == 0)
      REXLOG_INFO("blitz: unlock_all answers 'unlocked' to caller {:08X} (slot {})", caller, index);
  }
}

// ---------------------------------------------------------------------------
// No lock-wrapper fix needed.
//
// Blitz 1 hung a second into boot because its recursive-lock unlock cleared
// the owner field after RtlLeaveCriticalSection (fixed there by a hook). Blitz 2
// ships the corrected unlock (lock_enter 0x826F4BB8, lock_leave 0x826F4C20):
// the owner is reset, or the count decremented, before the critical section is
// released.
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Offline user-created content.
//
// sub_82491900 is XAPI's XUserCheckPrivilege(user, privilege, &result) (exact
// match of Blitz 1's sub_82429490). Blitz 1's campaign create-a-team save
// required privilege 247 (XPRIVILEGE_USER_CREATED_CONTENT), which a local,
// non-Live profile never has. Grant only that privilege; communications (252)
// and multiplayer (254) still go through the original.
// ---------------------------------------------------------------------------
namespace {
constexpr u32 kPrivilegeUserCreatedContent = 247;
}

REX_DETOUR(sub_82491900, u32, (u32 user_index, u32 privilege, be_u32* result)) {
  if (privilege == kPrivilegeUserCreatedContent && result) {
    *result = 1;
    return 0;  // ERROR_SUCCESS
  }
  return original(user_index, privilege, result);
}

// ---------------------------------------------------------------------------
// Ultrawide (blitz.aspect_ratio).
//
// The game cameras (sub_82338A10, sub_8228E690, ...) fill a view command
// (vtable 0x82058CA8) with a horizontal size at +164 and a vertical size at
// +168 = horizontal * 0x828834B4, the height / width ratio start-up sets to
// 9/16 (sub_8232DF78), and hand it to sub_822A4EA8, which copies it into the
// render queue. Widening only the horizontal size there gives Hor+: the same
// vertical view, more to the sides (the picture keeps its pixels and is
// presented at the chosen shape). Changing the ratio global instead crops the
// height, and the 2D layout reads it too: its menus and HUD then reach past
// the 16:9 edges, where the game parks unused pieces (a white dash in play,
// a "00" box on the matchup screen). Turning the 16:9 the view setters
// sub_8243A8A8 / sub_8242F210 (view+732) receive into the wider shape does the
// same to the 2D layout, so those are left alone too: the 2D layout stays 16:9
// and is stretched with the picture (tested 2026-11-26).
// ---------------------------------------------------------------------------
namespace {
constexpr u32 kViewCommandVtable = 0x82058CA8;
constexpr u32 kViewHeightOverWidth = 0x828834B4;

bool Widened() { return blitz::AspectRatio() > 16.0 / 9.0 + 0.01; }
}  // namespace

REX_HOOK_RAW(sub_822A4EA8) {
  const u32 command = ctx.r4.u32;
  if (command && Widened() && REX_LOAD_U32(command) == kViewCommandVtable) {
    const f32 ratio = std::bit_cast<f32>(REX_LOAD_U32(kViewHeightOverWidth));
    const f32 horizontal = std::bit_cast<f32>(REX_LOAD_U32(command + 164));
    const f32 vertical = std::bit_cast<f32>(REX_LOAD_U32(command + 168));
    // A camera view: the vertical size was derived from the horizontal one.
    if (ratio > 0.0f && horizontal > 0.0f &&
        std::fabs(vertical - horizontal * ratio) <= 1e-4f * horizontal) {
      const f32 widen = static_cast<f32>(blitz::AspectRatio() * ratio);  // 4/3 for 64:27
      REX_STORE_U32(command + 164, std::bit_cast<u32>(horizontal * widen));
    }
  }
  __imp__sub_822A4EA8(ctx, base);
}

// ---------------------------------------------------------------------------
// Smart wait (blitz.smart_wait, blitz.wait_spin_us, blitz.wait_sleep_us).
//
// Two of the game's waits spin, which is free on the console (its db16cyc
// hint hands the core to the other hardware thread) but keeps a whole host
// core busy, about 2 of the 3.4 cores the game used in the attract demo
// (2026-11-27, laptop slowness reports 159199 / 159384):
//  - the main thread's wait for its jobs, sub_82636DA8, polls a few flags and
//    calls sub_827493B0 (NtYieldExecution) between polls; the host yield
//    returns at once when nothing else is ready to run;
//  - the D3D library's GPU waits (BlockOnFence and others) call sub_824AF628
//    on every pass: 32 db16cyc (nothing on the host), then the fence and hang
//    checks; it returns 1 to keep waiting.
// After spinning wait_spin_us, each further pass sleeps wait_sleep_us on a
// high-resolution timer. The yield wrapper has other callers; only calls
// whose return address is inside sub_82636DA8 back off. Idea from the
// Pirates of the Caribbean: At World's End and Guitar Hero: Warriors of Rock
// ReXGlue recomps (docs/cpu-usage.md, docs/fixes-from-gh5.md), written fresh.
// ---------------------------------------------------------------------------
namespace {
using WaitClock = std::chrono::steady_clock;

constexpr u32 kJobWaitBegin = 0x82636DA8;  // sub_82636DA8
constexpr u32 kJobWaitEnd = 0x82636F18;    // next function, sub_82636F18

// One wait in progress on this thread: polls closer together than this belong
// to the same wait (sleeps are at most 1 ms, the setting's maximum).
constexpr auto kSameWaitGap = std::chrono::microseconds(1500);

struct WaitState {
  u32 site = 0;  // the poll's return address or function
  WaitClock::time_point start{};
  WaitClock::time_point last{};
};
thread_local WaitState t_wait;

#if defined(_WIN32)
// This thread's high-resolution timer, closed when the thread exits.
struct WaitTimer {
  HANDLE handle = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                         TIMER_ALL_ACCESS);
  ~WaitTimer() {
    if (handle) CloseHandle(handle);
  }
};
#endif

void SleepMicroseconds(i32 us) {
#if defined(_WIN32)
  thread_local WaitTimer wait_timer;
  const HANDLE timer = wait_timer.handle;
  if (timer) {
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(us) * 10;  // relative, 100 ns units
    if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
      WaitForSingleObject(timer, INFINITE);
      return;
    }
  }
  Sleep(1);  // no high-resolution timer (Windows before 10 1803)
#else
  timespec ts{0, static_cast<long>(us) * 1000};
  while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
  }  // a signal cut it short: sleep the rest
#endif
}

// Called on each pass of a wait that is not over yet.
void BackOff(u32 site) {
  const auto now = WaitClock::now();
  if (t_wait.site != site || now - t_wait.last > kSameWaitGap) {
    t_wait.site = site;
    t_wait.start = now;
  }
  const auto& settings = blitz::Settings();
  if (now - t_wait.start < std::chrono::microseconds(settings.wait_spin_us.Get())) {
    _mm_pause();
  } else {
    SleepMicroseconds(settings.wait_sleep_us.Get());
  }
  t_wait.last = WaitClock::now();
}
}  // namespace

REX_HOOK_RAW(sub_827493B0) {
  const u32 caller = static_cast<u32>(ctx.lr);
  __imp__sub_827493B0(ctx, base);
  if (caller >= kJobWaitBegin && caller < kJobWaitEnd && blitz::Settings().smart_wait.Get()) {
    BackOff(caller);
  }
}

REX_HOOK_RAW(sub_824AF628) {
  __imp__sub_824AF628(ctx, base);
  if (ctx.r3.u32 == 1 && blitz::Settings().smart_wait.Get()) {
    BackOff(0x824AF628);
  }
}

// ---------------------------------------------------------------------------
// Audio barrier (sound stopping for good). sub_824D9538 is a rendezvous in the
// game's audio library: each audio thread sets its byte (index = its processor
// number, PCR byte 268) in a shared 64-bit word, then spins until the word is
// either all expected bytes (it then clears it) or zero (another thread cleared
// it). On the Xbox each thread owns a hardware thread and is never paused. On a
// PC, a thread paused after the word filled up can miss both states: the
// clearing thread clears, comes round again and sets its byte for the next
// round, and the paused thread then sees neither "full" nor "zero" while the
// other waits for its byte - both spin forever (seen in Blitz: The League 1 on
// 2026-11-27: two audio threads in its copy of this loop, sub_82469588 there).
// The host version keeps the barrier on the host: a mutex-guarded mask of the
// threads that arrived and a round counter. The last arrival clears the mask,
// ends the round and clears the game's word; the others wait for the round to
// change, so a paused thread always gets out of the round it was in. The game's
// word still gets each thread's byte and the final zero.
// ---------------------------------------------------------------------------
namespace {
struct AudioBarrier {
  std::mutex mutex;
  u64 arrived = 0;              // bytes in REX_LOAD_U64 order, guarded by mutex
  std::atomic<u32> round{0};
};

std::mutex barrier_mutex;
std::unordered_map<u32, AudioBarrier> barriers;

AudioBarrier& FindAudioBarrier(u32 word) {
  std::lock_guard lock(barrier_mutex);
  return barriers[word];
}
}  // namespace

REX_HOOK_RAW(sub_824D9538) {
  if (!blitz::Settings().audio_barrier_fix.Get()) {
    __imp__sub_824D9538(ctx, base);
    return;
  }
  const u32 object = ctx.r3.u32;
  const u32 word = ctx.r4.u32;
  if (REX_LOAD_U32(object + 304) == 0) {
    return;
  }
  // One byte per hardware thread (byte k = slot at object + 308 + 4k); byte 0
  // is the top byte of the value REX_LOAD_U64 returns.
  u64 expected = 0;
  for (u32 k = 0; k < 6; ++k) {
    if (REX_LOAD_U32(object + 308 + 4 * k) != 0) {
      expected |= u64{1} << (56 - 8 * k);
    }
  }
  const u8 processor = REX_LOAD_U8(ctx.r13.u32 + 268);
  if (processor >= 8) {
    // Outside the 8-byte word: never seen; leave it to the game's own code.
    __imp__sub_824D9538(ctx, base);
    return;
  }
  AudioBarrier& barrier = FindAudioBarrier(word);
  u32 my_round;
  {
    std::lock_guard lock(barrier.mutex);
    REX_STORE_U8(word + processor, 1);
    barrier.arrived |= u64{1} << (56 - 8 * processor);
    if ((barrier.arrived & expected) == expected) {
      barrier.arrived = 0;
      REX_STORE_U64(word, 0);
      barrier.round.fetch_add(1, std::memory_order_release);
      return;
    }
    my_round = barrier.round.load(std::memory_order_relaxed);
  }
  for (u32 spins = 0; barrier.round.load(std::memory_order_acquire) == my_round; ++spins) {
    if (spins < 2000) {
      _mm_pause();
    } else {
      std::this_thread::yield();
    }
  }
}

// ---------------------------------------------------------------------------
// Frame rate: 60 (the game's own) or 30 mode (blitz.frame_mode).
//
// The game's speed is one fixed game step per main-loop pass, and each pass
// also runs the frame task sub_82331858, which renders and presents (the
// present waits for the 60 Hz vblank). Below 60 fps the game runs in slow
// motion. The frame task has the console's own frame skip, but a graphics
// flag ([[[0x82985B38]+8]+12], 1 from boot) bypasses it, and even forced on it
// only reaches 3 game steps per 2 presents (its 2-frame window counts the
// skipped, nearly free frame; Blitz 1 logs 2026-11-27; Blitz 2 has the
// same frame task and flag).
//
// 30 mode: the frame task renders on every other pass and skips the render on
// the passes between, so each drawn frame carries two game steps. A skipped
// pass waits until two guest vblanks have passed since the last one, so a
// fast GPU still runs 60 steps a second and not 120. Loading screens (game
// mode 17/18), the frame task's second early check and scenes the game itself
// locks to 30 fps keep the game's own path, which renders every pass, as the
// game does there. The cutscenes (players running on, cheerleaders, coaches,
// celebrations) present with a swap interval of 2: the graphics library's swap
// callback gets the interval with each swap, and 30 mode reads the last one,
// or those scenes would get a second game step and run at double speed.
//
// blitz.frame_diag (off, not saved): once a second, log frame-task passes,
// renders skipped, game steps (sub_82333680), presents (sub_824B33A0), the
// game mode and the early-check state.
// ---------------------------------------------------------------------------
namespace {
constexpr u32 kGameMode = 0x828834C0;

struct VblankClock {
  std::atomic<u64> count{0};
  std::mutex mutex;
  std::condition_variable cv;
};
VblankClock g_vblank;

struct FramePacer {  // main thread only
  bool active = false;      // in 30-mode pairs (false: 60 mode or the game's own path)
  bool render_next = true;
  u64 mark = 0;             // vblank count the next skipped pass waits two vblanks from
};
FramePacer g_pacer;

// Set while 30 mode draws a frame that carries two game steps (see the frame
// timer hook below).
bool g_pair_render = false;

// The scene update ran during this pass's game step (set by its hook, read and
// cleared by the frame task; same thread, the step runs first). In the game's
// loading modes 17/18, 30 mode leaves the frame task to the game until the
// scene update has run two passes in a row (the kickoff run-on starts while the
// mode still says loading), then keeps 30 mode until the mode changes.
bool g_scene_this_pass = false;
int g_scene_passes = 0;
bool g_loading_scene = false;

// The game's last present interval in vblanks (1 = 60 fps, 2 = locked 30).
std::atomic<u32> g_present_interval{0};  // 0 until the first swap

// A skipped pass: wait until two vblanks have passed since the last one.
void WaitSecondVblank() {
  const u64 target = g_pacer.mark + 2;
  if (g_vblank.count.load() < target) {
    std::unique_lock lock(g_vblank.mutex);
    // Bounded: vblanks always run, but never hang the game if they stop.
    g_vblank.cv.wait_for(lock, std::chrono::milliseconds(50),
                         [&] { return g_vblank.count.load() >= target; });
  }
  // A late pass starts a new grid here; missed vblanks are not made up.
  g_pacer.mark = g_vblank.count.load();
}

bool EarlyCheckB(u8* base) {
  if (u32 p = REX_LOAD_U32(0x82985B5C)) {
    if (u32 q = REX_LOAD_U32(p + 240)) return REX_LOAD_U8(q + 347) != 0;
  }
  return false;
}

bool EarlyCheckA(u8* base) {
  if (u32 a = REX_LOAD_U32(0x82985B38)) {
    if (u32 b = REX_LOAD_U32(a + 8)) return REX_LOAD_U32(b + 12) != 0;
  }
  return false;
}

struct FrameDiag {
  std::atomic<u32> frames{0}, early_a{0}, early_b{0}, locked30{0}, skipped{0}, renders{0}, steps{0},
      presents{0}, scene_updates{0}, halved{0};
  std::chrono::steady_clock::time_point last{};
  bool started = false;
};
FrameDiag g_frame_diag;

void FrameDiagTick(u8* base) {
  auto& d = g_frame_diag;
  const auto now = std::chrono::steady_clock::now();
  if (!d.started) {
    d.started = true;
    d.last = now;
    return;
  }
  if (now - d.last < std::chrono::seconds(1)) return;
  const double secs = std::chrono::duration<double>(now - d.last).count();
  REXLOG_INFO(
      "frame diag: {:.2f}s mode{} frames {} skipped {} renders {} steps {} presents {} | early a {} "
      "b {} | game mode {} vblanks {} | interval {} locked30 passes {} | scene updates {} halved {}",
      secs, blitz::FrameMode30() ? 30 : 60, d.frames.exchange(0), d.skipped.exchange(0),
      d.renders.exchange(0), d.steps.exchange(0), d.presents.exchange(0), d.early_a.exchange(0),
      d.early_b.exchange(0), u32{REX_LOAD_U32(kGameMode)}, g_vblank.count.load(),
      g_present_interval.load(), d.locked30.exchange(0), d.scene_updates.exchange(0),
      d.halved.exchange(0));
  d.last = now;
}
}  // namespace

// ---------------------------------------------------------------------------
// Scene time step in 30 mode. The game's frame timer (sub_824453D8, timer object
// [0x82985B28]) runs once per drawn frame from the render path: it stores the
// seconds since its previous call as a double at +200, plus the frame rate and
// a 64-frame frame-rate ring. The in-engine scenes (players running on, huddles,
// cheerleaders, coaches, celebrations) read that time step on every game step
// (sub_823A1F98). In 30 mode a drawn frame carries two game steps, so both read
// the whole frame's time and the scenes ran at double speed (found in Blitz 1,
// 2026-11-28; Blitz 2 has the same timer). When 30 mode draws such a frame, the
// time step is halved after the timer runs, so the two steps together add up to
// real time. It stays halved until the next drawn frame's timer call overwrites
// it; the frame rate and the ring (read by the render side) are left as measured.
// ---------------------------------------------------------------------------
constexpr u32 kFrameTimerPtr = 0x82985B28;

REX_HOOK_RAW(sub_824453D8) {
  const u32 timer = ctx.r3.u32;
  __imp__sub_824453D8(ctx, base);
  if (g_pair_render && timer != 0 && timer == REX_LOAD_U32(kFrameTimerPtr)) {
    const f64 step = std::bit_cast<f64>(u64{REX_LOAD_U64(timer + 200)});
    REX_STORE_U64(timer + 200, std::bit_cast<u64>(step * 0.5));
    if (blitz::Settings().frame_diag.Get()) g_frame_diag.halved++;
  }
}

// The scene update that reads the frame time step.
REX_HOOK_RAW(sub_823A1F98) {
  g_scene_this_pass = true;
  if (blitz::Settings().frame_diag.Get()) g_frame_diag.scene_updates++;
  __imp__sub_823A1F98(ctx, base);
}

// The graphics library's swap callback: the present interval of each swap is in
// the argument's bits 8-11.
REX_HOOK_RAW(sub_824B2D00) {
  g_present_interval.store((ctx.r3.u32 >> 8) & 0xF, std::memory_order_relaxed);
  __imp__sub_824B2D00(ctx, base);
}

// The game's graphics interrupt callback (registered with
// VdSetGraphicsInterruptCallback): r3 = source, 0 = vblank.
REX_HOOK_RAW(sub_824A8FD0) {
  if (ctx.r3.u32 == 0) {
    {
      std::lock_guard lock(g_vblank.mutex);
      g_vblank.count.fetch_add(1);
    }
    g_vblank.cv.notify_all();
  }
  __imp__sub_824A8FD0(ctx, base);
}

REX_HOOK_RAW(sub_82331858) {
  const bool mode30 = blitz::FrameMode30();
  const bool diag = blitz::Settings().frame_diag.Get();
  if (!mode30 && !diag) {
    g_pacer.active = false;
    g_scene_this_pass = false;
    g_scene_passes = 0;
    g_loading_scene = false;
    __imp__sub_82331858(ctx, base);
    return;
  }
  auto& d = g_frame_diag;
  const u32 renders_before = d.renders.load();
  if (diag) {
    if (EarlyCheckA(base)) d.early_a++;
    if (EarlyCheckB(base)) d.early_b++;
  }
  const u32 mode = REX_LOAD_U32(kGameMode);
  const bool scene_ran = g_scene_this_pass;
  g_scene_this_pass = false;
  if (mode == 17 || mode == 18) {
    g_scene_passes = scene_ran ? std::min(g_scene_passes + 1, 2) : 0;
    if (g_scene_passes >= 2) g_loading_scene = true;
  } else {
    g_scene_passes = 0;
    g_loading_scene = false;
  }
  const bool loading = (mode == 17 || mode == 18) && !g_loading_scene;
  const bool game_locked30 = g_present_interval.load(std::memory_order_relaxed) >= 2;
  if (diag && game_locked30) d.locked30++;
  if (!mode30) {
    g_pacer.active = false;
    __imp__sub_82331858(ctx, base);
  } else if (loading || game_locked30 || EarlyCheckB(base)) {
    // The game's own path (renders every pass here); pairs start again after.
    __imp__sub_82331858(ctx, base);
    g_pacer.active = false;
  } else if (!g_pacer.active || g_pacer.render_next) {
    // Entering 30 mode (start, a switch from 60, after a loading screen): anchor the
    // pacing at this render, so the first skipped pass also waits two vblanks.
    if (!g_pacer.active) {
      g_pacer.active = true;
      g_pacer.mark = g_vblank.count.load();
    }
    g_pair_render = true;
    sub_823310C0(ctx, base);  // the frame task's render call
    g_pair_render = false;
    g_pacer.render_next = false;
  } else {
    WaitSecondVblank();
    g_pacer.render_next = true;
  }
  if (diag) {
    d.frames++;
    if (d.renders.load() == renders_before) d.skipped++;
    FrameDiagTick(base);
  }
}

REX_HOOK_RAW(sub_823310C0) {
  if (blitz::Settings().frame_diag.Get()) g_frame_diag.renders++;
  __imp__sub_823310C0(ctx, base);
}

REX_HOOK_RAW(sub_82333680) {
  if (blitz::Settings().frame_diag.Get()) g_frame_diag.steps++;
  __imp__sub_82333680(ctx, base);
}

// ---------------------------------------------------------------------------
// Reputation levels for the save editor. sub_822BA298 maps the campaign's rep
// value to its level row: it asks the database manager at 0x82985898 for
// "campaigndb" (vtable +28), takes table 38 (+12), then the row array (+24)
// and row count (+40). Rows are 44 bytes with the level's u16 min rep at +34
// and u16 max at +36. The first time it runs, the same calls are made here and
// the bounds are copied out; the registers are restored before the original.
// ---------------------------------------------------------------------------
namespace { std::atomic<bool> g_rep_levels_read{false}; }

// ---------------------------------------------------------------------------
// Sponsor gear. sub_822B0BD0(gear, category, level) is the sponsor reward: it
// sets the item's unlock bit (gear +144, bit 5*category+level) when it is clear
// and then always equips that level (tail call to sub_822B07D0). The game never
// rewards an item twice, but after the save editor's "Fill sponsor slots" or
// "Max sponsor rewards" every bit is already set, and the reward would put the
// lower level back on. When the bit is already set there is nothing new to
// give, so the equipped item stays as it is.
// ---------------------------------------------------------------------------
REX_HOOK_RAW(sub_822B0BD0) {
  const u32 gear = ctx.r3.u32;
  const i32 category = static_cast<i32>(ctx.r4.u32), level = static_cast<i32>(ctx.r5.u32);
  if (gear && category >= 0 && category < 5 && level >= 0 && level < 7) {
    const u32 bit = 5u * static_cast<u32>(category) + static_cast<u32>(level);
    if (bit < 32 && (REX_LOAD_U32(gear + 144) >> bit) & 1u) {
      REXLOG_INFO("blitz: sponsor reward {}/{} already unlocked, equipped gear kept", category, level);
      return;
    }
  }
  __imp__sub_822B0BD0(ctx, base);
}

// Event 14017 in sub_82426CB8 reads the match clock ([[0x82985CE0] + 280])
// when game state 154 is 8, without checking that a match exists. After a
// sponsor reward on a save whose gear the editor had filled it ran with no
// match and crashed (guest read of 0x118). With no match there is no clock to
// read, so the event does nothing (the handler's own return value is 0).
REX_HOOK_RAW(sub_82426CB8) {
  const u32 event = ctx.r5.u32;
  if (event && REX_LOAD_U32(event + 12) == 14017 && !REX_LOAD_U32(0x82985CE0)) {
    REXLOG_INFO("blitz: skipped event 14017 with no match (would have crashed)");
    ctx.r3.u64 = 0;
    return;
  }
  __imp__sub_82426CB8(ctx, base);
}

REX_HOOK_RAW(sub_822BA298) {
  if (!g_rep_levels_read.exchange(true)) {
    const PPCContext saved = ctx;
    std::vector<blitz::campaign::RepLevel> levels;
    blitz::campaign::TraitNames traits;
    auto call = [&](u32 object, u32 slot) {
      ctx.r3.u64 = object;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(object) + slot));
      return ctx.r3.u32;
    };
    if (const u32 manager = REX_LOAD_U32(0x82985898)) {
      ctx.r4.u64 = 0x8207D658;  // "campaigndb"
      if (const u32 db = call(manager, 28)) {
        ctx.r4.u64 = 38;
        if (const u32 table = call(db, 12)) {
          const u32 rows = call(table, 24);
          const int count = static_cast<i16>(call(table, 40) & 0xFFFF);
          for (int i = 0; rows && i < count && i < 200; ++i) {
            const u32 row = rows + 44 * i;
            levels.push_back({REX_LOAD_U16(row + 34), REX_LOAD_U16(row + 36)});
          }
        }
      }
      // Team pros (table 2, 100-byte rows) and cons (table 3, 96-byte rows) of
      // "playerdb" (sub_822D7220 / sub_822D72F8): name at +1.
      ctx.r4.u64 = 0x82085258;  // "playerdb"
      if (const u32 db = call(manager, 28)) {
        for (auto [id, stride] : {std::pair{2u, 100u}, std::pair{3u, 96u}}) {
          ctx.r4.u64 = id;
          const u32 table = call(db, 12);
          if (!table) continue;
          const u32 rows = call(table, 24);
          const int count = static_cast<i16>(call(table, 40) & 0xFFFF);
          auto& out = id == 2 ? traits.pros : traits.cons;
          for (int i = 0; rows && i < count && i < 64; ++i) {
            std::string name;
            for (u32 k = 0; k < 29; ++k) {
              const u8 c = REX_LOAD_U8(rows + stride * i + 1 + k);
              if (!c) break;
              name += (c >= 32 && c < 127) ? char(c) : '?';
            }
            out.push_back(name.empty() ? "#" + std::to_string(i) : name);
          }
        }
      }
    }
    ctx = saved;
    std::string text;
    for (const auto& l : levels) text += std::to_string(l.min) + "-" + std::to_string(l.max) + " ";
    REXLOG_INFO("blitz: {} reputation levels: {}", levels.size(), text);
    blitz::campaign::setRepLevels(std::move(levels));
    REXLOG_INFO("blitz: {} team pros and {} team cons", traits.pros.size(), traits.cons.size());
    blitz::campaign::setTraitNames(std::move(traits));
  }
  __imp__sub_822BA298(ctx, base);
}

// ---------------------------------------------------------------------------
// End match cheat. sub_8224ED88(clock) runs once per second of game time and
// counts the clock down. Clock object = [[0x82985CE0] + 280]: +26 quarter
// (5 = overtime), +28 minutes, +30 seconds, +32 total seconds. When the quarter
// is 4 or later and the clock reaches 0:00 with the score not tied, it posts
// the game's own end-of-game event (91). On request this sets 4th quarter 0:01
// first, as the game's own debug start does (Q4 0:02, sub_82343CC8); a tie
// goes to overtime as normal.
// ---------------------------------------------------------------------------
// Event 91 is emitted by the title after regulation or overtime is decided.
REX_HOOK_RAW(sub_823659F8) {
  if ((ctx.lr == 0x8224F02C || ctx.lr == 0x8236D294) && ctx.r4.u32 &&
      REX_LOAD_U32(ctx.r4.u32) == 91 && REX_LOAD_U32(ctx.r4.u32 + 4) >= 4)
    blitz::lan::FinalWhistle();
  __imp__sub_823659F8(ctx, base);
}

REX_HOOK_RAW(sub_8224ED88) {
  if (blitz::live::endMatchRequested.exchange(false)) {
    const u32 clock = ctx.r3.u32;
    if (REX_LOAD_U8(clock + 26) < 4) REX_STORE_U8(clock + 26, 4);
    REX_STORE_U16(clock + 28, 0);
    REX_STORE_U16(clock + 30, 1);
    REX_STORE_U16(clock + 32, 1);
    REXLOG_INFO("blitz: end match cheat set the clock to quarter {} 0:01", static_cast<unsigned>(REX_LOAD_U8(clock + 26)));
  }
  __imp__sub_8224ED88(ctx, base);
}

// ---------------------------------------------------------------------------
// Match score cheat. Game = [0x82985CE0], clock object = [game + 280]. The
// score bytes are clock +12 (the team at clock +96) and +13 (the other team):
// sub_8231C830(team, points) adds points that way and sub_8224D908 reads them.
// The local player's team is [game + 316] (the HUD picks its own panel by it).
// ---------------------------------------------------------------------------
namespace {
std::atomic<u8*> g_guest_base{nullptr};
struct ScoreBytes { u32 mine = 0, theirs = 0; };
bool FindScoreBytes(u8* base, ScoreBytes& out) {
  if (!base) return false;
  const u32 game = REX_LOAD_U32(0x82985CE0);
  if (!game) return false;
  const u32 clock = REX_LOAD_U32(game + 280);
  if (!clock) return false;
  const u8 quarter = REX_LOAD_U8(clock + 26);
  if (quarter < 1 || quarter > 5) return false;
  // +12 is the home team, +13 the away team (confirmed in play: these rows
  // follow home/away, not the player's side).
  out = {clock + 12u, clock + 13u};
  return true;
}
}  // namespace

namespace blitz::live {
bool ReadMatchScore(int& mine, int& theirs) {
  u8* base = g_guest_base.load();
  ScoreBytes s;
  if (!FindScoreBytes(base, s)) return false;
  mine = REX_LOAD_U8(s.mine);
  theirs = REX_LOAD_U8(s.theirs);
  return true;
}
bool WriteMatchScore(int mine, int theirs) {
  u8* base = g_guest_base.load();
  ScoreBytes s;
  if (!FindScoreBytes(base, s)) return false;
  REX_STORE_U8(s.mine, static_cast<u8>(std::clamp(mine, 0, 255)));
  REX_STORE_U8(s.theirs, static_cast<u8>(std::clamp(theirs, 0, 255)));
  REXLOG_INFO("blitz: score cheat set the score to {} - {}", mine, theirs);
  return true;
}
}  // namespace blitz::live

// ---------------------------------------------------------------------------
// Capture exactly the custom roster selected by campaign match setup, including
// backups. The game rebuilds the two teams before setting up a new matchup.
namespace {
using JuiceRoster = std::array<u32,44>;

// The selected juices are given to the campaign team the way a bought juice is:
// a real juice modifier (type 18, vtable 0x8207B3C8) on each player. The game's
// own modifier code then does everything a bought juice does, both the stat
// changes (slot 4, sub_822AFE10) and the play events such as BF-56's Clash icons
// (slot 10, sub_822B0020). At campaign match setup (the sub_821DDD38 call at
// 823E0474, where the Grace perk is also attached) each player gets one per
// selected juice he doesn't already have:
//   manager = sub_821D85F8(); juice = sub_821D9160(manager, 18) (sub_821D8868
//   gives it the one-match duration (1, 4) that the match perks use, so it
//   expires after the match); juice+36 = drug id (its drug-table row);
//   juice+20 = player (slot 9, sub_822AFB80, sets the same field);
//   sub_821E0C10(player, juice) attaches it; sub_821DE9A8(player, 1) rebuilds
//   the player's stats.
// +26 stays -1, so the juice is not tied to a campaign shop slot.
u32 GuestCall(PPCContext& ctx, u8* base, u32 function, u32 r3, u32 r4) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = r3;
  ctx.r4.u64 = r4;
  REX_CALL_INDIRECT_FUNC(function);
  const u32 result = ctx.r3.u32;
  ctx = saved;
  return result;
}

int AttachMatchJuice(PPCContext& ctx, u8* base, const JuiceRoster& roster, u32 mask) {
  const u32 manager = GuestCall(ctx, base, 0x821D85F8, 0, 0);
  if (!manager) return 0;
  int added = 0;
  for (const u32 player : roster) {
    if (!player || REX_LOAD_U8(player + 101)) continue;  // the Grace loop skips these too
    std::array<bool, 32> has{};
    const u32 first = REX_LOAD_U32(player + 36), end = REX_LOAD_U32(player + 40);
    if (end < first || end - first > 4096) continue;
    for (u32 p = first; p < end; p += 4) {
      const u32 mod = REX_LOAD_U32(p);
      if (!mod || REX_LOAD_U32(mod) != 0x8207B3C8) continue;
      const u32 drug = REX_LOAD_U32(mod + 36);
      if (drug < has.size()) has[drug] = true;
    }
    bool changed = false;
    for (size_t i = 0; i < blitz::juice::effects.size(); ++i) {
      const auto drug = static_cast<u32>(blitz::juice::effects[i].drug);
      if (!(mask & (1u << i)) || drug >= has.size() || has[drug]) continue;
      const u32 juice = GuestCall(ctx, base, 0x821D9160, manager, 18);
      if (!juice || REX_LOAD_U32(juice) != 0x8207B3C8) continue;
      REX_STORE_U32(juice + 36, drug);
      REX_STORE_U32(juice + 20, player);
      GuestCall(ctx, base, 0x821E0C10, player, juice);
      has[drug] = true;
      changed = true;
      ++added;
    }
    if (changed) GuestCall(ctx, base, 0x821DE9A8, player, 1);
  }
  return added;
}
}  // namespace

// A player normally carries one juice, and the play-event juices are checked by
// taking the first type-18 modifier (sub_821DEFA0(player, 18)) and testing its
// drug row's attributes: BF-56 (attribute 14, Clash icons for long gains) in
// sub_82206520, Lastix (attribute 12, stamina on a Clash) in sub_822F7220. With
// several match juices on a player, those two checks get the juice that has the
// attribute they look for. Every other caller gets the game's own answer.
REX_HOOK_RAW(sub_821DEFA0) {
  const u32 lr = ctx.lr, player = ctx.r3.u32, type = ctx.r4.u32;
  __imp__sub_821DEFA0(ctx, base);
  const int want = lr == 0x822067E4 ? 14 : lr == 0x822F7290 ? 12 : -1;
  if (type != 18 || want < 0 || !player) return;
  const u32 drugs = REX_LOAD_U32(0x82980AB0);
  const u32 rows = drugs ? REX_LOAD_U32(drugs + 8) : 0;
  if (!rows) return;
  const u32 first = REX_LOAD_U32(player + 36), end = REX_LOAD_U32(player + 40);
  if (end < first || end - first > 4096) return;
  for (u32 p = first; p < end; p += 4) {
    const u32 mod = REX_LOAD_U32(p);
    if (!mod || REX_LOAD_U32(mod) != 0x8207B3C8) continue;
    const u32 drug = REX_LOAD_U32(mod + 36);
    if (!drug || drug >= 32) continue;
    const u32 row = rows + 48 * drug;
    if (REX_LOAD_U8(row + 33) == want || REX_LOAD_U8(row + 34) == want) {
      ctx.r3.u64 = mod;
      return;
    }
  }
}

REX_HOOK_RAW(sub_821DDD38) {
  const bool campaignTeam = ctx.lr==0x823E0474;
  __imp__sub_821DDD38(ctx,base);
  if (!campaignTeam || !ctx.r3.u32) return;
  const u32 mask = static_cast<u32>(blitz::Settings().match_juice.Get());
  if (!mask) return;
  const u32 team=ctx.r3.u32;
  const u32 players=REX_LOAD_U32(team+8), order=REX_LOAD_U32(team+232);
  if (!players || !order) return;
  JuiceRoster roster{};
  for (u32 i=0;i<roster.size();++i)
    roster[i]=players+104*REX_LOAD_U32(order+4*i);
  // Diagnostic, once a session: the game's drug table, so each juice's real
  // attributes (mapped to stats by sub_822B1540) and amounts are in the log.
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) {
    const u32 drugs = REX_LOAD_U32(0x82980AB0);
    const u32 rows = drugs ? REX_LOAD_U32(drugs + 8) : 0;
    for (u32 d = 0; rows && d < 20; ++d) {
      const u32 row = rows + 48 * d;
      std::string name;
      for (u32 k = 0; k < 24; ++k) {
        const u8 c = REX_LOAD_U8(row + 8 + k);
        if (!c) break;
        name += (c >= 32 && c < 127) ? char(c) : '?';
      }
      const int a = static_cast<i8>(REX_LOAD_U8(row + 33)), b = static_cast<i8>(REX_LOAD_U8(row + 34));
      const int sa = a == 9 ? -1 : static_cast<i32>(GuestCall(ctx, base, 0x822B1540, static_cast<u32>(a), 0));
      const int sb = b == 9 ? -1 : static_cast<i32>(GuestCall(ctx, base, 0x822B1540, static_cast<u32>(b), 0));
      std::string raw;
      for (u32 k = 0; k < 48; ++k) {
        char hex[4];
        std::snprintf(hex, sizeof hex, "%02x", static_cast<unsigned>(REX_LOAD_U8(row + k)));
        raw += hex;
      }
      REXLOG_INFO("blitz: drug {} '{}' attr {}->stat {} x {} | attr {}->stat {} x {} | {}", d, name, a, sa,
                  std::bit_cast<f32>(REX_LOAD_U32(row + 36)), b, sb,
                  std::bit_cast<f32>(REX_LOAD_U32(row + 40)), raw);
    }
  }
  const int added = AttachMatchJuice(ctx, base, roster, mask);
  REXLOG_INFO("blitz: match juice gave {} juices to the campaign team (selected effects mask {:#x})",
              added, mask);
}

// The campaign match initializer reads BlackBook +5 at 823E048C and passes
// that signed value to the native team stamina modifier. Grace's final reward
// (BlackBook reward 5) writes 10 there. Other callers read the real record.
REX_HOOK_RAW(sub_822A5B78) {
  __imp__sub_822A5B78(ctx, base);
  if (ctx.lr != 0x823E048C || REX_LOAD_U8(ctx.r3.u32 + 5) == 10) return;
  if (!blitz::resume::GracePinnedForActiveSlot(base)) return;
  // This caller reads only byte 5 before initializing its own scratch object
  // at frame +104. Keep the championship reward and the selected partner intact.
  const u32 scratch = ctx.r31.u32 + 104;
  REX_STORE_U8(scratch + 5, 10);
  ctx.r3.u64 = scratch;
}
REX_HOOK_RAW(sub_824B33A0) {
  if (!g_guest_base.load(std::memory_order_relaxed)) g_guest_base.store(base);

  if (blitz::Settings().frame_diag.Get()) g_frame_diag.presents++;
  __imp__sub_824B33A0(ctx, base);
}

namespace blitz {
void ResetHooksAfterCampaignUnload() {
  g_shadow_slots.store(0);
  std::lock_guard lock(barrier_mutex);
  barriers.clear();
  g_pacer = {};
  g_pair_render = g_scene_this_pass = g_loading_scene = false;
  g_scene_passes = 0;
  g_present_interval.store(0);
  skip_reload_intro.store(true);
  blitz::live::endMatchRequested.store(false);


}
}
