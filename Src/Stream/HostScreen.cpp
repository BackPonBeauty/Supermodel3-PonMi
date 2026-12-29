/*
 * HostScreen.cpp
 *
 * Netplay, step 2: the host screen. See HostScreen.h.
 */

#include "Protocol.h"   // winsock2.h first (before windows.h)
#include "HostScreen.h"
#include "Secrets.h"
#include "DiscordAuth.h"
#include "Version.h"
#include "Game.h"
#include "Remote/FirebaseMatchingCpp.h"
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <ws2tcpip.h>
#include "Pkgs/imgui/imgui.h"
#include "OSD/SDL/PonUI.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace HostScreen
{
  static const char *kSettingsFile = "Config/NetplayHost.ini";
  static const char *kSpikeSettingsFile = "Config/SpikeoutHost.ini";   // 12/15: the Spikeout host's own settings
  static const int kSeats = 2;                    // one cabinet: 1P and 2P
  static const int kMaxSlots = 8;                 // Spikeout: up to 8 linked cabinets, one process each
  // The controls a hosted cabinet may have for now (step 2: buttons, levers and guns of two players)
  static const uint32_t kTwoPlayerInputs = Game::INPUT_FIGHTING | Game::INPUT_SOCCER | Game::INPUT_JOYSTICK2 |
                                           Game::INPUT_GUN2 | Game::INPUT_ANALOG_GUN2;

  struct HostGame
  {
    std::string name;     // ROM set name (vf2)
    std::string title;
    std::string romFile;
  };

  static bool s_open = false;
  static bool s_loaded = false;
  static bool s_spike = false;                    // 12/15 (owner): the Spikeout FE link host (-spikehost)

  // --- settings ---
  static char s_hostName[StreamProto::kMaxNameLength + 1] = "";

  // 12/15 (owner): the host name is letters and digits only (A-Z, a-z, 0-9)
  static bool NameChar(unsigned int c)
  {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
  }

  // Drops every other character (a name from the ini or from Discord)
  static void KeepNameChars(char *name)
  {
    char *out = name;
    for (const char *p = name; *p; p++)
      if (NameChar((unsigned char) *p))
        *out++ = *p;
    *out = 0;
  }

  // What can be typed into the field
  static int NameCharFilter(ImGuiInputTextCallbackData *data)
  {
    return NameChar(data->EventChar) ? 0 : 1;
  }
  static char s_password[StreamProto::kMaxPasswordLength + 1] = "";   // 12/26 (owner): PASSWORD is off - always empty (public rooms)
  static std::string s_gameName;                  // the chosen game (ROM set name)
  static int  s_netBuffer = 1;                    // frames a client keeps in hand (0 / 1 / 2)
  static bool s_showConsole = false;
  static bool s_discordPost = true;               // the game posts this host's seats to the Discord status channel (DiscordPost)

  // --- 12/15 (owner): the Spikeout FE link host, as the launcher's (PonNvram 3.0.6) MAIN and ONLINE tabs ---
  // 12/25 (owner): STREAM (video to a player without the ROM) and REMOTE are back (they were stopped on 12/16)
  static const char *const kModes[] = { "STREAM", "LOCAL", "BOT", "NETLINK", "REMOTE" };   // REMOTE = the player picks STREAM or NETLINK
  enum { M_STREAM, M_LOCAL, M_BOT, M_NETLINK, M_REMOTE };
  static const char *const kBotChars[] = { "ORIGINAL", "SPIKE", "LINDA", "TENSHIN", "WHITE", "GORN", "ALBERTO", "HIKARU", "FENGLI",
    "RUDOLF", "RAPHAEL", "KITTY", "SHENLONG", "CHAMP", "TSUKA", "BULLET", "CLAY", "JUNIOR", "MINFA" };
  static const char *const kBotFills[] = { "NO BOT", "ORIGINAL", "SPIKE", "LINDA", "WHITE", "TENSHIN", "GORN", "ALBERTO", "HIKARU", "FENGLI",
    "RUDOLF", "RAPHAEL", "KITTY", "SHENLONG", "CHAMP", "TSUKA", "BULLET", "CLAY", "JUNIOR", "MINFA" };
  static const int kBotCharN = (int) (sizeof(kBotChars) / sizeof(kBotChars[0])), kBotFillN = (int) (sizeof(kBotFills) / sizeof(kBotFills[0]));
  static const char *const kRoutes[] = { "FRONT MALL", "BACK MALL", "FRONT SHIP", "BACK SHIP" };
  static const char *const kRoutes2[] = { "OTHER SIDE", "TOY SHOP" };
  static const char *const kRoutes3[] = { "COURTYARD", "DIRECT" };
  static const char *const kCodecs[] = { "H264", "H265" };
  static const char *const kEncoders[] = { "AUTO", "NVENC", "FFMPEG" };
  static const char *const kLinkCounts[] = { "1", "2", "3", "4", "5", "6", "7", "8" };
  static int  s_links = 3;                         // index: 3 = 4 links
  static int  s_mode[kMaxSlots + 1] = { M_NETLINK, M_NETLINK, M_NETLINK, M_NETLINK, M_NETLINK, M_NETLINK, M_NETLINK, M_NETLINK, M_NETLINK };   // kModes
  static int  s_botChar[kMaxSlots + 1] = {};       // kBotChars (a BOT slot)
  static int  s_botFill[kMaxSlots + 1] = {};       // kBotFills (a STREAM / NETLINK / REMOTE slot while nobody plays it)
  static int  s_route = 0, s_route2 = 0, s_route3 = 1;
  static bool s_botGate = true;                    // BOT OPENS GATE
  static bool s_botRandom = true;                  // BOT RANDOM CHAR
  static bool s_headless = false;                  // HEADLESS BOT/NL
  static bool s_builtIn = true;                    // 12/27 BUILT-IN BOTS: the BOT slots at the end run inside slot 1 (Model3/SpikeoutSolo.inl)
  static bool s_botContinue = true;                // BOT CONTINUE: a beaten built-in bot continues, or leaves the game
  static bool s_standalone = true;                 // 12/27 (owner) STANDALONE: every cabinet runs this very program in this folder, no 01-08 needed
  static bool s_minimize = true;                   // MINIMIZE STREAM
  static int  s_codec = 0, s_encoder = 0;

  // --- 12/26 (owner): the launcher's DEVELOP tab (PonNvram): the game options, the same on every cabinet. Same keys, values
  // and defaults as there. Not here: ARENA, MULTI RUN, FRIENDLY ATTACK, HIT SPHERES and the logs ---
  struct DevOption
  {
    const char *label;
    const char *key;                    // the cabinet's setting, and the name in this screen's settings file
    std::vector<std::string> shown;     // empty: OFF / ON
    std::vector<std::string> stored;    // empty: OFF / ON = 0 / 1
    int value;                          // index
  };

  // from, from + step, ... as "1.0" (count values), after an optional first item
  static std::vector<std::string> Numbers(double from, double step, int count, const char *first = nullptr)
  {
    std::vector<std::string> out;
    if (first)
      out.push_back(first);
    for (int i = 0; i < count; i++)
    {
      char s[16];
      snprintf(s, sizeof(s), "%.1f", from + step * i);
      out.push_back(s);
    }
    return out;
  }

  static std::vector<DevOption> s_dev = {
    { "SPIKE JR",                  "SpikeJr",             {}, {}, 0 },
    { "ELECTRIC THUNDER",          "InfiniteSpecial",     {}, {}, 0 },
    { "GREAT TYPHOON",             "GreatTyphoon",        {}, {}, 1 },
    { "FLAMING KOMA (KNOCK UP)",   "EnemyKnockMulY",      Numbers(0.1, 0.1, 20), Numbers(0.1, 0.1, 20), 9 },
    { "FLAMING KOMA (KNOCK SIDE)", "EnemyKnockMulXZ",     Numbers(0.1, 0.1, 20), Numbers(0.1, 0.1, 20), 9 },
    { "MOON SOMERSAULT",           "EnemyBounceMul",      Numbers(1.0, 0.1, 11), Numbers(1.0, 0.1, 11), 0 },
    { "MOON SOMERSAULT (CHEST)",   "EnemyBounceMulChest", Numbers(1.0, 0.5, 19, "AUTO"), Numbers(1.0, 0.5, 19, "0"), 0 },
    { "PLAYER JUMP",               "PlayerJumpMul",       Numbers(1.0, 0.5, 11), Numbers(1.0, 0.5, 11), 0 },
    { "BALLERINA THROW (NORAH)",   "NorahBallerina",      {}, {}, 1 },
    { "FISH POSE (TIMER STOP)",    "TimerStop",           {}, {}, 0 },
    { "FIRST AID CROSS",           "LifeUpGreen",         { "RED", "GREEN" }, { "0", "1" }, 1 },
    { "RYUJI ONLY",                "RyujiOnly",           {}, {}, 0 },
    { "SENCHO ONLY",               "SenchoOnly",          {}, {}, 0 },
    { "P1 SUPERNOVA",              "P1Invincible",        {}, {}, 0 },
    { "BOSS HP X1",                "BossHPx1",            {}, {}, 0 },
  };
  static int s_tab = 0;                            // 0 = MAIN, 1 = DEVELOP

  static std::string DevStored(const DevOption &o)
  {
    return o.stored.empty() ? (o.value ? "1" : "0") : o.stored[o.value];
  }

  // Sets an option from the settings file (true = the key is one of these)
  static bool DevLoad(const std::string &key, const std::string &val)
  {
    for (DevOption &o : s_dev)
    {
      if (key != o.key)
        continue;
      if (o.stored.empty())
        o.value = atoi(val.c_str()) != 0 ? 1 : 0;
      else
        for (size_t i = 0; i < o.stored.size(); i++)
          if (val == o.stored[i])
            o.value = (int) i;
      return true;
    }
    return false;
  }

  // RYUJI ONLY / SENCHO ONLY: one ON turns the other OFF
  static void DevExclusive(const char *changed)
  {
    const char *other = strcmp(changed, "RyujiOnly") == 0 ? "SenchoOnly" : strcmp(changed, "SenchoOnly") == 0 ? "RyujiOnly" : nullptr;
    if (!other)
      return;
    for (const DevOption &o : s_dev)
      if (strcmp(o.key, changed) == 0 && !o.value)
        return;
    for (DevOption &o : s_dev)
      if (strcmp(o.key, other) == 0)
        o.value = 0;
  }

  static bool Streamed(int mode)
  {
    return mode == M_STREAM || mode == M_NETLINK || mode == M_REMOTE;
  }

  // --- games ---
  static std::vector<HostGame> s_games;
  static std::vector<std::string> s_gameTitles;
  static int s_gameIdx = 0;
  static std::string s_romDir;
  static size_t s_gamesSeen = 0;

  // --- the running game (child process) ---
  static HANDLE s_job = nullptr;                  // the child dies with us, whatever happens
  // the game: [1] (netplay); Spikeout: [1..N], one per linked cabinet
  static HANDLE s_proc[kMaxSlots + 1] = {};
  static DWORD  s_procPid[kMaxSlots + 1] = {};
  static bool   s_started = false;                // something was started and has not all ended yet
  static int    s_runLinks = 0;                   // Spikeout: the links started
  static int    s_runMode[kMaxSlots + 1] = {};    // Spikeout: each slot's mode when started
  static uint64_t s_stopDeadline = 0;             // != 0: asked to close; ended by force at this time
  static std::string s_status;
  static ImU32 s_statusCol = PonUI::cDim;

  // --- Discord: only a member of the server may host ---
  enum class Member { Unknown, Checking, Yes, No, Unavailable };
  static std::atomic<Member> s_member{Member::Unknown};
  static std::mutex s_memberLock;
  static std::string s_memberName;

  static void SetStatus(const std::string &text, ImU32 col = PonUI::cDim)
  {
    s_status = text;
    s_statusCol = col;
  }

  static void Load()
  {
    if (s_loaded)
      return;
    s_loaded = true;
    std::ifstream ifs(s_spike ? kSpikeSettingsFile : kSettingsFile);
    std::string line;
    while (std::getline(ifs, line))
    {
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      size_t eq = line.find('=');
      if (eq == std::string::npos || line[0] == ';')
        continue;
      std::string key = line.substr(0, eq), val = line.substr(eq + 1);
      while (!key.empty() && key.back() == ' ') key.pop_back();
      while (!val.empty() && val.front() == ' ') val.erase(0, 1);
      if (key == "HostName")        { snprintf(s_hostName, sizeof(s_hostName), "%s", val.c_str()); KeepNameChars(s_hostName); }
      else if (key == "Game")         s_gameName = val;
      else if (key == "NetBuffer")    s_netBuffer = std::clamp(atoi(val.c_str()), 0, 2);
      else if (key == "ShowConsole")  s_showConsole = atoi(val.c_str()) != 0;
      else if (key == "DiscordPost")  s_discordPost = atoi(val.c_str()) != 0;
      else if (key == "Links")        s_links = std::clamp(atoi(val.c_str()), 1, kMaxSlots) - 1;
      else if (key == "AIRoute")      s_route = std::clamp(atoi(val.c_str()), 0, 3);
      else if (key == "AIRoute2")     s_route2 = std::clamp(atoi(val.c_str()), 0, 1);
      else if (key == "AIRoute3")     s_route3 = std::clamp(atoi(val.c_str()), 0, 1);
      else if (key == "BotCanOpenGate")    s_botGate = atoi(val.c_str()) != 0;
      else if (key == "BotRandomContinue") s_botRandom = atoi(val.c_str()) != 0;
      else if (key == "BotHeadless")       s_headless = atoi(val.c_str()) != 0;
      else if (key == "BuiltInBots")       s_builtIn = atoi(val.c_str()) != 0;
      else if (key == "BotContinue")       s_botContinue = atoi(val.c_str()) != 0;
      else if (key == "Standalone")        s_standalone = atoi(val.c_str()) != 0;
      else if (key == "StreamMinimized")   s_minimize = atoi(val.c_str()) != 0;
      else if (key == "Codec")        s_codec = val == "H265" ? 1 : 0;
      else if (key == "VideoEncoder") s_encoder = val == "NVENC" ? 1 : val == "FFMPEG" ? 2 : 0;
      else if (!DevLoad(key, val))
      {
        auto pick = [&](const char *name, int *arr, const char *const *items, int count) {
          const size_t n = strlen(name);
          if (key.compare(0, n, name) != 0 || key.size() != n + 1 || key[n] < '1' || key[n] > '8')
            return false;
          for (int k = 0; k < count; k++)
            if (val == items[k])
              arr[key[n] - '0'] = k;
          return true;
        };
        if (!pick("Mode", s_mode, kModes, 5) && !pick("BotChar", s_botChar, kBotChars, kBotCharN))
          pick("BotFill", s_botFill, kBotFills, kBotFillN);
      }
    }
  }

  // (the room password is not saved: it stays in memory, as in the lobby)
  static void Save()
  {
    std::ofstream ofs(s_spike ? kSpikeSettingsFile : kSettingsFile, std::ios::trunc);
    if (!ofs.is_open())
      return;
    if (s_spike)
    {
      ofs << "; Spikeout FE link host settings (supermodel.exe -spikehost)\n";
      ofs << "HostName = " << s_hostName << "\n";
      ofs << "Links = " << s_links + 1 << "\n";
      for (int i = 1; i <= kMaxSlots; i++)
        ofs << "Mode" << i << " = " << kModes[s_mode[i]] << "\nBotChar" << i << " = " << kBotChars[s_botChar[i]]
            << "\nBotFill" << i << " = " << kBotFills[s_botFill[i]] << "\n";
      ofs << "AIRoute = " << s_route << "\nAIRoute2 = " << s_route2 << "\nAIRoute3 = " << s_route3 << "\n";
      ofs << "BotCanOpenGate = " << (s_botGate ? 1 : 0) << "\nBotRandomContinue = " << (s_botRandom ? 1 : 0) << "\n";
      ofs << "BuiltInBots = " << (s_builtIn ? 1 : 0) << "\nBotContinue = " << (s_botContinue ? 1 : 0) << "\nStandalone = " << (s_standalone ? 1 : 0) << "\n";
      ofs << "BotHeadless = " << (s_headless ? 1 : 0) << "\nStreamMinimized = " << (s_minimize ? 1 : 0) << "\n";
      ofs << "Codec = " << kCodecs[s_codec] << "\nVideoEncoder = " << kEncoders[s_encoder] << "\n";
      ofs << "NetBuffer = " << s_netBuffer << "\n";
      ofs << "ShowConsole = " << (s_showConsole ? 1 : 0) << "\n";
      ofs << "DiscordPost = " << (s_discordPost ? 1 : 0) << "\n";
      for (const DevOption &o : s_dev)
        ofs << o.key << " = " << DevStored(o) << "\n";
      return;
    }
    ofs << "; Netplay host screen settings (supermodel.exe -host)\n";
    ofs << "HostName = " << s_hostName << "\n";
    ofs << "Game = " << s_gameName << "\n";
    ofs << "NetBuffer = " << s_netBuffer << "\n";
    ofs << "ShowConsole = " << (s_showConsole ? 1 : 0) << "\n";
    ofs << "DiscordPost = " << (s_discordPost ? 1 : 0) << "\n";
  }

  void SetGames(const std::map<std::string, Game> &games, const std::string &romDir)
  {
    if (romDir == s_romDir && games.size() == s_gamesSeen)
      return;
    s_romDir = romDir;
    s_gamesSeen = games.size();
    s_games.clear();
    s_gameTitles.clear();
    for (const auto &it : games)
    {
      const Game &g = it.second;
      if (!(g.inputs & kTwoPlayerInputs) || g.netboard_present)
        continue;
      std::error_code ec;
      const std::filesystem::path rom = std::filesystem::path(romDir) / (g.name + ".zip");
      if (romDir.empty() || !std::filesystem::exists(rom, ec))
        continue;
      HostGame h;
      h.name = g.name;
      h.title = g.title;
      h.romFile = rom.string();
      s_games.push_back(h);
    }
    std::sort(s_games.begin(), s_games.end(), [](const HostGame &a, const HostGame &b) { return a.title != b.title ? a.title < b.title : a.name < b.name; });
    s_gameIdx = 0;
    for (size_t i = 0; i < s_games.size(); i++)
    {
      s_gameTitles.push_back(s_games[i].title + " (" + s_games[i].name + ")");
      if (s_games[i].name == s_gameName)
        s_gameIdx = (int) i;
    }
  }

  // ---- the child process ----

  // true while any started process runs (Spikeout: any cabinet; one closed by hand is only reported)
  static bool Running()
  {
    if (!s_started)
      return false;
    const bool asked = s_stopDeadline != 0;
    bool any = false;
    for (int i = 1; i <= kMaxSlots; i++)
    {
      if (!s_proc[i])
        continue;
      if (WaitForSingleObject(s_proc[i], 0) == WAIT_TIMEOUT)
      {
        any = true;
        continue;
      }
      DWORD code = 0;
      GetExitCodeProcess(s_proc[i], &code);
      CloseHandle(s_proc[i]);
      s_proc[i] = nullptr;
      s_procPid[i] = 0;
      if (!asked)
      {
        if (s_spike)
          SetStatus("SLOT " + std::to_string(i) + " closed by itself (exit code " + std::to_string((long long) code) + ").", PonUI::cWarn);
        else
          SetStatus("The game closed by itself (exit code " + std::to_string((long long) code) + ").", PonUI::cWarn);
      }
    }
    if (any)
      return true;
    s_started = false;
    s_stopDeadline = 0;
    if (asked)
      SetStatus("Stopped.");
    return false;
  }

  static void TerminateAll()
  {
    for (int i = 1; i <= kMaxSlots; i++)
      if (s_proc[i])
        TerminateProcess(s_proc[i], 1);
  }

  static void EnsureJob()
  {
    if (s_job)
      return;
    s_job = CreateJobObjectA(nullptr, nullptr);
    if (s_job)
    {
      JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
      info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
      SetInformationJobObject(s_job, JobObjectExtendedLimitInformation, &info, sizeof(info));
    }
  }

  // Starts one process into s_proc[slot]: true, or why it did not start
  static bool StartProcess(int slot, const std::string &cmd, const char *dir, std::string &why)
  {
    EnsureJob();
    char login[MAX_PATH] = {};   // 12/29: the cabinets start with this screen's login (Main.cpp RequireDiscordLogin)
    if (GetFullPathNameA("Config/DiscordLogin.ini", MAX_PATH, login, nullptr))
      SetEnvironmentVariableA("PONMI_LOGIN_FILE", login);
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::vector<char> line(cmd.begin(), cmd.end());
    line.push_back('\0');
    const DWORD flags = CREATE_SUSPENDED | (s_showConsole ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW);
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, flags, nullptr, dir, &si, &pi))
    {
      why = "error " + std::to_string((long long) GetLastError());
      return false;
    }
    if (s_job)
      AssignProcessToJobObject(s_job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    s_proc[slot] = pi.hProcess;
    s_procPid[slot] = pi.dwProcessId;
    s_started = true;
    return true;
  }

  // What may go inside a quoted command line argument
  static std::string Clean(const char *text)
  {
    std::string out;
    for (const char *p = text; *p; p++)
      if (*p != '"' && *p != '\\' && (unsigned char) *p >= 0x20)
        out += *p;
    return out;
  }

  static void StartGame()
  {
    if (Running() || s_games.empty())
      return;
    const HostGame &g = s_games[s_gameIdx];
    char exe[MAX_PATH] = {};
    if (!GetModuleFileNameA(nullptr, exe, MAX_PATH))
    {
      SetStatus("Could not find this program's own path.", PonUI::cError);
      return;
    }
    // The game's settings go on the command line (-set=Key=Value): the ini files are not touched
    std::string cmd = std::string("\"") + exe + "\" \"" + g.romFile + "\"";
    cmd += " -set=NetplayHost=1";
    cmd += " -set=NetplaySeats=" + std::to_string(kSeats);
    cmd += " -set=NetlinkBuffer=" + std::to_string(s_netBuffer);
    cmd += std::string(" -set=DiscordPost=") + (s_discordPost ? "1" : "0");   // on: posted (the game's own -1 = by slot is not used here)
    cmd += " \"-set=ServerName=" + Clean(s_hostName) + "\"";
    cmd += " \"-set=StreamPassword=" + Clean(s_password) + "\"";   // (12/26: always empty, whatever the ini has)

    std::string why;
    if (!StartProcess(1, cmd, nullptr, why))
    {
      SetStatus("Could not start the game (" + why + ").", PonUI::cError);
      return;
    }
    s_stopDeadline = 0;
    s_gameName = g.name;
    Save();
    SetStatus("Started " + g.title + ".", PonUI::cOk);
  }

  static BOOL CALLBACK CloseWindowsOfPid(HWND wnd, LPARAM pid)
  {
    DWORD owner = 0;
    GetWindowThreadProcessId(wnd, &owner);
    if (owner == (DWORD) pid)
      PostMessageA(wnd, WM_CLOSE, 0, 0);
    return TRUE;
  }

  // Ask the game to close (it leaves the lobby and closes its ports itself); by force after 5 s
  static void StopGame()
  {
    if (!Running() || s_stopDeadline)
      return;
    for (int i = 1; i <= kMaxSlots; i++)
      if (s_proc[i])
        EnumWindows(CloseWindowsOfPid, (LPARAM) s_procPid[i]);
    s_stopDeadline = GetTickCount64() + (s_spike ? 8000 : 5000);   // (the launcher gives the cabinets 8 s)
    SetStatus("Stopping...");
  }

  static void StopGameNow()
  {
    if (!s_started)
      return;
    for (int i = 1; i <= kMaxSlots; i++)
      if (s_proc[i])
        EnumWindows(CloseWindowsOfPid, (LPARAM) s_procPid[i]);
    const uint64_t deadline = GetTickCount64() + 5000;
    for (int i = 1; i <= kMaxSlots; i++)
    {
      if (!s_proc[i])
        continue;
      const uint64_t now = GetTickCount64();
      if (WaitForSingleObject(s_proc[i], now < deadline ? (DWORD) (deadline - now) : 0) == WAIT_TIMEOUT)
        TerminateProcess(s_proc[i], 1);
      CloseHandle(s_proc[i]);
      s_proc[i] = nullptr;
      s_procPid[i] = 0;
    }
    s_started = false;
    s_stopDeadline = 0;
  }

  // ---- 12/15 (owner): the Spikeout FE link host - the launcher's LUNCH (PonNvram 3.0.6 NodeLauncher.Start) ----

  static const char *kSpikeGame = "spikeofe";
  static const int kSatelliteWatchPort = 55034;

  // The PonMi folder: the one above this program's folder (bin64\PonMi\00\supermodel.exe -> bin64\PonMi)
  static std::filesystem::path PonMiRoot()
  {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    return std::filesystem::path(exe).parent_path().parent_path();
  }

  static std::filesystem::path OwnExe()
  {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    return std::filesystem::path(exe);
  }

  // How many cabinets really run: up to the last slot that is not a BOT, the BOTs after it are slot 1's
  static int RealNodes(int n)
  {
    int r = n;
    if (s_builtIn)
      while (r > 1 && s_mode[r] == M_BOT)
        r--;
    return r;
  }

  static std::filesystem::path NodeDir(int slot)
  {
    if (s_standalone)
      return OwnExe().parent_path();
    char d[4];
    snprintf(d, sizeof(d), "%02d", slot);
    return PonMiRoot() / d;
  }

  // the slots (1..8) whose supermodel.exe runs now, as a bit mask (bit i = slot i);
  // this host itself is not counted (12/17: the host started from 01 blocked SLOT 1)
  static int RunningNodes()
  {
    std::string exes[kMaxSlots + 1];
    for (int i = 1; i <= kMaxSlots; i++)
    {
      std::error_code ec;
      exes[i] = std::filesystem::weakly_canonical(NodeDir(i) / "supermodel.exe", ec).string();
    }
    int mask = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
      return 0;
    PROCESSENTRY32 pe = {};
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32First(snap, &pe); ok; ok = Process32Next(snap, &pe))
    {
      if (_stricmp(pe.szExeFile, "supermodel.exe") != 0 || pe.th32ProcessID == GetCurrentProcessId())
        continue;
      HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
      if (!p)
        continue;
      char path[MAX_PATH] = {};
      DWORD len = MAX_PATH;
      if (QueryFullProcessImageNameA(p, 0, path, &len))
        for (int i = 1; i <= kMaxSlots; i++)
          if (_stricmp(path, exes[i].c_str()) == 0)
            mask |= 1 << i;
      CloseHandle(p);
    }
    CloseHandle(snap);
    return mask;
  }

  // ---- the COMM ID in a slot's NVRAM (the launcher's NvramFile): LINKS 1 -> SINGLE, 2+ -> 01 MASTER, the rest SLAVE ----
  // spikeofe.nv: Supermodel blocks; "93C46" holds the 128-byte settings (16-bit words, byte-swapped): "M3SEGA",
  // CRC-16 (0x1021, init 0) at +6 over +0x0C..+0x45, comm id at +0x1E, copy B at +0x46; a spare copy in "Backup RAM"
  // at +0x1E020 (one 16-bit word per 32-bit slot, bytes 2-3).
  static long FindBlockData(const std::vector<uint8_t> &f, const char *name)
  {
    size_t pos = 0;
    while (pos + 12 <= f.size())
    {
      int32_t size, nlen, clen;
      memcpy(&size, &f[pos], 4);
      memcpy(&nlen, &f[pos + 4], 4);
      memcpy(&clen, &f[pos + 8], 4);
      if (size < 12 || nlen < 1 || clen < 0 || nlen > 1025 || clen > 1025 || pos + 12 + nlen > f.size())
        return -1;
      if (std::string((const char *) &f[pos + 12], nlen - 1) == name)
        return (long) (pos + 12 + nlen + clen);
      pos += size;
    }
    return -1;
  }

  static int NvCrc16(const uint8_t *data, int len)
  {
    int c = 0;
    for (int i = 0; i < len; i++)
    {
      c ^= data[i] << 8;
      for (int bit = 0; bit < 8; bit++)
        c = (c & 0x8000) ? ((c << 1) ^ 0x1021) & 0xFFFF : (c << 1) & 0xFFFF;
    }
    return c;
  }

  // "" = already right (or no NVRAM yet: a new cabinet sets itself up), else "01 MASTER" or the problem
  static std::string SetCommId(int slot, int want)
  {
    static const char *const names[] = { "SINGLE", "MASTER", "SLAVE" };
    char tag[4];
    snprintf(tag, sizeof(tag), "%02d", slot);
    const std::filesystem::path file = NodeDir(slot) / "NVRAM" / (std::string(kSpikeGame) + ".nv");
    std::error_code ec;
    if (!std::filesystem::exists(file, ec))
      return "";
    std::vector<uint8_t> f;
    {
      std::ifstream in(file, std::ios::binary);
      f.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const long at = FindBlockData(f, "93C46");
    if (f.empty() || at < 0 || at + 128 > (long) f.size())
      return std::string(tag) + " NO EEPROM";
    uint8_t b[128];
    for (int k = 0; k < 128; k++)
      b[k] = f[at + (k ^ 1)];
    if (memcmp(b, "M3SEGA", 6) != 0)
      return std::string(tag) + " NOT SET UP";
    if (NvCrc16(b + 0x0C, 0x3A) != ((b[6] << 8) | b[7]))
      return std::string(tag) + " BAD CRC";
    if (b[0x1E] == want)
      return "";
    b[0x1E] = (uint8_t) want;
    memcpy(b + 0x46, b + 0x0C, 0x3A);
    const int crc = NvCrc16(b + 0x0C, 0x3A);
    b[6] = (uint8_t) (crc >> 8);
    b[7] = (uint8_t) crc;
    for (int k = 0; k < 128; k++)
      f[at + (k ^ 1)] = b[k];
    const long bk = FindBlockData(f, "Backup RAM");
    const long spare = bk + 0x1E020;
    if (bk >= 0 && spare + 256 <= (long) f.size() && f[spare + 2] == 'M' && f[spare + 3] == '3')
      for (int k = 0; k < 128; k++)
        f[spare + (k / 2) * 4 + 2 + (k & 1)] = b[k];
    // the old file is kept (.bak_<time>), as the launcher does
    SYSTEMTIME t;
    GetLocalTime(&t);
    char stamp[32];
    snprintf(stamp, sizeof(stamp), ".bak_%04d%02d%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    std::filesystem::copy_file(file, file.string() + stamp, std::filesystem::copy_options::skip_existing, ec);
    const std::string tmp = file.string() + ".tmp";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      out.write((const char *) f.data(), (std::streamsize) f.size());
      if (!out)
        return std::string(tag) + " NOT CHANGED (cannot write)";
    }
    if (!MoveFileExA(tmp.c_str(), file.string().c_str(), MOVEFILE_REPLACE_EXISTING))
      return std::string(tag) + " NOT CHANGED (cannot replace)";
    return std::string(tag) + " " + names[want];
  }

  static std::string SetCommIds(int n)
  {
    std::string changed;
    for (int i = 1; i <= n; i++)
    {
      const std::string r = SetCommId(i, n == 1 ? 0 : (i == 1 ? 1 : 2));
      if (!r.empty())
        changed += (changed.empty() ? "" : ", ") + r;
    }
    return changed.empty() ? "" : "NVRAM COMM ID: " + changed;
  }

  // Each cabinet's settings on its command line (-set=Key=Value, as the launcher's WriteNodeSettings writes them
  // into the node's ini; the ini files are not touched). 12/26 (owner): the game options of the DEVELOP tab too.
  // 12/27: n = the players of the link, r = the cabinets that really run (RealNodes)
  static std::string NodeSets(int i, int n, int r, int firstStream)
  {
    const int m = s_mode[i];
    std::string s;
    auto set = [&](const char *key, const std::string &val) { s += std::string(" \"-set=") + key + "=" + val + "\""; };
    set("Network", r == 1 ? "0" : "1");
    set("SimulateNet", "1");
    // a NETLINK / REMOTE player alone: its client follows a link, so it gets one of 2 with nobody in the other place
    const bool alone = n == 1 && (m == M_NETLINK || m == M_REMOTE);
    const bool solo = i == 1 && (r < n || alone);
    set("SoloLink", solo ? std::to_string(alone ? 2 : n) : "0");
    set("SoloNodes", solo && r > 1 ? std::to_string(r) : "0");
    set("SoloJoin", alone ? "0" : "1");
    set("SoloContinue", s_botContinue ? "1" : "0");
    if (solo)
      for (int k = std::max(r + 1, 2); k <= n; k++)
      {
        std::string c = s_botChar[k] ? kBotChars[s_botChar[k]] : "";
        for (char &ch : c)
          ch = (char) tolower((unsigned char) ch);
        set(("SoloChar" + std::to_string(k)).c_str(), c);
      }
    if (s_standalone)
    {
      set("CommId", r > 1 ? (i == 1 ? "1" : "2") : solo ? "1" : "0");
      set("SharedNode", std::to_string(i));
    }
    set("PortIn", std::to_string(1970 + i - 1));
    set("PortOut", i < r ? std::to_string(1970 + i) : "1970");
    set("NetlinkWatchPort", i == 1 && n > 1 ? std::to_string(kSatelliteWatchPort) : "0");
    set("NetlinkWatchOnline", n > 1 && firstStream > 0 ? "1" : "0");
    set("AddressOut", "127.0.0.1");
    set("LinkPlay", std::to_string(i));
    set("ServerName", Clean(s_hostName));
    set("StreamPassword", Clean(s_password));
    set("VSync", "0");
    set("Codec", kCodecs[s_codec]);
    set("VideoEncoder", kEncoders[s_encoder]);
    set("NetlinkBuffer", std::to_string(s_netBuffer));
    set("AIRoute", std::to_string(s_route));
    set("AIRoute2", std::to_string(s_route2));
    set("AIRoute3", std::to_string(s_route3));
    bool allBot = true;
    for (int k = 1; k <= n; k++)
      if (s_mode[k] != M_BOT)
        allBot = false;
    set("BotCanOpenGate", allBot || s_botGate ? "1" : "0");   // all BOT: always on
    set("NetlinkServe", m == M_NETLINK ? "1" : m == M_REMOTE ? "2" : "0");
    set("Headless", s_headless && i != 1 && (m == M_BOT || (m == M_NETLINK && r >= 2)) ? "1" : "0");
    set("StartMinimized", s_minimize && Streamed(m) ? "1" : "0");
    std::string aiChar;
    if (Streamed(m))
    {
      // BOT on the slot: a bot plays it while nobody is connected (and its character)
      if (s_botFill[i] >= 2)   // (0 = NO BOT, 1 = ORIGINAL)
      {
        aiChar = kBotFills[s_botFill[i]];
        for (char &ch : aiChar)
          ch = (char) tolower((unsigned char) ch);
      }
      set("Streaming", "1");
      set("StreamMuteLocal", "1");
      set("AIPlayer", s_botFill[i] != 0 ? "1" : "0");
    }
    else
    {
      if (m == M_BOT && s_botChar[i] != 0)
      {
        std::string c = kBotChars[s_botChar[i]];
        for (char &ch : c)
          ch = (char) tolower((unsigned char) ch);
        aiChar = c;
      }
      set("Streaming", "0");
      set("StreamMuteLocal", "0");
      set("AIPlayer", m == M_BOT ? "1" : "0");
    }
    set("AIChar", aiChar);
    set("AIrandSel", aiChar.empty() && s_botRandom ? "1" : "0");
    set("DiscordPost", i == firstStream && s_discordPost ? "1" : "0");
    for (const DevOption &o : s_dev)
      set(o.key, DevStored(o));
    return s;
  }

  static void StartSpike()
  {
    if (Running())
      return;
    const int n = s_links + 1;
    // check everything before touching anything (the launcher's LN-08)
    std::string problems;
    std::error_code ec;
    const std::filesystem::path rom = std::filesystem::absolute(std::filesystem::path(s_romDir) / (std::string(kSpikeGame) + ".zip"), ec);
    if (s_romDir.empty() || !std::filesystem::exists(rom, ec))
      problems = "Roms\\spikeofe.zip was not found (the ROM folder of the settings screen).";
    const int r = RealNodes(n);
    auto Exe = [](int i) { return s_standalone ? OwnExe() : NodeDir(i) / "supermodel.exe"; };
    for (int i = 1; i <= r && problems.empty(); i++)
    {
      if (!std::filesystem::exists(Exe(i), ec))
        problems = "SLOT " + std::to_string(i) + ": " + (NodeDir(i) / "supermodel.exe").string() + " was not found.";
      else if (!std::filesystem::exists(NodeDir(i) / "Config" / "Supermodel.ini", ec))
        problems = "SLOT " + std::to_string(i) + ": Config\\Supermodel.ini was not found.";
    }
    if (problems.empty() && !s_standalone)
    {
      const int mask = RunningNodes();
      for (int i = 1; i <= r; i++)
        if (mask & (1 << i))
        {
          problems = "SLOT " + std::to_string(i) + " (" + NodeDir(i).filename().string() + ") is running already: close it first.";
          break;
        }
    }
    if (!problems.empty())
    {
      SetStatus(problems, PonUI::cError);
      return;
    }

    const std::string nvram = s_standalone ? std::string() : SetCommIds(r);
    int firstStream = 0;
    for (int i = 1; i <= n && !firstStream; i++)
      if (Streamed(s_mode[i]))
        firstStream = i;
    std::string failed;
    s_runLinks = n;
    for (int i = 1; i <= n; i++)
      s_runMode[i] = s_mode[i];
    for (int i = 1; i <= r; i++)
    {
      const std::filesystem::path dir = NodeDir(i);
      const std::string cmd = "\"" + Exe(i).string() + "\" \"" + rom.string() + "\"" + NodeSets(i, n, r, firstStream) +
                              " -log-level=error -log-output=stdout";
      std::string why;
      if (!StartProcess(i, cmd, dir.string().c_str(), why))
        failed += (failed.empty() ? "" : ", ") + std::string("SLOT ") + std::to_string(i) + " (" + why + ")";
      if (i < r)
        Sleep(200);   // the launcher: 200 ms between the cabinets
    }
    s_stopDeadline = 0;
    Save();
    if (!failed.empty())
      SetStatus("Started, but not " + failed + ".", PonUI::cWarn);
    else
      SetStatus("Running " + std::to_string(n) + (n == 1 ? " cabinet" : " links") + " as " + s_hostName + (s_password[0] ? " (password)." : " (public).") +
                (nvram.empty() ? "" : "  " + nvram), PonUI::cOk);
  }

  // The launcher's KICK: a T_KICK to the seat's session port, accepted only from this PC (SessionServer)
  // ---- 12/15 (owner): who sits in each seat, as the game writes it to the lobby (Firebase) ----
  // The game (a child process) puts each seat's player in this host's lobby entry; while it runs, this screen
  // reads that entry every 5 s. (Only a host the entry-ticket server lets go online is in the lobby: on this PC
  // and the home network alone no name is shown.)
  static std::atomic<bool> s_seatWatch{false};          // the game runs: read the names
  static std::mutex        s_seatLock;
  static std::string       s_seatPlayer[kMaxSlots + 1]; // 1..kMaxSlots (netplay: 1..kSeats); "" = nobody
  static bool              s_seatThreadStarted = false;

  static void SeatThread()
  {
    FirebaseMatchingCpp fb;
    bool signedIn = false;
    std::string hostId;
    uint64_t last = 0;
    for (;;)
    {
      if (!s_seatWatch.load())
      {
        std::lock_guard<std::mutex> lk(s_seatLock);
        for (auto &p : s_seatPlayer)
          p.clear();
        last = 0;
        Sleep(200);
        continue;
      }
      const uint64_t now = GetTickCount64();
      if (last && now - last < 5000)
      {
        Sleep(200);
        continue;
      }
      last = now;
      if (hostId.empty())
      {
        hostId = FirebaseMatchingCpp::GetExternalIp();   // the game's key in the lobby: its public address, '.' -> '-'
        for (char &c : hostId)
          if (c == '.')
            c = '-';
      }
      if (!signedIn)
        signedIn = fb.Initialize();
      std::vector<LobbyHostCpp> hosts;
      if (hostId.empty() || !signedIn || !fb.FetchHosts(hosts))
        continue;
      std::string names[kMaxSlots + 1];
      for (const LobbyHostCpp &h : hosts)
        if (h.key == hostId)
          for (int seat = 1; seat <= kMaxSlots; seat++)
            if (h.slots[seat].present && !h.slots[seat].available)
              names[seat] = h.slots[seat].player;
      std::lock_guard<std::mutex> lk(s_seatLock);
      for (int seat = 1; seat <= kMaxSlots; seat++)
        s_seatPlayer[seat] = s_seatWatch.load() ? names[seat] : std::string();
    }
  }

  static std::string SeatPlayer(int seat)
  {
    std::lock_guard<std::mutex> lk(s_seatLock);
    return s_seatPlayer[seat];
  }

  static void Kick(int seat)
  {
    // 12/15: Winsock was started here only by a new Discord login (DiscordAuth), so with a saved login the socket
    // could not be made and KICK did nothing
    static bool wsa = false;
    if (!wsa)
    {
      WSADATA wd;
      wsa = WSAStartup(MAKEWORD(2, 2), &wd) == 0;
    }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET)
      return;
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    to.sin_port = htons((u_short) (StreamProto::SlotBasePort(seat) + StreamProto::PORT_SESSION));
    StreamProto::Header h;
    StreamProto::FillHeader(h, StreamProto::T_KICK, 0);
    sendto(s, (const char *) &h, sizeof(h), 0, (const sockaddr *) &to, sizeof(to));
    closesocket(s);
  }

  // ---- Discord ----

  static void CheckMemberAsync()
  {
    Member expected = Member::Unknown;
    if (!s_member.compare_exchange_strong(expected, Member::Checking))
      return;
    std::thread([]
    {
      std::string token, name, id;
      Member result = Member::Unavailable;
      if (DiscordAuth::GetAccessToken(token) && !token.empty())
      {
        switch (DiscordAuth::CheckMember(token, name, id))
        {
        case DiscordAuth::Check::Member:    result = Member::Yes; break;
        case DiscordAuth::Check::NotMember: result = Member::No; break;
        default:                            result = Member::Unavailable; break;
        }
      }
      {
        std::lock_guard<std::mutex> lock(s_memberLock);
        s_memberName = name;
      }
      s_member = result;
    }).detach();
  }

  // true = this PC may start a host
  static bool DrawDiscord(float scale)
  {
    if (!DiscordAuth::ClientConfigured() || !DiscordAuth::HostConfigured())
    {
      PonUI::Label("DISCORD IS OFF IN THIS BUILD (NO KEYS): THE HOST IS NOT CHECKED.", ImGui::GetContentRegionAvail().x, PonUI::cDim);
      return true;
    }
    const DiscordAuth::State st = DiscordAuth::GetState();
    if (st != DiscordAuth::State::LoggedIn)
      s_member = Member::Unknown;
    else if (s_member.load() == Member::Unknown)
      CheckMemberAsync();

    const Member m = s_member.load();
    std::string text;
    ImU32 col = PonUI::cDim;
    const char *btn = "LOGIN";
    if (st == DiscordAuth::State::Waiting)
    {
      text = "Waiting for the Discord login in your browser...";
      btn = "CANCEL";
    }
    else if (st != DiscordAuth::State::LoggedIn)
    {
      text = st == DiscordAuth::State::Failed ? DiscordAuth::StateText() : std::string("Please log in with Discord to start a host.");
      col = st == DiscordAuth::State::Failed ? PonUI::cError : PonUI::cWarn;
    }
    else
    {
      btn = m == Member::Unavailable ? "RETRY" : "LOGOUT";
      std::string name;
      {
        std::lock_guard<std::mutex> lock(s_memberLock);
        name = s_memberName;
      }
      if (name.empty())
        name = DiscordAuth::UserName();
      if (m == Member::Yes)              { text = name + "  (server member)"; col = PonUI::cOk; }
      else if (m == Member::No)          { text = name + ": not a member of the Discord server"; col = PonUI::cError; }
      else if (m == Member::Unavailable) { text = "Could not reach Discord. Press RETRY."; col = PonUI::cWarn; }
      else                               { text = "Checking the Discord server membership..."; }
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 16.0f * scale);
    const bool running = Running();
    if (PonUI::SmallButton(btn, st == DiscordAuth::State::LoggedIn ? PonUI::Kind::Normal : PonUI::Kind::Primary, !(running && st == DiscordAuth::State::LoggedIn)))
    {
      if (st == DiscordAuth::State::Waiting)
        DiscordAuth::CancelLogin();
      else if (st != DiscordAuth::State::LoggedIn)
        DiscordAuth::StartLogin();
      else if (m == Member::Unavailable)
        s_member = Member::Unknown;   // checked again next frame
      else
      {
        DiscordAuth::Logout();
        s_member = Member::Unknown;
      }
    }
    if (m == Member::No)
    {
      const std::string invite = StreamSecrets::Get().discordInviteUrl;
      if (!invite.empty())
      {
        ImGui::SameLine(0, 8.0f * scale);
        if (PonUI::SmallButton("INVITE LINK", PonUI::Kind::Primary))
          ShellExecuteA(nullptr, "open", invite.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      }
    }
    return st == DiscordAuth::State::LoggedIn && m == Member::Yes;
  }

  // ---- the screen ----

  void Open(bool spikeout)
  {
    s_spike = spikeout;
    Load();
    s_open = true;
    SetStatus("");
  }

  void Close()
  {
    StopGameNow();
    if (s_open)
      Save();
    s_open = false;
  }

  bool IsOpen()
  {
    return s_open;
  }

  static void Section(const char *name)
  {
    ImGui::Spacing();
    PonUI::Text(name, PonUI::cAccent);
    PonUI::Separator();
  }

  // 12/15 (owner): the Spikeout host's slots: MODE, the BOT's CHAR (BOT) or the BOT while nobody plays (STREAM /
  // NETLINK / REMOTE), the player (from the lobby) and KICK
  static void DrawSpikeSlots(float scale, float labelW, bool running)
  {
    Section("SLOTS");
    s_seatWatch = running && StreamSecrets::HasFirebase();
    if (s_seatWatch.load() && !s_seatThreadStarted)
    {
      s_seatThreadStarted = true;
      std::thread(SeatThread).detach();
    }
    const int n = running ? s_runLinks : s_links + 1;
    const float pillW = 170.0f * scale;
    const float gap = 10.0f * scale;
    const float slotLabelW = 150.0f * scale;
    for (int i = 1; i <= n; i++)
    {
      ImGui::PushID(100 + i);
      char name[16];
      snprintf(name, sizeof(name), "SLOT %d", i);
      PonUI::Label(name, slotLabelW - 8.0f);
      ImGui::SameLine(slotLabelW);
      ImGui::BeginDisabled(running);
      PonUI::PillChoice("##mode", &s_mode[i], kModes, 5, pillW);
      ImGui::SameLine(0, gap);
      const int m = running ? s_runMode[i] : s_mode[i];
      if (m == M_BOT)
        PonUI::PillChoice("##char", &s_botChar[i], kBotChars, kBotCharN, pillW);
      else if (Streamed(m))
        PonUI::PillChoice("##fill", &s_botFill[i], kBotFills, kBotFillN, pillW);
      else
        ImGui::Dummy(ImVec2(pillW, 1));
      ImGui::EndDisabled();
      ImGui::SameLine(0, 2 * gap);
      const float nameX = ImGui::GetCursorPosX();
      const float nameW = 300.0f * scale;
      const std::string player = running && Streamed(m) ? SeatPlayer(i) : std::string();
      if (!player.empty())
      {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(PonUI::cText));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(player.c_str());
        ImGui::PopStyleColor();
      }
      else
      {
        const char *state = !running ? "" : m == M_BOT ? (i > RealNodes(n) ? "(BUILT-IN BOT)" : "(BOT)") : m == M_LOCAL ? "(LOCAL)" : s_proc[i] ? "OPEN TO THE LOBBY" : "(CLOSED)";
        PonUI::Label(state[0] ? state : " ", nameW, running && Streamed(m) && s_proc[i] ? PonUI::cOk : PonUI::cFaint);
      }
      ImGui::SameLine(nameX + nameW + gap);
      if (PonUI::SmallButton("KICK", PonUI::Kind::Stop, running && Streamed(m) && s_proc[i] != nullptr))
      {
        Kick(i);
        SetStatus(std::string("Asked ") + name + " to remove its player.");
      }
      ImGui::PopID();
    }
  }

  Action Draw(float scale)
  {
    Load();
    Action result = Action::None;

    ImGuiIO &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f * scale, 16.0f * scale));
    ImGui::Begin("##HostScreen", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    ImGui::SetWindowFontScale(scale);
    const int sc = PonUI::Scale();
    const float labelW = 200.0f * scale;
    const float fieldW = 360.0f * scale;

    bool running = Running();
    if (running && s_stopDeadline && GetTickCount64() > s_stopDeadline)
    {
      TerminateAll();   // it did not close when asked
      running = Running();
    }

    PonUI::Title(s_spike ? "SPIKEOUT HOST" : "NETPLAY HOST", PonUI::cText, sc + 2);
    ImGui::SameLine(0, 20.0f * scale);
    PonUI::TextF(PonUI::cFaint, "BUILD %lld", StreamVersion::kBuild);
    PonUI::Separator();

    Section("DISCORD");
    const bool mayHost = DrawDiscord(scale);

    // 12/26 (owner): the Spikeout host has the launcher's DEVELOP items on a tab of their own
    if (s_spike)
    {
      static const char *const kTabs[] = { "MAIN", "DEVELOP" };
      ImGui::Spacing();
      PonUI::Tabs("##hosttabs", kTabs, 2, &s_tab);
    }
    if (s_spike && s_tab == 1)
    {
      ImGui::BeginDisabled(running);
      for (DevOption &o : s_dev)
      {
        bool changed;
        if (o.shown.empty())
        {
          bool on = o.value != 0;
          changed = PonUI::Toggle(o.label, &on);
          o.value = on ? 1 : 0;
        }
        else
          changed = PonUI::Choice(o.label, &o.value, o.shown);
        if (changed)
          DevExclusive(o.key);
      }
      ImGui::EndDisabled();
    }
    else
    {
    Section("HOST");
    ImGui::BeginDisabled(running);
    PonUI::Label("HOST NAME", labelW - 8.0f);
    ImGui::SameLine(labelW);
    ImGui::SetNextItemWidth(fieldW);
    ImGui::InputText("##hostname", s_hostName, sizeof(s_hostName), ImGuiInputTextFlags_CallbackCharFilter, NameCharFilter);
    if (!s_hostName[0] && DiscordAuth::GetState() == DiscordAuth::State::LoggedIn && !ImGui::IsItemActive())
    {
      snprintf(s_hostName, sizeof(s_hostName), "%s", DiscordAuth::UserName().c_str());
      KeepNameChars(s_hostName);   // (a Discord name of other characters leaves it empty: then it is typed)
    }
    ImGui::SameLine(0, 12.0f * scale);
    PonUI::Text("(A-Z, 0-9)", PonUI::cFaint);

    // 12/26 (owner): PASSWORD does not work any more: it cannot be typed, every room is public
    ImGui::BeginDisabled(true);
    PonUI::Label("PASSWORD", labelW - 8.0f, PonUI::cFaint);
    ImGui::SameLine(labelW);
    ImGui::SetNextItemWidth(fieldW);
    ImGui::InputText("##roompw", s_password, sizeof(s_password), ImGuiInputTextFlags_Password);
    ImGui::SameLine(0, 12.0f * scale);
    PonUI::Text("(OFF)", PonUI::cFaint);
    ImGui::EndDisabled();

    if (s_spike)
    {
      // the launcher's MAIN and ONLINE tabs (DEVELOP: the other tab)
      PonUI::Choice("LINKS", &s_links, kLinkCounts, kMaxSlots);
      static const char *const kBuffers[] = { "0 (LOWEST LATENCY)", "1", "2 (SMOOTHEST)" };
      PonUI::Choice("NET BUFFER", &s_netBuffer, kBuffers, 3);
      PonUI::Choice("CODEC", &s_codec, kCodecs, 2);
      PonUI::Choice("ENCODER", &s_encoder, kEncoders, 3);
      const float routeW = 260.0f * scale;   // (the route names are long: a wider pill, so they are not shrunk)
      PonUI::Choice("ROUTE", &s_route, kRoutes, 4, routeW);
      PonUI::Choice("ROUTE2", &s_route2, kRoutes2, 2, routeW);
      PonUI::Choice("ROUTE3", &s_route3, kRoutes3, 2, routeW);
      PonUI::Toggle("BOT OPENS GATE", &s_botGate);
      PonUI::Toggle("BOT RANDOM CHAR", &s_botRandom);
      PonUI::Toggle("BUILT-IN BOTS", &s_builtIn);
      if (s_builtIn)
        PonUI::Toggle("BOT CONTINUE", &s_botContinue);
      PonUI::Toggle("STANDALONE", &s_standalone);
      PonUI::Toggle("HEADLESS BOT/NL", &s_headless);
      PonUI::Toggle("MINIMIZE STREAM", &s_minimize);
      PonUI::Toggle("SHOW CONSOLE", &s_showConsole);
      PonUI::Toggle("POST TO DISCORD", &s_discordPost);
      ImGui::EndDisabled();
      DrawSpikeSlots(scale, labelW, running);
    }
    else
    {
    if (s_games.empty())
    {
      PonUI::Label("GAME", labelW - 8.0f);
      ImGui::SameLine(labelW);
      PonUI::Label("NO GAME FOR TWO PLAYERS ON ONE CABINET WAS FOUND IN THE ROM FOLDER.", ImGui::GetContentRegionAvail().x, PonUI::cWarn);
    }
    else
    {
      // 12/15 (owner): the game names are long - the widest pill a row allows (60 %), so they are not shrunk unreadable
      if (PonUI::Choice("GAME", &s_gameIdx, s_gameTitles, ImGui::GetContentRegionAvail().x * 0.6f))
        s_gameName = s_games[s_gameIdx].name;
    }
    static const char *const kBuffers[] = { "0 (LOWEST LATENCY)", "1", "2 (SMOOTHEST)" };
    PonUI::Choice("NET BUFFER", &s_netBuffer, kBuffers, 3);
    PonUI::Toggle("SHOW CONSOLE", &s_showConsole);
    PonUI::Toggle("POST TO DISCORD", &s_discordPost);
    ImGui::EndDisabled();

    Section("SEATS");
    s_seatWatch = running && StreamSecrets::HasFirebase();
    if (s_seatWatch.load() && !s_seatThreadStarted)
    {
      s_seatThreadStarted = true;
      std::thread(SeatThread).detach();
    }
    for (int seat = 1; seat <= kSeats; seat++)
    {
      ImGui::PushID(seat);
      char name[16];
      snprintf(name, sizeof(name), "%dP", seat);
      PonUI::Label(name, labelW - 8.0f);
      ImGui::SameLine(labelW);
      const std::string player = running ? SeatPlayer(seat) : std::string();
      if (!player.empty())
      {
        // the Discord name (any letters: the GUI font, not the pixel font)
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(PonUI::cText));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(player.c_str());
        ImGui::PopStyleColor();
      }
      else
        PonUI::Label(running ? "OPEN TO THE LOBBY" : "(OFF)", fieldW, running ? PonUI::cOk : PonUI::cFaint);
      ImGui::SameLine(labelW + fieldW + 12.0f * scale);
      if (PonUI::SmallButton("KICK", PonUI::Kind::Stop, running))
      {
        Kick(seat);
        SetStatus(std::string("Asked the game to remove the player of ") + name + ".");
      }
      ImGui::PopID();
    }
    }
    }   // (the MAIN tab)

    ImGui::Spacing();
    PonUI::Separator();
    ImGui::Spacing();
    const ImVec2 big(180.0f * scale, 44.0f * scale);
    const bool canStart = !running && mayHost && (s_spike || !s_games.empty()) && s_hostName[0];
    if (PonUI::Button("START", big, PonUI::Kind::Go, canStart))
    {
      if (s_spike)
        StartSpike();
      else
        StartGame();
    }
    ImGui::SameLine(0, 16.0f * scale);
    if (PonUI::Button("STOP", big, PonUI::Kind::Stop, running && !s_stopDeadline))
      StopGame();
    ImGui::SameLine(0, 48.0f * scale);
    if (PonUI::Button("EXIT", big, PonUI::Kind::Normal))
      result = Action::Exit;

    ImGui::Spacing();
    if (!s_status.empty())
      PonUI::Label(s_status.c_str(), ImGui::GetContentRegionAvail().x, s_statusCol);
    else if (!running && !mayHost)
      PonUI::Label("LOG IN WITH DISCORD (SERVER MEMBERS ONLY) TO START A HOST.", ImGui::GetContentRegionAvail().x, PonUI::cFaint);
    else if (!running && !s_hostName[0])
      PonUI::Label("TYPE A HOST NAME TO START.", ImGui::GetContentRegionAvail().x, PonUI::cFaint);

    ImGui::End();
    return result;
  }
}
