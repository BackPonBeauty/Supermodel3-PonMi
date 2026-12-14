/*
 * DetTest.cpp
 *
 * Netplay, step 1: the determinism test. See DetTest.h.
 */

#include "DetTest.h"
#include "Inputs/Inputs.h"
#include "Inputs/Input.h"
#include "OSD/Logger.h"
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
  const uint32_t kChunk = 4096;               // a block is also hashed in pieces of this size, to tell where it differs
  const char kInpMagic[8] = { 'D', 'E', 'T', 'I', 'N', 'P', '1', 0 };
  const char kHshMagic[8] = { 'D', 'E', 'T', 'H', 'S', 'H', '1', 0 };

  struct BlockHash
  {
    std::string name;
    uint32_t size = 0;
    uint64_t hash = 0;
    std::vector<uint64_t> chunks;
  };

  // The hashes of one save state: one checkpoint
  struct Check
  {
    int frame = 0;                            // frames played since the first state
    std::vector<BlockHash> blocks;
  };

  struct Run
  {
    std::string name;
    std::vector<Check> checks;
  };

  enum Phase { PH_WAIT, PH_LIVE, PH_REPLAY, PH_DONE };

  DetTest::Setup s_setup;
  Phase s_phase = PH_DONE;
  bool s_on = false;
  int s_frame = 0;                            // frames emulated since the process started
  int s_idx = 0;                              // frames played since the first state
  int s_pass = 0;                             // replay pass, from 1
  int s_passes = 2;
  bool s_verifyLoaded = false;
  unsigned s_numInputs = 0;                   // values per frame (value and prevValue of each game input)
  std::vector<uint16_t> s_inputs;             // frames * s_numInputs
  std::vector<char> s_state0;
  Run s_live, s_replay[2];
  bool s_clockOn = false;
  int64_t s_clockBase = 0;
  FILE *s_report = nullptr;

  void Say(const char *fmt, ...)
  {
    char text[1024];
    va_list vl;
    va_start(vl, fmt);
    vsnprintf(text, sizeof(text), fmt, vl);
    va_end(vl);
    printf("[DetTest] %s\n", text);
    fflush(stdout);
    InfoLog("[DetTest] %s", text);
    if (s_report)
    {
      fprintf(s_report, "%s\n", text);
      fflush(s_report);
    }
  }

  std::string Path(const char *ext)
  {
    return s_setup.dir + "dettest_" + s_setup.game + ext;
  }

  uint64_t Hash(const uint8_t *p, size_t n)
  {
    uint64_t h = 0x9E3779B97F4A7C15ull ^ (uint64_t) n;
    while (n >= 8)
    {
      uint64_t w;
      memcpy(&w, p, 8);
      h = (h ^ w) * 0xFF51AFD7ED558CCDull;
      h ^= h >> 32;
      p += 8;
      n -= 8;
    }
    uint64_t w = 0;
    memcpy(&w, p, n);
    h = (h ^ w) * 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 29;
    return h;
  }

  // A save state is a row of blocks: u32 block length, u32 name length, u32 comment length, name, comment, data.
  // The first block (the file header: version, game) is left out.
  bool HashState(const std::vector<char> &st, Check &out)
  {
    out.blocks.clear();
    size_t pos = 0;
    bool first = true;
    while (pos + 12 <= st.size())
    {
      uint32_t len, nameLen, commentLen;
      memcpy(&len, &st[pos], 4);
      memcpy(&nameLen, &st[pos + 4], 4);
      memcpy(&commentLen, &st[pos + 8], 4);
      const size_t head = 12 + (size_t) nameLen + commentLen;
      if (len < head || pos + len > st.size() || nameLen == 0)
        return false;
      if (!first)
      {
        BlockHash b;
        b.name.assign(&st[pos + 12], nameLen - 1);
        const uint8_t *data = (const uint8_t *) &st[pos] + head;
        b.size = (uint32_t) (len - head);
        b.hash = Hash(data, b.size);
        for (uint32_t o = 0; o < b.size; o += kChunk)
          b.chunks.push_back(Hash(data + o, b.size - o < kChunk ? b.size - o : kChunk));
        out.blocks.push_back(std::move(b));
      }
      first = false;
      pos += len;
    }
    return pos == st.size() && !out.blocks.empty();
  }

  bool TakeCheck(Run &run)
  {
    std::vector<char> st;
    Check c;
    c.frame = s_idx;
    if (!s_setup.save(st) || !HashState(st, c))
    {
      Say("ERROR: could not save / read a state at frame %d. Test stopped.", s_idx);
      return false;
    }
    run.checks.push_back(std::move(c));
    return true;
  }

  // ---- files ----

  template <typename T> void Put(FILE *f, const T &v) { fwrite(&v, sizeof(T), 1, f); }
  template <typename T> bool Get(FILE *f, T &v) { return fread(&v, sizeof(T), 1, f) == 1; }

  bool WriteFile(const std::string &path, const void *p, size_t n)
  {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f)
      return false;
    bool ok = n == 0 || fwrite(p, 1, n, f) == n;
    fclose(f);
    return ok;
  }

  bool ReadFile(const std::string &path, std::vector<char> &out)
  {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
      return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? (size_t) n : 0);
    bool ok = n > 0 && fread(out.data(), 1, (size_t) n, f) == (size_t) n;
    fclose(f);
    return ok;
  }

  bool WriteInputs()
  {
    FILE *f = fopen(Path(".inp").c_str(), "wb");
    if (!f)
      return false;
    fwrite(kInpMagic, 1, 8, f);
    Put(f, (uint32_t) s_numInputs);
    Put(f, (uint32_t) s_setup.frames);
    Put(f, (uint32_t) s_setup.every);
    Put(f, s_clockBase);
    fwrite(s_inputs.data(), sizeof(uint16_t), s_inputs.size(), f);
    fclose(f);
    return true;
  }

  bool ReadInputs()
  {
    FILE *f = fopen(Path(".inp").c_str(), "rb");
    if (!f)
      return false;
    char magic[8];
    uint32_t n = 0, frames = 0, every = 0;
    bool ok = fread(magic, 1, 8, f) == 8 && !memcmp(magic, kInpMagic, 8) && Get(f, n) && Get(f, frames) && Get(f, every) && Get(f, s_clockBase);
    ok = ok && n > 0 && n < 100000 && frames > 0 && frames < 10000000 && every > 0;
    if (ok)
    {
      s_numInputs = n;
      s_setup.frames = (int) frames;
      s_setup.every = (int) every;
      s_inputs.resize((size_t) n * frames);
      ok = fread(s_inputs.data(), sizeof(uint16_t), s_inputs.size(), f) == s_inputs.size();
    }
    fclose(f);
    return ok;
  }

  bool WriteHashes(const Run &run)
  {
    FILE *f = fopen(Path(".hsh").c_str(), "wb");
    if (!f)
      return false;
    fwrite(kHshMagic, 1, 8, f);
    Put(f, (uint32_t) run.checks.size());
    for (const Check &c : run.checks)
    {
      Put(f, (int32_t) c.frame);
      Put(f, (uint32_t) c.blocks.size());
      for (const BlockHash &b : c.blocks)
      {
        Put(f, (uint32_t) b.name.size());
        fwrite(b.name.data(), 1, b.name.size(), f);
        Put(f, b.size);
        Put(f, b.hash);
        Put(f, (uint32_t) b.chunks.size());
        fwrite(b.chunks.data(), sizeof(uint64_t), b.chunks.size(), f);
      }
    }
    fclose(f);
    return true;
  }

  bool ReadHashes(Run &run)
  {
    FILE *f = fopen(Path(".hsh").c_str(), "rb");
    if (!f)
      return false;
    char magic[8];
    uint32_t nChecks = 0;
    bool ok = fread(magic, 1, 8, f) == 8 && !memcmp(magic, kHshMagic, 8) && Get(f, nChecks) && nChecks < 10000000;
    for (uint32_t i = 0; ok && i < nChecks; i++)
    {
      Check c;
      int32_t frame = 0;
      uint32_t nBlocks = 0;
      ok = Get(f, frame) && Get(f, nBlocks) && nBlocks < 100000;
      c.frame = frame;
      for (uint32_t j = 0; ok && j < nBlocks; j++)
      {
        BlockHash b;
        uint32_t nameLen = 0, nChunks = 0;
        ok = Get(f, nameLen) && nameLen < 2048;
        if (ok)
        {
          b.name.resize(nameLen);
          ok = nameLen == 0 || fread(&b.name[0], 1, nameLen, f) == nameLen;
        }
        ok = ok && Get(f, b.size) && Get(f, b.hash) && Get(f, nChunks) && nChunks < 0x4000000;
        if (ok)
        {
          b.chunks.resize(nChunks);
          ok = nChunks == 0 || fread(b.chunks.data(), sizeof(uint64_t), nChunks, f) == nChunks;
        }
        c.blocks.push_back(std::move(b));
      }
      run.checks.push_back(std::move(c));
    }
    fclose(f);
    return ok;
  }

  // ---- report ----

  // true = the two runs are the same at every checkpoint
  bool Compare(const Run &a, const Run &b)
  {
    const size_t n = a.checks.size() < b.checks.size() ? a.checks.size() : b.checks.size();
    size_t bad = 0, firstBad = 0;
    for (size_t i = 0; i < n; i++)
    {
      const Check &x = a.checks[i], &y = b.checks[i];
      bool same = x.blocks.size() == y.blocks.size();
      for (size_t j = 0; same && j < x.blocks.size(); j++)
        same = x.blocks[j].name == y.blocks[j].name && x.blocks[j].size == y.blocks[j].size && x.blocks[j].hash == y.blocks[j].hash;
      if (!same && !bad++)
        firstBad = i;
    }
    if (!bad && a.checks.size() == b.checks.size())
    {
      Say("  %s = %s : SAME at all %u checkpoints", a.name.c_str(), b.name.c_str(), (unsigned) n);
      return true;
    }
    if (!bad)
    {
      Say("  %s / %s : the number of checkpoints differs (%u / %u)", a.name.c_str(), b.name.c_str(), (unsigned) a.checks.size(), (unsigned) b.checks.size());
      return false;
    }
    const Check &x = a.checks[firstBad], &y = b.checks[firstBad];
    Say("  %s / %s : DIFFERENT. First at frame %d (checkpoint %u of %u); %u checkpoints differ.",
        a.name.c_str(), b.name.c_str(), x.frame, (unsigned) firstBad, (unsigned) n, (unsigned) bad);
    if (firstBad > 0)
      Say("    the last equal checkpoint is frame %d", a.checks[firstBad - 1].frame);
    else
      Say("    (frame 0 = right after the state was loaded: a state that is saved, loaded and saved again is not the same)");
    if (x.blocks.size() != y.blocks.size())
      Say("    the states have %u / %u blocks", (unsigned) x.blocks.size(), (unsigned) y.blocks.size());
    for (size_t j = 0; j < x.blocks.size() && j < y.blocks.size(); j++)
    {
      const BlockHash &p = x.blocks[j], &q = y.blocks[j];
      if (p.name != q.name || p.size != q.size)
      {
        Say("    block %u: '%s' %u bytes / '%s' %u bytes", (unsigned) j, p.name.c_str(), p.size, q.name.c_str(), q.size);
        continue;
      }
      if (p.hash == q.hash)
        continue;
      unsigned nBad = 0, firstChunk = 0, lastChunk = 0;
      for (size_t k = 0; k < p.chunks.size() && k < q.chunks.size(); k++)
        if (p.chunks[k] != q.chunks[k])
        {
          if (!nBad++)
            firstChunk = (unsigned) k;
          lastChunk = (unsigned) k;
        }
      Say("    block '%s' (%u bytes): %u of %u pieces differ, data offsets 0x%X - 0x%X",
          p.name.c_str(), p.size, nBad, (unsigned) p.chunks.size(), firstChunk * kChunk, (lastChunk + 1) * kChunk - 1);
    }
    return false;
  }

  void Finish(bool ok)
  {
    Say(ok ? "RESULT: PASS - every run gave the same states." : "RESULT: FAIL - see the differences above.");
    Say("Report: %s", Path(".txt").c_str());
    if (s_report)
    {
      fclose(s_report);
      s_report = nullptr;
    }
    s_phase = PH_DONE;
    s_on = false;
    s_clockOn = false;
    s_inputs.clear();
    s_inputs.shrink_to_fit();
    s_state0.clear();
    s_state0.shrink_to_fit();
  }

  void Abort()
  {
    Finish(false);
  }

  void OpenReport()
  {
    if (!s_report)
      s_report = fopen(Path(".txt").c_str(), "w");
  }

  // Load the first state and take checkpoint 0 of this pass
  bool BeginReplay(Run &run, const char *name)
  {
    run.name = name;
    run.checks.clear();
    s_idx = 0;
    if (!s_setup.load(s_state0))
    {
      Say("ERROR: could not load the first state. Test stopped.");
      return false;
    }
    Say("%s: playing %d recorded frames...", name, s_setup.frames);
    return TakeCheck(run);
  }

  void ReportTest()
  {
    Say("---- %s: %d frames, a checkpoint every %d frames ----", s_setup.game.c_str(), s_setup.frames, s_setup.every);
    const bool a = Compare(s_live, s_replay[0]);
    const bool b = Compare(s_replay[0], s_replay[1]);
    if (!b)
      Say("  -> two replays of the same inputs differ: something outside the emulated machine changes the result (threads, the PC's clock, memory that is not reset).");
    else if (!a)
      Say("  -> the replays agree with each other but not with the live run: the save state does not hold everything, or the inputs were not recorded completely.");
    Finish(a && b);
  }

  void ReportVerify()
  {
    Say("---- %s (verify): %d frames, a checkpoint every %d frames ----", s_setup.game.c_str(), s_setup.frames, s_setup.every);
    const bool a = Compare(s_live, s_replay[0]);
    if (!a)
      Say("  -> this process did not repeat the recorded run: something that is not in the save state differs between processes / PCs.");
    Finish(a);
  }

  unsigned CountGameInputs(CInputs *inputs)
  {
    unsigned n = 0;
    for (unsigned i = 0; i < inputs->Count(); i++)
      if (!(*inputs)[i]->IsUIInput())
        n++;
    return n * 2;
  }
}

