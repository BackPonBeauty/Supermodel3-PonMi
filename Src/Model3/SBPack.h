/*
 * SBPack.h
 *
 * The new characters' data stands in one file, sbchars.pak, beside the game's zip (for all cabinets) or in the cabinet's own
 * folder. The emulator only reads it: the player makes it with another program (SBCharMaker). Without it, or with one of
 * another version, the game has its own four characters.
 * SBFile("partover/x.bin") opens the pack at the place where x.bin begins (read it from there on, no seeking).
 * The pack: "SBPK", u32 version, u32 files, u32 size of the list, u64 size of the pack; the list: u64 place, u32 size,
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

namespace SBChars
{
  constexpr uint32_t SB_PACK_VERSION = 16;                  // the version this program reads (SBCharMaker writes it)

  struct Pack
  {
    std::string path;                                       // empty = no pack
    std::unordered_map<std::string, uint64_t> at;
    uint32_t sum = 0;                                       // of the list (Id)

    static int Seek(FILE *f, uint64_t o)
    {
#ifdef _WIN32
      return _fseeki64(f, (long long) o, SEEK_SET);
#else
      return fseeko(f, (off_t) o, SEEK_SET);
#endif
    }

    // reads the list; false = not there, of another version or not whole. (Before the game starts, so no lock is needed)
    bool Open(const std::string &file, uint32_t version)
    {
      FILE *f = fopen(file.c_str(), "rb");
      if (!f) return false;
      uint32_t h[4]; uint64_t size;
      bool ok = fread(h, 4, 4, f) == 4 && !memcmp(h, "SBPK", 4) && h[1] == version && h[2] < 100000 && h[3] < 0x1000000 && fread(&size, 8, 1, f) == 1 && size > 24;
      std::vector<uint8_t> list(ok ? h[3] : 0);
      ok = ok && fread(list.data(), 1, list.size(), f) == list.size() && !Seek(f, size - 1) && fgetc(f) != EOF && fgetc(f) == EOF;
      fclose(f);
      std::unordered_map<std::string, uint64_t> m;
      size_t p = 0;
      for (uint32_t i = 0; ok && i < h[2]; i++)
      {
        uint64_t o; uint32_t e[2];
        if (p + 16 > list.size()) { ok = false; break; }
        memcpy(&o, &list[p], 8); memcpy(e, &list[p + 8], 8); p += 16;
        if (e[1] > list.size() - p || o > size || e[0] > size - o) { ok = false; break; }
        m[std::string((const char *) &list[p], e[1])] = o; p += e[1];
      }
      if (!ok) return false;
      at.swap(m); path = file;
      sum = Sum(2166136261u, list.data(), list.size());
      return true;
    }

    static uint32_t Sum(uint32_t s, const uint8_t *p, size_t n)   // FNV-1a
    {
      for (size_t i = 0; i < n; i++) s = (s ^ p[i]) * 16777619u;
      return s;
    }

    // 12/29 (owner: packs with another Akemi must not be linked): which pack this is, for the check when a player joins: the version,
    // and a sum of the list (every file's name and size) and of the skeletons, where a player's hits come from. "0" = no pack
    std::string Id() const
    {
      if (path.empty()) return "0";
      uint32_t s = sum, h[4] = {};
      if (FILE *f = fopen(path.c_str(), "rb"))
      {
        if (fread(h, 4, 4, f) == 4)
          for (const char *dir : { "base/", "", "v2/", "v3/", "v4/" })
            for (int c = 0; c < 4; c++)
            {
              const auto i = at.find(dir + ("sbskel_" + std::to_string(c)) + ".bin");
              uint8_t b[268] = {};                          // 'BSK1', 22 x vec3
              if (i != at.end() && !Seek(f, i->second) && fread(b, 1, sizeof(b), f) == sizeof(b)) s = Sum(s, b, sizeof(b));
            }
        fclose(f);
      }
      char text[32];
      snprintf(text, sizeof(text), "%u-%08X", h[1], s);
      return text;
    }
  };
  inline Pack g_pack;

  // gameZip = the path of the game's own zip. true = the characters can be used
  inline bool OpenPack(const std::string &gameZip)
  {
    const size_t cut = gameZip.find_last_of("/\\");
    const std::string beside = (cut == std::string::npos ? "" : gameZip.substr(0, cut + 1)) + "sbchars.pak";
    if (g_pack.Open(beside, SB_PACK_VERSION) || g_pack.Open("sbchars.pak", SB_PACK_VERSION)) return true;
    if (FILE *f = fopen(beside.c_str(), "rb"))
    {
      fclose(f);
      printf("[SBChars] sbchars.pak is damaged or of another version: make it again\n");
    }
    return false;
  }
}

inline FILE *SBFile(const char *name)
{
  const SBChars::Pack &p = SBChars::g_pack;
  if (p.path.empty() || strncmp(name, "partover/", 9)) return fopen(name, "rb");
  const auto i = p.at.find(name + 9);
  if (i == p.at.end()) return nullptr;
  FILE *f = fopen(p.path.c_str(), "rb");
  if (f && SBChars::Pack::Seek(f, i->second)) { fclose(f); f = nullptr; }
  return f;
}

#endif // INCLUDED_SBPACK_H
