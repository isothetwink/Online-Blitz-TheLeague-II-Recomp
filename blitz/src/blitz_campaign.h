#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace blitz::live {
// "End match" cheat: the menu sets this, and the next tick of the match clock
// (sub_8224ED88 hook) puts the game in the 4th quarter at 0:01, so the clock
// runs out after the current play and the game ends the match itself.
inline std::atomic<bool> endMatchRequested{false};
// Live match score (defined in blitz_hooks.cpp). "mine" is the home team, "theirs" the
// away team. Both return false outside a match.
bool ReadMatchScore(int& mine, int& theirs);
bool WriteMatchScore(int mine, int theirs);
}

namespace blitz::campaign {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
struct Slot {
  fs::path file;
  unsigned index;
  std::string team;
  size_t cash, mirror, weeklyJuiceOffset;
  int weeklyJuice;
  uint32_t balance;
  std::vector<size_t> ratings;
  size_t players;
  std::vector<size_t> franchiseRatings;
  size_t repOffset = 0;  // 0: the Reputation block was not found
  float rep = 0;
  size_t gearOffset = 0;  // 0: the Equipment (sponsor gear) block was not found
  int gearUnlocked = 0;   // gear items unlocked, out of gearCategories*gearItems
  size_t staminaOffset = 0;
  int staminaBonus = 0;
  bool gracePinned = false;
  size_t traitOffset = 0;  // 0: the team record (pro and con) was not found
  int pro = -1, con = -1;
  size_t statsOffset = 0;  // 0: the Franchise player's season stat record was not found
  std::array<int,9> stats{};
};
inline constexpr int gearCategories = 5, gearItems = 5;
// Season stats: the campaign keeps a 62-byte record per player (u16 id first), 44 records
// per team and 8 teams; the player's own team comes first and the Franchise player is
// id 5000. Each value below is a big-endian u16 at that offset in the record. The league
// leader lists are sorted copies the game rebuilds from these records.
struct StatField { const char* name; int offset; };
inline constexpr std::array<StatField,9> statFields{{
  {"Pass yards",4}, {"Pass TDs",32}, {"Rush yards",8}, {"Rush TDs",36},
  {"Receiving yards",12}, {"Receiving TDs",40}, {"Tackles",24}, {"Sacks",16},
  {"Interceptions",20}}};
inline constexpr int statRecord = 62, statTeamRecords = 44, statTeams = 8, franchiseId = 5000;
inline constexpr int statMax = 9999;
enum class Ratings { Off, Franchise, Roster };
inline constexpr int firstJuice = 9;
inline constexpr std::array<const char*,10> juiceNames = {
  "Andersol", "Krextol", "Hoptenal", "Mastaphene", "Zoltox",
  "Letaciline", "Ultranol", "BF-56", "Cyloderm", "TGH"
};
inline bool knownJuice(int id) {
  return id >= firstJuice && id < firstJuice + static_cast<int>(juiceNames.size());
}
// The game's reputation levels (campaigndb table 38, 44-byte rows: u16 min at +34, u16 max
// at +36). A rep that falls outside every row matches no level and breaks the rep bar, so
// the save editor only writes values taken from this table. The game hands it over the
// first time it looks up a rep level (see the sub_822BA298 hook); the menu keeps a copy in
// campaign-rep-levels.txt so it is known in later sessions too.
struct RepLevel { int min, max; };
inline std::mutex repLevelsMutex;
inline std::vector<RepLevel> repLevelsCaptured;
inline std::vector<RepLevel> repLevels() {
  std::lock_guard lock(repLevelsMutex);
  return repLevelsCaptured;
}
inline bool validRepLevels(const std::vector<RepLevel>& levels) {
  if (levels.size()<2 || levels.size()>200) return false;
  for (size_t i=0;i<levels.size();++i) {
    if (levels[i].min<0 || levels[i].max<=levels[i].min) return false;
    if (i && levels[i].min<levels[i-1].min) return false;
  }
  return true;
}
inline void setRepLevels(std::vector<RepLevel> levels) {
  if (!validRepLevels(levels)) return;
  std::lock_guard lock(repLevelsMutex);
  repLevelsCaptured=std::move(levels);
}
inline fs::path repLevelsFile(const fs::path& root) { return root/"campaign-rep-levels.txt"; }
inline void saveRepLevels(const fs::path& root, const std::vector<RepLevel>& levels) {
  std::ofstream f(repLevelsFile(root));
  for (const auto& l:levels) f<<l.min<<' '<<l.max<<'\n';
}
inline std::vector<RepLevel> loadRepLevels(const fs::path& root) {
  std::vector<RepLevel> levels;
  std::ifstream f(repLevelsFile(root));
  RepLevel l{};
  while (f>>l.min>>l.max) levels.push_back(l);
  return validRepLevels(levels) ? levels : std::vector<RepLevel>{};
}
// Level index (0-based) the game shows for a rep value, or -1 when it matches no row.
inline int repLevelOf(const std::vector<RepLevel>& levels, float rep) {
  for (size_t i=0;i<levels.size();++i) {
    const bool last=i+1==levels.size();
    if (rep>=float(levels[i].min) && (rep<float(levels[i].max) || (last && rep==float(levels[i].max))))
      return int(i);
    if (!last && rep==float(levels[i].max)) return int(i)+1;
  }
  return -1;
}
struct Request { Slot slot; bool money; Ratings ratings; std::optional<int> weeklyJuice{}; std::optional<float> rep{};
                 bool fillGear = false; bool bestGear = false; std::optional<bool> graceStamina{};
                 std::optional<int> pro{}; std::optional<int> con{};
                 std::array<std::optional<int>,9> stats{}; };

// Team pros and cons: campaigndb table 2 (pros, 100-byte rows) and table 3 (cons, 96-byte
// rows), text at +1 (also +31 and +61, picked by campaign progress; sub_822D7220 and
// sub_822D72F8). The game hands the tables over in the sub_822BA298 hook; the menu keeps
// a copy in campaign-team-traits.txt for later sessions.
struct TraitNames { std::vector<std::string> pros, cons; };
inline std::mutex traitNamesMutex;
inline TraitNames traitNamesCaptured;
inline bool validTraitNames(const TraitNames& t) {
  return !t.pros.empty() && !t.cons.empty() && t.pros.size() <= 64 && t.cons.size() <= 64;
}
inline TraitNames traitNames() {
  std::lock_guard lock(traitNamesMutex);
  return traitNamesCaptured;
}
inline void setTraitNames(TraitNames t) {
  if (!validTraitNames(t)) return;
  std::lock_guard lock(traitNamesMutex);
  traitNamesCaptured = std::move(t);
}
inline fs::path traitNamesFile(const fs::path& root) { return root/"campaign-team-traits.txt"; }
inline void saveTraitNames(const fs::path& root, const TraitNames& t) {
  std::ofstream f(traitNamesFile(root));
  for (const auto& n : t.pros) f << "P " << n << "\n";
  for (const auto& n : t.cons) f << "C " << n << "\n";
}
inline TraitNames loadTraitNames(const fs::path& root) {
  TraitNames t;
  std::ifstream f(traitNamesFile(root));
  std::string line;
  while (std::getline(f, line)) {
    if (line.size() < 2 || line[1] != ' ') continue;
    if (line[0] == 'P') t.pros.push_back(line.substr(2));
    else if (line[0] == 'C') t.cons.push_back(line.substr(2));
  }
  return validTraitNames(t) ? t : TraitNames{};
}

inline fs::path graceMarker(const fs::path& file, unsigned slot, const std::string& team) {
  constexpr char hex[] = "0123456789abcdef";
  std::string name = "grace-stamina-" + std::to_string(slot) + "-";
  for (unsigned char c : team) { name += hex[c >> 4]; name += hex[c & 15]; }
  return file.parent_path().parent_path().parent_path() / "campaign-perks" / name;
}

inline void require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}
inline uint32_t number(const Bytes& b, size_t p, int count = 4, uint8_t mask = 0) {
  uint32_t v = 0;
  while (count--) v = (v << 8) | (b.at(p++) ^ mask);
  return v;
}
inline void put(Bytes& b, size_t p, uint32_t v, int count = 4, uint8_t mask = 0) {
  while (count) { b.at(p + --count) = uint8_t(v) ^ mask; v >>= 8; }
}
inline uint32_t crc(const Bytes& b, size_t start, size_t end) {
  uint32_t v = 0;
  for (size_t p = start; p < end; ++p) {
    v ^= uint32_t(b.at(p)) << 24;
    for (int bit = 0; bit < 8; ++bit) v = (v << 1) ^ ((v >> 31) ? 0x04c11db7u : 0u);
  }
  return v;
}
inline Bytes read(const fs::path& f) {
  require(fs::file_size(f) == 0x7c000, "Unsupported Xbox profile size.");
  Bytes b(0x7c000);
  std::ifstream in(f, std::ios::binary);
  require(bool(in.read(reinterpret_cast<char*>(b.data()), b.size())), "Could not read Profiles.");
  return b;
}
inline bool matches(const Bytes& b, size_t at, std::initializer_list<int> bytes, int mask = 0) {
  if (at > b.size() || bytes.size() > b.size()-at) return false;
  for (int value : bytes) if ((b[at++] ^ mask) != value) return false;
  return true;
}
inline size_t payloadEnd(const Bytes& b) {
  require(number(b,0x38)==0x440 && number(b,0x440)==0x73617665, "Unknown Profiles container.");
  const size_t end = size_t(number(b,0x10)) + 0x440;
  require(end <= b.size() && end >= 0x454 && end == number(b,0x3c), "Invalid save length.");
  return end;
}
inline uint32_t headerChecksum(const Bytes& b) {
  // The Xbox container reader clears its 20-byte signature and checksum before hashing.
  Bytes header(b.begin(), b.begin()+0x400);
  std::fill(header.begin()+0xd0, header.begin()+0xe8, 0);
  return crc(header,0,header.size());
}
inline void check(const Bytes& b) {
  require(headerChecksum(b)==number(b,0xe4), "Invalid Xbox save header checksum.");
  size_t end = payloadEnd(b);
  require(crc(b,0x454,end)==number(b,0x450) && crc(b,0x440,end)==number(b,0x22c),
          "Profiles checksum failed. No edit was made.");
}
inline std::string rosterName(const Bytes& b, size_t p, size_t end) {
  std::string name;
  for (int part=0; part<2; ++part) {
    if (part) name += ' ';
    int length=0;
    while (p<end && (b[p]^58)) {
      int c=b[p++]^58;
      if (c<32 || c>126 || ++length>31) return {};
      name += char(c);
    }
    if (!length || p>=end) return {};
    ++p;
  }
  return name;
}
// Serialized sections: 4-byte tag, a 01 byte, then a 32-bit size that counts itself and
// the payload. Returns the offset just past the section, or 0 when it does not parse.
inline size_t sectionEnd(const Bytes& b, size_t tag, size_t maxSize) {
  if (tag+9 > b.size() || (b[tag+4]^58) != 1) return 0;
  const size_t size=number(b,tag+5,4,58), end=tag+5+size;
  return size>=4 && size<=maxSize && end<=b.size() ? end : 0;
}
// A player-state record: [16|17] 06 00 00 01 [16|17], the ten modifier bytes, 00 04 00 00 01.
inline bool playerHeader(const Bytes& b, size_t p) {
  if (p+24 > b.size()) return false;
  const int id=b[p]^58;
  return (id==16 || id==17) && matches(b,p+1,{6,0,0,1,id},58) && matches(b,p+16,{4,0,0,1},58);
}
inline std::string playerName(const Bytes& b, size_t header, size_t end) {
  size_t p=header+24;
  while (matches(b,p,{18,4,0,0,1},58)) p+=14;  // 14-byte juice records sit before the name
  return rosterName(b,p,end);
}
struct PlayerRecord { size_t vector; std::string name; bool twoWay; };
inline std::vector<PlayerRecord> playerRecords(const Bytes& b, size_t start, size_t end) {
  std::vector<size_t> headers;
  for (size_t p=start; p+24<=end; ++p)
    if (playerHeader(b,p)) headers.push_back(p);
  std::vector<PlayerRecord> out;
  for (size_t i=0;i<headers.size();++i) {
    const size_t h=headers[i];
    // Two-way players (Franchise) store two headers 22 bytes apart before one name.
    const bool first=i+1<headers.size() && headers[i+1]==h+22;
    const bool second=i>0 && headers[i-1]+22==h;
    std::string name=playerName(b,first?headers[i+1]:h,end);
    out.push_back({h+6,name,first||second});
  }
  return out;
}
inline void roster(const Bytes& b, size_t start, Slot& slot) {
  const size_t end=sectionEnd(b,start,0x10000);
  if (!end) return;
  const auto main=playerRecords(b,start+9,end);
  std::set<std::string> names;
  for (const auto& r:main) if (!r.name.empty()) names.insert(r.name);
  if (names.size()<10) return;
  // The Franchise keeps a second copy in the section that follows the roster.
  std::vector<PlayerRecord> copy;
  if (const size_t next=sectionEnd(b,end,0x1000)) copy=playerRecords(b,end+9,next);
  std::string franchise;
  for (const auto& r:copy) if (names.count(r.name)) { franchise=r.name; break; }
  if (franchise.empty())
    for (const auto& r:main) if (r.twoWay && !r.name.empty()) { franchise=r.name; break; }
  std::vector<size_t> vectors, franchiseVectors;
  for (const auto& r:main) {
    vectors.push_back(r.vector);
    if (!franchise.empty() && r.name==franchise) franchiseVectors.push_back(r.vector);
  }
  for (const auto& r:copy) if (names.count(r.name)) {
    vectors.push_back(r.vector);
    if (r.name==franchise) franchiseVectors.push_back(r.vector);
  }
  slot.ratings=std::move(vectors);
  slot.players=names.size();
  slot.franchiseRatings=std::move(franchiseVectors);
}
// The Reputation block: tag 32 1A F0 12, rep (big-endian float), an int, five slots and a
// flag word whose top seven bits are always clear. The game saves it after the Captain block.
inline constexpr uint32_t reputationTag=0x321af012;
inline float repValue(const Bytes& b, size_t p) {
  const uint32_t bits=number(b,p,4,58);
  float f; std::memcpy(&f,&bits,4); return f;
}
inline void reputation(const Bytes& b, size_t from, size_t to, Slot& slot) {
  size_t found=0; int hits=0;
  for (size_t p=from; p+36<=std::min(to,b.size()); ++p) {
    if (number(b,p,4,58)!=reputationTag || (number(b,p+32,4,58)>>25)) continue;
    const float rep=repValue(b,p+4);
    if (!(rep>=0.0f && rep<=1.0e6f)) continue;
    found=p+4; ++hits;
  }
  if (hits!=1) return;
  slot.repOffset=found;
  slot.rep=repValue(b,found);
}
// The Equipment block holds the sponsor gear: tag 73 78 32 72, then for each of the five
// categories u32 equipped item (0..4), u8 game item id of that item, u8 flag; then u32 with
// five bits per category (bit n: item n unlocked, category 0 lowest). Funds follows it.
// Earning a sponsor unlocks items and equips them: index 0->1 moved the id 0x11->0x12,
// 0->2 moved 0x0a->0x0c, so the id is the category's first id plus the index. The game
// tests the mask as bit 5*category+n (sub_822B0710), but the equipped level itself goes
// higher: the item ids run 0-4, 5-9, 10-16, 17-23, 24-, so two categories (pads and
// gloves in game) have seven levels, 0-6. A category's size is the gap to the next first id.
inline constexpr uint32_t equipmentTag=0x73783272, fundsTag=0x7f3d6b3d;
inline constexpr int gearMaxLevels = 7;
inline bool gearBlock(const Bytes& b, size_t p) {
  if (p+42>b.size() || number(b,p,4,58)!=equipmentTag || number(b,p+38,4,58)!=fundsTag) return false;
  const uint32_t mask=number(b,p+34,4,58);
  if (mask>>(gearCategories*gearItems)) return false;
  for (int k=0;k<gearCategories;++k) {
    const size_t e=p+4+6*k;
    const uint32_t index=number(b,e,4,58), id=number(b,e+4,1,58);
    if (index>=gearMaxLevels || id<index) return false;
  }
  return true;
}
// Number of levels in each category, from the first item ids (g = block payload).
inline std::array<int,gearCategories> gearLevels(const Bytes& b, size_t g) {
  std::array<int,gearCategories> first{}, levels{};
  for (int k=0;k<gearCategories;++k) first[k]=int(number(b,g+6*k+4,1,58)-number(b,g+6*k,4,58));
  for (int k=0;k<gearCategories;++k) {
    int next=-1;
    for (int j=0;j<gearCategories;++j) if (first[j]>first[k] && (next<0 || first[j]<next)) next=first[j];
    levels[k]=next<0 ? gearItems : std::clamp(next-first[k],1,gearMaxLevels);
  }
  return levels;
}
inline void gear(const Bytes& b, size_t from, size_t to, Slot& slot) {
  size_t found=0; int hits=0;
  for (size_t p=from; p+42<=std::min(to,b.size()); ++p)
    if (gearBlock(b,p)) { found=p; ++hits; }
  if (hits!=1) return;
  slot.gearOffset=found+4;
  slot.gearUnlocked=std::popcount(number(b,found+34,4,58));
}
// The team record (sub_822D7820 saves it): tag B3 B9 15 20, two u16s, the 28-byte team
// name, then the pro id and the con id (team +64 and +65). 20 is the game's "none".
inline constexpr uint32_t teamTag=0xb3b91520;
inline void traits(const Bytes& b, size_t from, size_t to, Slot& slot) {
  if (slot.team.empty() || slot.team.size() > 27) return;
  size_t found=0; int hits=0;
  for (size_t p=from; p+38<=std::min(to,b.size()); ++p) {
    if (number(b,p,4,58)!=teamTag) continue;
    bool same=true;
    for (size_t k=0;k<28 && same;++k) {
      const int c=b[p+8+k]^58;
      same = k<slot.team.size() ? c==static_cast<unsigned char>(slot.team[k]) : c==0;
    }
    if (!same || (b[p+36]^58)>63 || (b[p+37]^58)>63) continue;
    found=p+36; ++hits;
  }
  if (hits!=1) return;
  slot.traitOffset=found;
  slot.pro=b[found]^58;
  slot.con=b[found+1]^58;
}
inline void seasonStats(const Bytes& b, size_t p, Slot& slot) {
  constexpr size_t team=statRecord*statTeamRecords;
  size_t found=0; int hits=0;
  for (size_t t=p+0x100; t<p+0x1000 && t+team*statTeams<=b.size(); ++t) {
    bool ok=true;
    for (int k=0;k<statTeams && ok;++k) {
      const size_t blk=t+team*k;
      if (!number(b,blk,2,58)) ok=false;
      for (size_t z=blk+statRecord*(statTeamRecords-2); ok && z<blk+team; ++z) ok=(b[z]^58)==0;
    }
    if (!ok) continue;
    for (int j=0;j<statTeamRecords-2;++j)
      if (number(b,t+statRecord*j,2,58)==uint32_t(franchiseId)) { found=t+statRecord*j; ++hits; }
  }
  if (hits!=1) return;
  slot.statsOffset=found;
  for (size_t i=0;i<statFields.size();++i)
    slot.stats[i]=int(number(b,found+statFields[i].offset,2,58));
}
inline uint32_t bitReverse(uint32_t v) {
  uint32_t r=0;
  for(int i=0;i<32;++i) { r=(r<<1)|(v&1); v>>=1; }
  return r;
}
inline uint32_t cashValue(int type, uint32_t v) {
  switch(type) {
    case 1: return bitReverse(v);
    case 2: return 0u-v;
    case 3: return 0u-bitReverse(v);
    case 4: return bitReverse(0u-v);
    case 5: return 0u-bitReverse(0u-v);
    default: return v;
  }
}
inline std::vector<Slot> inspect(const Bytes& b, const fs::path& file) {
  check(b);
  std::vector<Slot> slots;
  constexpr size_t stride=0x16800;
  for (unsigned i=0;i<5;++i) {
    size_t summary=0x6dc+i*0x120, base=0xb601+i*stride;
    for (size_t p=base-0x2400;p<base+0x2400;++p) {
      if (!matches(b,p,{197,28,209,66,91,58,58,59,56,57,69,7,81,7})) continue;
      std::string team;
      for(size_t s=summary-72;s<summary-72+32;s+=2) {
        unsigned c=number(b,s,2);
        if (!c) break;
        team+=c<128?char(c):'?';
      }
      size_t m=p+0x5e00;
      while(m<p+0x6300 && !matches(b,m,{191,163,39,176,252,204,122,141})) ++m;
      require(m<p+0x6300,"Unknown cash record.");
      // Cash is stored as a scramble type at p+14 and a 4-byte value at p+15 (the
      // game's loader, sub_822B1F30): 0 plain, 1 bitrev(v), 2 -v, 3 -bitrev(v),
      // 4 bitrev(-v), 5 -bitrev(-v). The mirror at m-8 holds -v.
      const uint32_t raw=number(b,p+15,4,58);
      const uint32_t cash=cashValue(int(number(b,p+14,1,58)),raw);
      require(number(b,m-8,4,58)==0u-raw && number(b,summary)==cash &&
              number(b,0x18fc+4*i)==cash && number(b,m-4,4,58)==number(b,p+19,4,58),
              "Campaign cash copies disagree.");
      Slot slot{file,i,team,p+15,m-8,p-0x25,int(number(b,p-0x25,1,58)),cash,{},0,{}};
      // Roster (Team) section: tag CA 41 C8 53 then 01; its size varies with the roster.
      for(size_t r=m;r+9<b.size() && r<m+0x8000;++r) {
        if(matches(b,r,{240,123,242,105,59}) && sectionEnd(b,r,0x10000)) { roster(b,r,slot); break; }
      }
      reputation(b,p,m,slot);
      // BlackBook's seven-byte payload ends in the signed championship bonus.
      // sub_822AB2C0 writes it immediately before BookieSignature.
      for (size_t k=p;k+15<=m;++k) {
        if (b[k] != (0xb7 ^ 58) || number(b,k,4,58)!=0xb73718e8 ||
            number(b,k+11,4,58)!=0xbc12d4d2) continue;
        if (slot.staminaOffset) { slot.staminaOffset=0; break; }
        slot.staminaOffset=k+10;
        slot.staminaBonus=static_cast<int8_t>(number(b,k+10,1,58));
      }
      gear(b,p,m,slot);
      traits(b,p,m,slot);
      seasonStats(b,p,slot);
      slots.push_back(std::move(slot));
      break;
    }
  }
  return slots;
}
inline std::vector<Slot> list(const fs::path& root) {
  std::vector<Slot> out;
  for(const auto& account:fs::directory_iterator(root)) {
    auto file=account.path()/"4D5707E8"/"00000001"/"BTLSave"/"Profiles";
    if (!fs::is_regular_file(file)) continue;
    auto slots=inspect(read(file),file);
    for (auto& slot : slots)
      slot.gracePinned=fs::is_regular_file(graceMarker(file,slot.index,slot.team));
    out.insert(out.end(),slots.begin(),slots.end());
  }
  return out;
}
inline Bytes edited(const Bytes& original,const Request& action) {
  auto b=original;
  auto slots=inspect(b,action.slot.file);
  auto s=std::find_if(slots.begin(),slots.end(),[&](const Slot& v){
    return v.index==action.slot.index && v.team==action.slot.team;
  });
  require(s!=slots.end(),"Selected campaign has changed.");
  if (action.graceStamina) {
    require(s->staminaOffset!=0,"Campaign stamina reward record not found.");
    if (*action.graceStamina || s->staminaBonus==10)
      put(b,s->staminaOffset,*action.graceStamina ? 10 : 0,1,58);
  }
  if(action.pro || action.con) {
    require(s->traitOffset!=0,"Team pro and con not found in this campaign.");
    for (auto [v,at] : {std::pair{action.pro,s->traitOffset}, std::pair{action.con,s->traitOffset+1}})
      if (v) { require(*v>=0 && *v<64,"Unsupported team pro or con."); put(b,at,*v,1,58); }
  }
  for (size_t i=0;i<statFields.size();++i) if (action.stats[i]) {
    require(s->statsOffset!=0,"Franchise season stats not found in this campaign.");
    require(*action.stats[i]>=0 && *action.stats[i]<=statMax,"Unsupported stat value.");
    put(b,s->statsOffset+statFields[i].offset,uint32_t(*action.stats[i]),2,58);
  }
  if(action.weeklyJuice) {
    require(knownJuice(*action.weeklyJuice), "Unknown weekly juice.");
    put(b,s->weeklyJuiceOffset,*action.weeklyJuice,1,58);
  }
  if(action.money) {
    put(b,s->cash-1,0,1,58);  // scramble type 0: the value is stored plainly
    put(b,s->cash,0xffffff,4,58); put(b,s->mirror,0u-0xffffffu,4,58);
    put(b,0x6dc+s->index*0x120,0xffffff); put(b,0x18fc+s->index*4,0xffffff);
  }
  if(action.rep) {
    require(s->repOffset!=0,"Reputation not found in this campaign.");
    require(*action.rep>=0.0f && *action.rep<=1.0e6f,"Unsupported reputation value.");
    uint32_t bits; std::memcpy(&bits,&*action.rep,4);
    put(b,s->repOffset,bits,4,58);
  }
  if(action.fillGear || action.bestGear) {
    require(s->gearOffset!=0,"Sponsor gear not found in this campaign.");
    const size_t g=s->gearOffset;
    put(b,g+30,(1u<<(gearCategories*gearItems))-1,4,58);
    if(action.bestGear) {
      const auto levels=gearLevels(b,g);
      for(int k=0;k<gearCategories;++k) {
        const size_t e=g+6*k;
        const uint32_t first=number(b,e+4,1,58)-number(b,e,4,58);
        put(b,e,levels[k]-1,4,58);
        put(b,e+4,first+levels[k]-1,1,58);
      }
    }
  }
  if(action.ratings!=Ratings::Off) {
    const auto& targets=action.ratings==Ratings::Franchise ? s->franchiseRatings : s->ratings;
    require(!targets.empty(),"Unrecognized roster layout.");
    for(size_t pos:targets)
      for(size_t j:{0,1,3,4,5,6,7,8,9}) b.at(pos+j)=100^58;
  }
  size_t end=payloadEnd(b);
  put(b,0x450,crc(b,0x454,end)); put(b,0x22c,crc(b,0x440,end)); put(b,0xe4,headerChecksum(b));
  check(b);
  return b;
}
inline void persistGraceChoice(const Request& action) {
  if (!action.graceStamina) return;
  const auto path=graceMarker(action.slot.file, action.slot.index, action.slot.team);
  if (*action.graceStamina) {
    fs::create_directories(path.parent_path());
    std::ofstream flag(path, std::ios::app);
    require(bool(flag),"Could not pin Grace's perk for this campaign. Apply again to retry.");
  } else {
    fs::remove(path);
  }
}
inline Bytes commit(const Request& action) {
  auto file=action.slot.file;
  auto old=read(file), next=edited(old,action);
  if(old==next) { persistGraceChoice(action); return next; }
  auto tag=std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
  auto backup=file.parent_path().parent_path().parent_path()/"campaign-cheat-backups";
  fs::create_directories(backup);
  auto snapshot=backup/("Profiles-"+tag+".bak");
  fs::copy_file(file,snapshot);
  require(read(snapshot)==old,"Profile changed during backup.");
  auto tmp=file.parent_path()/("Profiles-"+tag+".tmp");
  try {
    std::ofstream f(tmp,std::ios::binary);
    f.write(reinterpret_cast<const char*>(next.data()),next.size());
    f.close();
    require(bool(f) && read(tmp)==next && read(file)==old,"Profile changed during edit.");
#ifdef _WIN32
    require(ReplaceFileW(file.c_str(),tmp.c_str(),nullptr,0,nullptr,nullptr)!=0,"Could not replace Profiles.");
#else
    fs::rename(tmp,file);
#endif
  } catch(...) { std::error_code ec; fs::remove(tmp,ec); throw; }
  persistGraceChoice(action);
  return next;
}
} // namespace blitz::campaign