namespace DetTest
{
  void Start(const Setup &setup)
  {
    s_setup = setup;
    if (setup.mode == MODE_OFF || !setup.save || !setup.load)
      return;
    if (s_setup.frames < 1)
      s_setup.frames = 1;
    if (s_setup.every < 1)
      s_setup.every = 1;
    s_on = true;
    s_frame = 0;
    s_live = Run();
    s_live.name = setup.mode == MODE_VERIFY ? "recorded run" : "live run";
    s_verifyLoaded = false;
    if (setup.mode == MODE_TEST)
    {
      s_phase = PH_WAIT;
      s_passes = 2;
      if (s_setup.startFrame > 0)
        Say("Test of '%s': starts at frame %d, records %d frames.", s_setup.game.c_str(), s_setup.startFrame, s_setup.frames);
      else
        Say("Test of '%s': press HOME to start; records %d frames (%d s) from there.", s_setup.game.c_str(), s_setup.frames, s_setup.frames / 60);
    }
    else
    {
      s_phase = PH_REPLAY;
      s_passes = 1;
    }
  }

  bool On()
  {
    return s_on;
  }

  void BeforeFrame(CInputs *inputs)
  {
    if (!s_on)
      return;

    // Verify: the files are read and the state is loaded before the first frame
    if (s_setup.mode == MODE_VERIFY && !s_verifyLoaded)
    {
      s_verifyLoaded = true;
      OpenReport();
      if (!ReadFile(Path(".st"), s_state0) || !ReadInputs() || !ReadHashes(s_live))
      {
        Say("ERROR: could not read %s / .inp / .hsh (run -dettest first). Verify stopped.", Path(".st").c_str());
        Abort();
        return;
      }
      if (s_numInputs != CountGameInputs(inputs))
      {
        Say("ERROR: the recorded inputs are from another version of Supermodel (%u values per frame, this one has %u). Verify stopped.", s_numInputs, CountGameInputs(inputs));
        Abort();
        return;
      }
      s_clockOn = true;
      s_pass = 1;
      if (!BeginReplay(s_replay[0], "this process"))
      {
        Abort();
        return;
      }
    }

    if (s_phase == PH_LIVE)
    {
      if (s_inputs.empty())
      {
        s_numInputs = CountGameInputs(inputs);
        s_inputs.resize((size_t) s_numInputs * s_setup.frames);
      }
      uint16_t *rec = &s_inputs[(size_t) s_idx * s_numInputs];
      for (unsigned i = 0; i < inputs->Count(); i++)
      {
        CInput *in = (*inputs)[i].get();
        if (in->IsUIInput())
          continue;
        *rec++ = in->NetValue();   // (a gun's trigger: with its off-screen bit)
        *rec++ = in->prevValue;
      }
    }
    else if (s_phase == PH_REPLAY)
    {
      const uint16_t *rec = &s_inputs[(size_t) s_idx * s_numInputs];
      for (unsigned i = 0; i < inputs->Count(); i++)
      {
        CInput *in = (*inputs)[i].get();
        if (in->IsUIInput())
          continue;
        const uint16_t v = *rec++;
        in->SetNetValue(v, *rec++);
      }
    }
  }

