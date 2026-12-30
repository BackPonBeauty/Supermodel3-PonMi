/*
 * SpkPatch.h
 *
 * The instruction patches of Spikeout Final Edition (8 linked cabinets, 8 players and the options that change the game's program)
 * stand in one file, spkpatch.pak, beside the game's zip (for all cabinets) or in the cabinet's own folder. The emulator only
 * reads it and puts the words into the loaded game (Model3.cpp applySet): the player makes it from the own ROM with another
 * program (SpkPatchMaker). Without it the game is the original.
 * The file is encrypted for the PC it was made on (PakFile.h). The contents: "SPPT", u32 version, u32 sets, u32 sum of the rest (FNV-1a); a set: char name[24], u32 words; a word: u32 address,
 * u32 the word there, u32 the new word, u32 n (n > 0: the n-th number the emulator gives is or-ed into the new word).
 */
#ifndef INCLUDED_SPKPATCH_H
#define INCLUDED_SPKPATCH_H

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <string>
#include <vector>
#include "Model3/PakFile.h"

struct Spikeout8LinkPatch
{
  uint32_t addr;
  uint32_t oldValue;
  uint32_t newValue;
};

namespace SpkPatch
{
  constexpr uint32_t kVersion = 1;      // SpkPatchMaker's: raise both when a set changes

  struct Word { uint32_t addr, was, now, value; };
  struct File { std::map<std::string, std::vector<Word>> sets; uint32_t sum = 0; };
  inline File g_file;

  inline bool Loaded() { return !g_file.sets.empty(); }
  // for the check when a player joins; "0" = none
  inline std::string Id() { char t[24]; snprintf(t, sizeof(t), "%u-%08X", kVersion, g_file.sum); return Loaded() ? t : "0"; }

  inline bool Parse(const std::vector<uint8_t> &b)
  {
    uint32_t h[4];
    if (b.size() < 16) return false;
    memcpy(h, b.data(), 16);
    uint32_t sum = 2166136261u;
    for (size_t i = 16; i < b.size(); i++) sum = (sum ^ b[i]) * 16777619u;
    if (memcmp(b.data(), "SPPT", 4) || h[1] != kVersion || h[3] != sum) return false;
    File r;
    size_t p = 16;
    for (uint32_t i = 0; i < h[2]; i++)
    {
      uint32_t n;
      if (b.size() - p < 28) return false;
      const std::string name((const char *) &b[p], strnlen((const char *) &b[p], 24));
      memcpy(&n, &b[p + 24], 4); p += 28;
      if (n > (b.size() - p) / 16) return false;
      std::vector<Word> &w = r.sets[name];
      w.resize(n);
      if (n) memcpy(w.data(), &b[p], (size_t) n * 16);
      for (const Word &x : w) if (x.addr > 0x1FFFFC || (x.addr & 3)) return false;
      p += (size_t) n * 16;
    }
    r.sum = sum;
    g_file = r;
    return true;
  }

  // gameZip = the path of the game's own zip. Bad = there, but it cannot be used (why)
  inline Pak::Result Open(const std::string &gameZip, std::string &why)
  {
    Pak::File file;
    const Pak::Result r = Pak::Find(gameZip, "spkpatch.pak", file, why);
    if (r != Pak::Result::Ok) return r;
    std::vector<uint8_t> b(file.size < 0x100000 ? (size_t) file.size : 0);
    Pak::Stream s(file, 0);
    if (!s.Good() || s.Read(b.data(), b.size()) != b.size() || !Parse(b)) { why = "it is of another version"; return Pak::Result::Bad; }
    return r;
  }

  // a set with the emulator's numbers put in; empty = not in the file
  inline std::vector<Spikeout8LinkPatch> Set(const char *name, std::initializer_list<uint32_t> values)
  {
    std::vector<Spikeout8LinkPatch> r;
    const auto i = g_file.sets.find(name);
    if (i == g_file.sets.end()) return r;
    for (const Word &w : i->second)
    {
      if (w.value > values.size()) return {};
      r.push_back({ w.addr, w.was, w.now | (w.value ? values.begin()[w.value - 1] : 0) });
    }
    return r;
  }
}

#endif  // INCLUDED_SPKPATCH_H
