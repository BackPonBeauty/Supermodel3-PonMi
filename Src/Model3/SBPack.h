/*
 * SBPack.h
 *
 * The new characters' data stands in one file, sbchars.pak, beside the game's zip (for all cabinets) or in the cabinet's own
 * folder. The emulator only reads it: the player makes it with another program (SBCharMaker). Without it the game has its own
 * four characters. The file is encrypted for the PC it was made on (PakFile.h).
 * SBFile("partover/x.bin") opens the pack at the place where x.bin begins (read it from there on, no seeking).
 * The contents: "SBPK", u32 version, u32 files, u32 size of the list, u64 size of the pack; the list: u64 place, u32 size,
 * u32 length of the name, the name; then the files.
 */
#ifndef INCLUDED_SBPACK_H
#define INCLUDED_SBPACK_H

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include "Model3/PakFile.h"

namespace SBChars
{
  constexpr uint32_t SB_PACK_OLDEST = 15, SB_PACK_NEWEST = 16;   // the versions this program reads (SBCharMaker writes it); 16 only adds pictures it uses

  struct Pack
  {
    Pak::File file;                                         // file.path empty = no pack
    std::unordered_map<std::string, uint64_t> at;
    uint32_t sum = 0;                                       // of the names and sizes of the moves' files (Id)

    // reads the list; false = of another version. (Before the game starts, so no lock is needed)
    bool Open(const Pak::File &from)
    {
      Pak::Stream *f = new Pak::Stream(from, 0);
      if (!f->Good()) { fclose(f); return false; }
      uint32_t h[4]; uint64_t size;
      bool ok = fread(h, 4, 4, f) == 4 && !memcmp(h, "SBPK", 4) && h[1] >= SB_PACK_OLDEST && h[1] <= SB_PACK_NEWEST && h[2] < 100000 && h[3] < 0x1000000 && fread(&size, 8, 1, f) == 1 && size == from.size;
      std::vector<uint8_t> list(ok ? h[3] : 0);
      ok = ok && fread(list.data(), 1, list.size(), f) == list.size();
      fclose(f);
      std::unordered_map<std::string, uint64_t> m;
      std::vector<std::string> moves;                       // the files that decide the game, for Id
      size_t p = 0;
      for (uint32_t i = 0; ok && i < h[2]; i++)
      {
        uint64_t o; uint32_t e[2];
        if (p + 16 > list.size()) { ok = false; break; }
        memcpy(&o, &list[p], 8); memcpy(e, &list[p + 8], 8); p += 16;
        if (e[1] > list.size() - p || o > size || e[0] > size - o) { ok = false; break; }
        const std::string name((const char *) &list[p], e[1]);
        m[name] = o; p += e[1];
        if (name.compare(0, 3, "v4/") && (name.find("sbmot_") != std::string::npos || name.find("sbscr_") != std::string::npos || name.find("sbhit_") != std::string::npos))
          moves.push_back(name + " " + std::to_string(e[0]));
      }
      if (!ok) return false;
      at.swap(m); file = from;
      sum = 2166136261u;
      for (const std::string &s : moves) sum = Sum(sum, (const uint8_t *) s.data(), s.size());
      return true;
    }

    static uint32_t Sum(uint32_t s, const uint8_t *p, size_t n)   // FNV-1a
    {
      for (size_t i = 0; i < n; i++) s = (s ^ p[i]) * 16777619u;
      return s;
    }

    // 12/29: which characters this pack makes, for the check when a player joins: a sum of the moves' files (names and sizes) and of
    // the skeletons, where a player's hits come from. The pack's version and its pictures make no difference. "0" = no pack
    std::string Id() const
    {
      if (file.path.empty()) return "0";
      uint32_t s = sum;
      {
          for (const char *dir : { "base/", "", "v2/", "v3/" })
            for (int c = 0; c < 4; c++)
            {
              const auto i = at.find(dir + ("sbskel_" + std::to_string(c)) + ".bin");
              uint8_t b[268] = {};                          // 'BSK1', 22 x vec3
              if (i != at.end() && Pak::Stream(file, i->second).Read(b, sizeof(b)) == sizeof(b)) s = Sum(s, b, sizeof(b));
            }
      }
      char text[32];
      snprintf(text, sizeof(text), "15-%08X", s);
      return text;
    }
  };
  inline Pack g_pack;

  // gameZip = the path of the game's own zip. Ok = the characters can be used, Bad = there, but it cannot be used (why)
  inline Pak::Result OpenPack(const std::string &gameZip, std::string &why)
  {
    Pak::File file;
    const Pak::Result r = Pak::Find(gameZip, "sbchars.pak", file, why);
    if (r != Pak::Result::Ok) return r;
    if (!g_pack.Open(file)) { why = "it is of another version"; return Pak::Result::Bad; }
    return r;
  }
}

inline Pak::Stream *SBFile(const char *name)
{
  const SBChars::Pack &p = SBChars::g_pack;
  if (p.file.path.empty() || strncmp(name, "partover/", 9))
  {
    FILE *f = fopen(name, "rb");
    return f ? new Pak::Stream(f) : nullptr;
  }
  // 12/29 (owner: "Akemi's looks, Hikaru's base and stance, Shenlong's moves"; "v15.1 will do"): the set v4 is Akemi on Tenshin's body.
  // Nothing of hers comes from the pack: her model is the enemy's in the game's own ROM (New3D.cpp SBAkemiSkin), the bones are Hikaru's,
  // the names of the body's parts are the same as in Shenlong's set
  std::string n = name + 9;
  if (n == "v4/sbskel_3.bin") n = "sbskel_2.bin";
  else if (!n.compare(0, 3, "v4/") && n.compare(0, 8, "v4/sbvoc") && n.compare(0, 9, "v4/sbname") && n.compare(0, 10, "v4/sbbraid") && n.compare(0, 9, "v4/sbskel")) n.replace(0, 3, "v2/");
  auto i = p.at.find(n);
  if (i == p.at.end() && n == "hud_face_15.rgba") i = p.at.find("hud_face_2.rgba");
  if (i == p.at.end() && !n.compare(0, 5, "team_") && n.size() > 7 && !n.compare(n.size() - 7, 7, "_15.rgb")) i = p.at.find(n.substr(0, n.size() - 7) + "_2.rgb");
  if (i == p.at.end()) return nullptr;
  Pak::Stream *f = new Pak::Stream(p.file, i->second);
  if (!f->Good()) { fclose(f); f = nullptr; }
  return f;
}

#endif // INCLUDED_SBPACK_H