  void AfterFrame(bool triggerKey)
  {
    if (!s_on)
      return;
    s_frame++;

    if (s_phase == PH_WAIT)
    {
      if (s_setup.startFrame > 0 ? s_frame < s_setup.startFrame : !triggerKey)
        return;
      OpenReport();
      s_idx = 0;
      s_inputs.clear();
      s_clockBase = (int64_t) DetTest::LocalNow();
      s_clockOn = true;
      if (!s_setup.save(s_state0) || !WriteFile(Path(".st"), s_state0.data(), s_state0.size()))
      {
        Say("ERROR: could not save the first state to %s. Test stopped.", Path(".st").c_str());
        Abort();
        return;
      }
      if (!TakeCheck(s_live))
      {
        Abort();
        return;
      }
      s_phase = PH_LIVE;
      Say("Started at frame %d: recording %d frames. Play the game now. (state: %u bytes)", s_frame, s_setup.frames, (unsigned) s_state0.size());
      return;
    }

    if (s_phase != PH_LIVE && s_phase != PH_REPLAY)
      return;

    Run &run = s_phase == PH_LIVE ? s_live : s_replay[s_pass - 1];
    s_idx++;
    if (s_idx % s_setup.every == 0 || s_idx == s_setup.frames)
      if (!TakeCheck(run))
      {
        Abort();
        return;
      }
    if (s_idx < s_setup.frames)
      return;

    // The last frame of this run
    if (s_phase == PH_LIVE)
    {
      if (!WriteInputs() || !WriteHashes(s_live))
        Say("WARNING: could not write %s / .hsh (-dettest-verify will not work).", Path(".inp").c_str());
      s_phase = PH_REPLAY;
      s_pass = 1;
      Say("Recording done. The game now plays your inputs again, twice - please wait.");
      if (!BeginReplay(s_replay[0], "replay 1"))
        Abort();
    }
    else if (s_pass < s_passes)
    {
      s_pass++;
      if (!BeginReplay(s_replay[s_pass - 1], "replay 2"))
        Abort();
    }
    else if (s_setup.mode == MODE_VERIFY)
      ReportVerify();
    else
      ReportTest();
  }

  uint64_t HashBytes(const void *p, size_t n)
  {
    return Hash((const uint8_t *) p, n);
  }

  bool HashOfState(const std::vector<char> &st, uint64_t *hash)
  {
    Check c;
    if (!HashState(st, c))
      return false;
    uint64_t h = 0;
    for (const BlockHash &b : c.blocks)
      h = (h ^ b.hash ^ Hash((const uint8_t *) b.name.data(), b.name.size())) * 0x9E3779B97F4A7C15ull + b.size;
    *hash = h;
    return true;
  }

  time_t LocalNow()
  {
    time_t now = time(nullptr);
    struct tm lt = *localtime(&now);
#ifdef _WIN32
    return _mkgmtime(&lt);
#else
    return timegm(&lt);
#endif
  }

  bool Clock(time_t *t)
  {
    if (!s_clockOn)
      return false;
    *t = (time_t) (s_clockBase + s_idx / 60);
    return true;
  }
}
