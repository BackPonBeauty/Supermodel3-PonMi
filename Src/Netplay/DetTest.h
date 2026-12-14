/*
 * DetTest.h
 *
 * Netplay, step 1: the determinism test. Netplay runs the same game on several PCs from the same
 * save state and the same inputs, so the emulation has to give the same result every time. This
 * test measures that for any game with save states:
 *
 *   -dettest          Play as usual and press HOME (or give a start frame). From there the test
 *                     keeps the save state, records the inputs of every frame and, every few
 *                     frames, the hashes of a save state ("live" run). After the last frame it
 *                     loads the first state again and plays the recorded inputs twice, and
 *                     compares the hashes: live / replay 1 / replay 2.
 *   -dettest-verify   A new process (or another PC with the same exe and ROM) loads the files the
 *                     test wrote, plays the inputs and compares with the recorded hashes.
 *
 * The report (Saves\dettest_<game>.txt, and the console) names the first frame that differs and
 * the save state blocks that differ there.
 *
 * Files, in the Saves folder: dettest_<game>.st (the first state), .inp (inputs), .hsh (hashes of
 * the live run), .txt (report).
 */

#ifndef INCLUDED_NETPLAY_DETTEST_H
#define INCLUDED_NETPLAY_DETTEST_H

#include <cstdint>
#include <ctime>
#include <functional>
#include <string>
#include <vector>

class CInputs;

namespace DetTest
{
  enum Mode { MODE_OFF = 0, MODE_TEST, MODE_VERIFY };

  struct Setup
  {
    Mode mode = MODE_OFF;
    int startFrame = 0;         // MODE_TEST: start at this frame; 0 = when the trigger key is pressed
    int frames = 1800;          // frames recorded
    int every = 30;             // a hash every this many frames
    std::string dir;            // folder of the files (with the trailing separator)
    std::string game;
    // Save the whole machine into mem / load it from mem. Called between frames only.
    std::function<bool(std::vector<char> &mem)> save;
    std::function<bool(const std::vector<char> &mem)> load;
  };

  void Start(const Setup &setup);
  bool On();

  // Right before a frame is emulated (after the inputs were polled): records the inputs, or puts
  // the recorded ones in their place.
  void BeforeFrame(CInputs *inputs);
  // Right after that frame. triggerKey: the start key is down.
  void AfterFrame(bool triggerKey);

  // Shared with netplay (Netplay.h): a fast 64-bit hash, and the hash of a whole save state (the blocks' data;
  // the file header is left out). false = st is not a save state.
  uint64_t HashBytes(const void *p, size_t n);
  bool HashOfState(const std::vector<char> &st, uint64_t *hash);
  // This PC's local time as a time_t to read with gmtime (so that another PC shows the same clock)
  time_t LocalNow();

  // The clock of the machine while a test runs: a time that depends only on the frame number, so
  // that every run sees the same clock
  // (local time, read it with gmtime). false = no test, use the PC's clock.
  bool Clock(time_t *t);
}

#endif  // INCLUDED_NETPLAY_DETTEST_H
