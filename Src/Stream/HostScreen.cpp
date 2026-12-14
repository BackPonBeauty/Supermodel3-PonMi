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
#include <windows.h>
#include <shellapi.h>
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
  static const int kSeats = 2;                    // one cabinet: 1P and 2P
  // The controls a hosted cabinet may have for now (step 2: buttons and levers of two players)
  static const uint32_t kTwoPlayerInputs = Game::INPUT_FIGHTING | Game::INPUT_SOCCER | Game::INPUT_JOYSTICK2;

  struct HostGame
  {
    std::string name;     // ROM set name (vf2)
    std::string title;
    std::string romFile;
  };

  static bool s_open = false;
  static bool s_loaded = false;

  // --- settings ---
  static char s_hostName[StreamProto::kMaxNameLength + 1] = "";
  static char s_password[StreamProto::kMaxPasswordLength + 1] = "";
  static std::string s_gameName;                  // the chosen game (ROM set name)
  static int  s_netBuffer = 1;                    // frames a client keeps in hand (0 / 1 / 2)
  static bool s_showConsole = false;

  // --- games ---
  static std::vector<HostGame> s_games;
  static std::vector<std::string> s_gameTitles;
  static int s_gameIdx = 0;
  static std::string s_romDir;
  static size_t s_gamesSeen = 0;

  // --- the running game (child process) ---
  static HANDLE s_job = nullptr;                  // the child dies with us, whatever happens
  static HANDLE s_process = nullptr;
  static DWORD  s_pid = 0;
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
    std::ifstream ifs(kSettingsFile);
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
      if (key == "HostName")          snprintf(s_hostName, sizeof(s_hostName), "%s", val.c_str());
      else if (key == "Game")         s_gameName = val;
      else if (key == "NetBuffer")    s_netBuffer = std::clamp(atoi(val.c_str()), 0, 2);
      else if (key == "ShowConsole")  s_showConsole = atoi(val.c_str()) != 0;
    }
  }

  // (the room password is not saved: it stays in memory, as in the lobby)
  static void Save()
  {
    std::ofstream ofs(kSettingsFile, std::ios::trunc);
    if (!ofs.is_open())
      return;
    ofs << "; Netplay host screen settings (supermodel.exe -host)\n";
    ofs << "HostName = " << s_hostName << "\n";
    ofs << "Game = " << s_gameName << "\n";
    ofs << "NetBuffer = " << s_netBuffer << "\n";
    ofs << "ShowConsole = " << (s_showConsole ? 1 : 0) << "\n";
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

  static bool Running()
  {
    if (!s_process)
      return false;
    if (WaitForSingleObject(s_process, 0) == WAIT_TIMEOUT)
      return true;
    DWORD code = 0;
    GetExitCodeProcess(s_process, &code);
    CloseHandle(s_process);
    s_process = nullptr;
    s_pid = 0;
    const bool asked = s_stopDeadline != 0;
    s_stopDeadline = 0;
    if (asked)
      SetStatus("Stopped.");
    else
      SetStatus("The game closed by itself (exit code " + std::to_string((long long) code) + ").", PonUI::cWarn);
    return false;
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
    cmd += " \"-set=ServerName=" + Clean(s_hostName) + "\"";
    if (s_password[0])
      cmd += " \"-set=StreamPassword=" + Clean(s_password) + "\"";

    if (!s_job)
    {
      s_job = CreateJobObjectA(nullptr, nullptr);
      if (s_job)
      {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(s_job, JobObjectExtendedLimitInformation, &info, sizeof(info));
      }
    }

    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::vector<char> line(cmd.begin(), cmd.end());
    line.push_back('\0');
    const DWORD flags = CREATE_SUSPENDED | (s_showConsole ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW);
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, flags, nullptr, nullptr, &si, &pi))
    {
      SetStatus("Could not start the game (error " + std::to_string((long long) GetLastError()) + ").", PonUI::cError);
      return;
    }
    if (s_job)
      AssignProcessToJobObject(s_job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    s_process = pi.hProcess;
    s_pid = pi.dwProcessId;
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
    EnumWindows(CloseWindowsOfPid, (LPARAM) s_pid);
    s_stopDeadline = GetTickCount64() + 5000;
    SetStatus("Stopping...");
  }

  static void StopGameNow()
  {
    if (!s_process)
      return;
    if (WaitForSingleObject(s_process, 0) == WAIT_TIMEOUT)
    {
      EnumWindows(CloseWindowsOfPid, (LPARAM) s_pid);
      if (WaitForSingleObject(s_process, 5000) == WAIT_TIMEOUT)
        TerminateProcess(s_process, 1);
    }
    CloseHandle(s_process);
    s_process = nullptr;
    s_pid = 0;
    s_stopDeadline = 0;
  }

  // The launcher's KICK: a T_KICK to the seat's session port, accepted only from this PC (SessionServer)
  static void Kick(int seat)
  {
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

  void Open()
  {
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
      TerminateProcess(s_process, 1);   // it did not close when asked
      running = Running();
    }

    PonUI::Title("NETPLAY HOST", PonUI::cText, sc + 2);
    ImGui::SameLine(0, 20.0f * scale);
    PonUI::TextF(PonUI::cFaint, "BUILD %lld", StreamVersion::kBuild);
    PonUI::Separator();

    Section("DISCORD");
    const bool mayHost = DrawDiscord(scale);

    Section("HOST");
    ImGui::BeginDisabled(running);
    PonUI::Label("HOST NAME", labelW - 8.0f);
    ImGui::SameLine(labelW);
    ImGui::SetNextItemWidth(fieldW);
    ImGui::InputText("##hostname", s_hostName, sizeof(s_hostName));
    if (!s_hostName[0] && DiscordAuth::GetState() == DiscordAuth::State::LoggedIn && !ImGui::IsItemActive())
      snprintf(s_hostName, sizeof(s_hostName), "%s", DiscordAuth::UserName().c_str());

    PonUI::Label("PASSWORD", labelW - 8.0f);
    ImGui::SameLine(labelW);
    ImGui::SetNextItemWidth(fieldW);
    ImGui::InputText("##roompw", s_password, sizeof(s_password), ImGuiInputTextFlags_Password);
    ImGui::SameLine(0, 12.0f * scale);
    PonUI::Text(s_password[0] ? "(PRIVATE ROOM)" : "(EMPTY = PUBLIC ROOM)", PonUI::cFaint);

    if (s_games.empty())
    {
      PonUI::Label("GAME", labelW - 8.0f);
      ImGui::SameLine(labelW);
      PonUI::Label("NO GAME FOR TWO PLAYERS ON ONE CABINET WAS FOUND IN THE ROM FOLDER.", ImGui::GetContentRegionAvail().x, PonUI::cWarn);
    }
    else
    {
      if (PonUI::Choice("GAME", &s_gameIdx, s_gameTitles))
        s_gameName = s_games[s_gameIdx].name;
    }
    static const char *const kBuffers[] = { "0 (LOWEST LATENCY)", "1", "2 (SMOOTHEST)" };
    PonUI::Choice("NET BUFFER", &s_netBuffer, kBuffers, 3);
    PonUI::Toggle("SHOW CONSOLE", &s_showConsole);
    ImGui::EndDisabled();

    Section("SEATS");
    for (int seat = 1; seat <= kSeats; seat++)
    {
      ImGui::PushID(seat);
      char name[16];
      snprintf(name, sizeof(name), "%dP", seat);
      PonUI::Label(name, labelW - 8.0f);
      ImGui::SameLine(labelW);
      // (no room session yet: the game takes players from this PC and the home network only, Netplay/Netplay.h)
      PonUI::Label(running ? "OPEN (HOME NETWORK ONLY)" : "(OFF)", fieldW, running ? PonUI::cOk : PonUI::cFaint);
      ImGui::SameLine(labelW + fieldW + 12.0f * scale);
      if (PonUI::SmallButton("KICK", PonUI::Kind::Stop, running))
      {
        Kick(seat);
        SetStatus(std::string("Asked the game to remove the player of ") + name + ".");
      }
      ImGui::PopID();
    }

    ImGui::Spacing();
    PonUI::Separator();
    ImGui::Spacing();
    const ImVec2 big(180.0f * scale, 44.0f * scale);
    const bool canStart = !running && mayHost && !s_games.empty() && s_hostName[0];
    if (PonUI::Button("START", big, PonUI::Kind::Go, canStart))
      StartGame();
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
