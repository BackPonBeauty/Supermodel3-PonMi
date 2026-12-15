/*
 * Netplay.cpp
 *
 * Netplay, step 2: one cabinet played over the network by input replication. See Netplay.h.
 *
 * Wire (TCP): every message is u8 type, u32 length, payload (little-endian, both ends x86 / x64).
 */

#ifdef _WIN32
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET Sock;
static const Sock kNoSock = INVALID_SOCKET;
static void CloseSock(Sock s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
static const Sock kNoSock = -1;
static void CloseSock(Sock s) { close(s); }
#endif

#include "Netplay.h"
#include "DetTest.h"
#include "Inputs/Inputs.h"
#include "Inputs/Input.h"
#include "OSD/Logger.h"
#include <zlib.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <random>
#include <thread>

namespace Netplay
{
  // (the Spikeout keys of the NETLINK list are not here: a Spikeout link is played through NETLINK)
  const char *const kSettingKeys[] = {
    "PowerPCFrequency", "IdleSkip", "MultiThreaded", "GPUMultiThreaded", "EmulateSound", "EmulateDSB",
    "LegacySoundDSP", "HighLevelGeometrizer", "NetlinkBuffer" };
  const int kSettingKeyCount = (int) (sizeof(kSettingKeys) / sizeof(kSettingKeys[0]));
}

namespace
{
  using Clk = std::chrono::steady_clock;

  const int kProtoVersion = 1;
  const size_t kMaxQueue = 1800;                // messages (~30 s of frames) a slow client may have waiting
  const uint32_t kMaxClientMsg = 4096;          // a client's hello / controls are small
  const uint32_t kMaxHostMsg = 256u << 20;      // a state
  const int kPeerSilenceMs = 15000;             // host: no controls from a client for this long -> dropped
  const int kPeerLoadMs = 180000;               // host: ... while the client has no state yet (it loads the game)
  const int kHostSilenceMs = 15000;             // client: nothing from the host for this long -> ended
  const int kPadEveryMs = 250;                  // client: the controls are sent again at least this often
  const int kResyncEveryMs = 10000;             // client: at most one resync request in this time

  enum Msg : uint8_t
  {
    M_HELLO = 'H',      // C->H  "key=value\n" lines
    M_SETTINGS = 'G',   // H->C  "key=value\n" lines
    M_ERROR = 'E',      // H->C  text: refused
    M_READY = 'R',      // C->H  the game is loaded / our state differs: send a state
    M_STATE = 'S',      // H->C  u32 frame, i64 clock base, u32 n, n * u16 last record, u32 raw size, zlib data
    M_FRAME = 'F',      // H->C  u32 frame, n * u16 record
    M_CHECK = 'C',      // H->C  u32 frame, u64 hash of the state after that frame
    M_PAD = 'I',        // C->H  n * u16: the seat's controls
    M_BYE = 'B',        // H->C  text: over
    M_PING = 'P',       // C->H  u32 our time (ms), i16 our last round trip, i16 our control -> frame average
    M_PONG = 'Q',       // H->C  u32 that time, u8 spectators, u8 seats, per seat: i16 round trip, i16 control -> frame, u8 n, name
    M_NONCE = 'N',      // H->C  u32 nonce: a spectator from the internet shows an entry ticket for it
    M_TICKET = 'T',     // C->H  the ticket (nothing = none)
  };

  const int kPingEveryMs = 1000;                // client: a ping this often
  const int kButtonGiveUpMs = 2000;             // client: a change of the controls that no frame showed in this time is forgotten

  uint32_t NowMs()
  {
    static const auto t0 = std::chrono::steady_clock::now();
    return (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  }

  void Log(const char *fmt, ...)
  {
    char text[512];
    va_list vl;
    va_start(vl, fmt);
    vsnprintf(text, sizeof(text), fmt, vl);
    va_end(vl);
    printf("[Netplay] %s\n", text);
    fflush(stdout);
    InfoLog("[Netplay] %s", text);
  }

  // ---- sockets ----

  void NetInit()
  {
#ifdef _WIN32
    static bool done = false;
    if (!done)
    {
      WSADATA wsa;
      WSAStartup(MAKEWORD(2, 2), &wsa);
      done = true;
    }
#endif
  }

  void NoDelay(Sock s)
  {
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *) &one, sizeof(one));
  }

  bool SendAll(Sock s, const char *p, size_t n)
  {
    while (n)
    {
#ifdef _WIN32
      int k = send(s, p, (int) (n > 0x40000 ? 0x40000 : n), 0);
#else
      int k = (int) send(s, p, n > 0x40000 ? 0x40000 : n, MSG_NOSIGNAL);
#endif
      if (k <= 0)
        return false;
      p += k;
      n -= (size_t) k;
    }
    return true;
  }

  // recv exactly n bytes; gives up when run goes false, the socket closes, or (timeoutMs > 0) the time is up
  bool RecvAll(Sock s, char *p, size_t n, const std::atomic<bool> &run, int timeoutMs)
  {
    const auto t0 = Clk::now();
    while (n)
    {
      fd_set rs;
      FD_ZERO(&rs);
      FD_SET(s, &rs);
      timeval tv = { 0, 200000 };
      int r = select((int) s + 1, &rs, nullptr, nullptr, &tv);
      if (r < 0 || !run.load())
        return false;
      if (r == 0)
      {
        if (timeoutMs > 0 && Clk::now() - t0 > std::chrono::milliseconds(timeoutMs))
          return false;
        continue;
      }
      int k = (int) recv(s, p, (int) (n > 0x40000 ? 0x40000 : n), 0);
      if (k <= 0)
        return false;
      p += k;
      n -= (size_t) k;
    }
    return true;
  }

  std::vector<char> Pack(uint8_t type, const void *p, size_t n)
  {
    std::vector<char> m(5 + n);
    m[0] = (char) type;
    const uint32_t len = (uint32_t) n;
    memcpy(&m[1], &len, 4);
    if (n)
      memcpy(&m[5], p, n);
    return m;
  }

  std::vector<char> Pack(uint8_t type, const std::string &text)
  {
    return Pack(type, text.data(), text.size());
  }

  bool SendMsg(Sock s, uint8_t type, const void *p, size_t n)
  {
    const std::vector<char> m = Pack(type, p, n);
    return SendAll(s, m.data(), m.size());
  }

  bool RecvMsg(Sock s, uint8_t &type, std::vector<char> &body, const std::atomic<bool> &run, int timeoutMs, uint32_t maxSize)
  {
    char head[5];
    if (!RecvAll(s, head, 5, run, timeoutMs))
      return false;
    type = (uint8_t) head[0];
    uint32_t len;
    memcpy(&len, head + 1, 4);
    if (len > maxSize)
      return false;
    body.resize(len);
    return len == 0 || RecvAll(s, body.data(), len, run, timeoutMs);
  }

  // this PC or a private network (10/8, 172.16/12, 192.168/16, 169.254/16)
  bool IsHomeAddress(const sockaddr_in &a)
  {
    const uint32_t ip = ntohl(a.sin_addr.s_addr);
    return (ip >> 24) == 127 || (ip >> 24) == 10 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 || (ip >> 16) == 0xA9FE;
  }

  std::vector<std::pair<std::string, std::string>> ParseLines(const std::string &text)
  {
    std::vector<std::pair<std::string, std::string>> kv;
    size_t p = 0;
    while (p < text.size())
    {
      size_t e = text.find('\n', p);
      if (e == std::string::npos)
        e = text.size();
      const std::string line = text.substr(p, e - p);
      const size_t eq = line.find('=');
      if (eq != std::string::npos && eq > 0)
        kv.emplace_back(line.substr(0, eq), line.substr(eq + 1));
      p = e + 1;
    }
    return kv;
  }

  std::string Value(const std::vector<std::pair<std::string, std::string>> &kv, const char *key)
  {
    for (const auto &p : kv)
      if (p.first == key)
        return p.second;
    return std::string();
  }

  // ---- the game's controls ----

  // Player 1's control and the same control of player 2
  const char *const kPairs[][2] = {
    { "Start1", "Start2" }, { "Coin1", "Coin2" },
    { "JoyUp", "JoyUp2" }, { "JoyDown", "JoyDown2" }, { "JoyLeft", "JoyLeft2" }, { "JoyRight", "JoyRight2" },
    { "Punch", "Punch2" }, { "Kick", "Kick2" }, { "Guard", "Guard2" }, { "Escape", "Escape2" },
    { "ShortPass", "ShortPass2" }, { "LongPass", "LongPass2" }, { "Shoot", "Shoot2" },
    { "GunLeft", "GunLeft2" }, { "GunRight", "GunRight2" }, { "GunUp", "GunUp2" }, { "GunDown", "GunDown2" },
    { "GunX", "GunX2" }, { "GunY", "GunY2" }, { "Trigger", "Trigger2" }, { "Offscreen", "Offscreen2" },
    { "AutoTrigger", "AutoTrigger2" },
    { "AnalogGunLeft", "AnalogGunLeft2" }, { "AnalogGunRight", "AnalogGunRight2" }, { "AnalogGunUp", "AnalogGunUp2" },
    { "AnalogGunDown", "AnalogGunDown2" }, { "AnalogGunX", "AnalogGunX2" }, { "AnalogGunY", "AnalogGunY2" },
    { "AnalogTriggerLeft", "AnalogTriggerLeft2" }, { "AnalogTriggerRight", "AnalogTriggerRight2" },
    { "MagicalLeverUp1", "MagicalLeverUp2" }, { "MagicalLeverDown1", "MagicalLeverDown2" },
    { "MagicalLever1", "MagicalLever2" }, { "MagicalPedal1", "MagicalPedal2" } };
  // The operator's switches: never a player's, the host PC's own controls work them
  const char *const kOperator[] = { "ServiceA", "ServiceB", "TestA", "TestB" };

  std::vector<unsigned> s_rep;                  // the replicated inputs: index into CInputs, in CInputs order
  std::vector<bool> s_seatOwned;                // per replicated input: a seat's control (not the operator's)
  std::vector<int> s_seatSrc;                   // the controls a client sends: positions in s_rep (its player 1 side)
  std::vector<std::string> s_seatSrcId;         // ... and their ids
  std::vector<int> s_seatDst[Netplay::kMaxSeats];   // where they go on the host for each seat: position in s_rep, -1 = nowhere
  std::string s_identity;                       // "ver=..\ngame=..\nexe=..\nrom=..\ninputs=..\n"
  std::string s_idGame, s_idExe, s_idRom;

  std::atomic<uint32_t> s_frame{0};             // the last frame emulated (host: since the start; client: the host's number)
  std::atomic<int64_t> s_clockBase{0};
  std::atomic<bool> s_clockOn{false};
  std::vector<uint16_t> s_last;                 // the record of that frame (the next frame's prevValue)

  int FindRep(CInputs *inputs, const char *id)
  {
    for (size_t i = 0; i < s_rep.size(); i++)
      if (!strcmp((*inputs)[s_rep[i]]->id, id))
        return (int) i;
    return -1;
  }

  // Put a record on the inputs (value, and prevValue = the frame before)
  void ApplyRecord(CInputs *inputs, const std::vector<uint16_t> &rec)
  {
    for (size_t i = 0; i < s_rep.size() && i < rec.size(); i++)
    {
      CInput *in = (*inputs)[s_rep[i]].get();
      in->SetNetValue(rec[i], i < s_last.size() ? s_last[i] : 0);
    }
    s_last = rec;
  }

  std::string HashHex(uint64_t h)
  {
    char buf[20];
    snprintf(buf, sizeof(buf), "%016llx", (unsigned long long) h);
    return buf;
  }

  // ---- host ----

  struct Peer
  {
    Sock sock = kNoSock;
    int seat = 0;
    std::string name, ip;
    std::atomic<bool> alive{true};
    std::atomic<bool> wantState{false};         // asked for a state (new, or out of step)
    bool live = false;                          // game thread: has a state, gets the records
    std::atomic<int> rttMs{-1}, buttonMs{-1};   // as the client's pings say
    std::mutex lock;                            // out, pad, lastPad
    std::condition_variable cv;
    std::deque<std::vector<char>> out;
    std::vector<uint16_t> pad;
    Clk::time_point lastPad = Clk::now();
    std::thread reader, writer;
  };

  Netplay::HostSetup s_hostSetup;
  std::atomic<bool> s_hostOn{false};
  Sock s_listen = kNoSock;
  std::thread s_acceptThread;
  std::mutex s_peersLock;
  std::vector<std::shared_ptr<Peer>> s_peers;

  // "seat 1" / "spectator"
  std::string Who(const Peer &p)
  {
    return p.seat ? "seat " + std::to_string(p.seat) : std::string("spectator");
  }

  Netplay::NetInfo HostInfoNow()
  {
    Netplay::NetInfo info;
    std::lock_guard<std::mutex> lk(s_peersLock);
    for (const auto &p : s_peers)
    {
      if (!p->alive.load())
        continue;
      if (p->seat < 1 || p->seat > Netplay::kMaxSeats)
      {
        info.spectators++;
        continue;
      }
      Netplay::SeatInfo &si = info.seats[p->seat - 1];
      si.name = p->name;
      si.rttMs = p->rttMs.load();
      si.buttonMs = p->buttonMs.load();
    }
    return info;
  }

  void Queue(const std::shared_ptr<Peer> &p, std::vector<char> &&m)
  {
    std::lock_guard<std::mutex> lk(p->lock);
    if (p->out.size() >= kMaxQueue)
    {
      if (p->alive.exchange(false))
        Log("Host: %s (%s) is too far behind: dropped", p->name.c_str(), Who(*p).c_str());
      return;
    }
    p->out.push_back(std::move(m));
    p->cv.notify_one();
  }

  void PeerWriter(std::shared_ptr<Peer> p)
  {
    for (;;)
    {
      std::vector<char> m;
      {
        std::unique_lock<std::mutex> lk(p->lock);
        p->cv.wait_for(lk, std::chrono::milliseconds(200), [&] { return !p->out.empty() || !p->alive.load(); });
        if (p->out.empty())
        {
          if (!p->alive.load())
            break;
          continue;
        }
        m = std::move(p->out.front());
        p->out.pop_front();
      }
      if (!SendAll(p->sock, m.data(), m.size()) || m[0] == (char) M_BYE)
      {
        p->alive = false;
        break;
      }
    }
  }

  void PeerReader(std::shared_ptr<Peer> p)
  {
    uint8_t type;
    std::vector<char> body;
    while (p->alive.load() && RecvMsg(p->sock, type, body, p->alive, 0, kMaxClientMsg))   // (silence: HostBeforeFrame)
    {
      {
        std::lock_guard<std::mutex> lk(p->lock);
        p->lastPad = Clk::now();   // (anything it sends shows it is there)
        if (type == M_PAD && p->seat)
        {
          p->pad.assign(body.size() / 2, 0);
          if (!p->pad.empty())
            memcpy(p->pad.data(), body.data(), p->pad.size() * 2);
        }
      }
      if (type == M_READY)
        p->wantState = true;
      else if (type == M_PING && body.size() >= 8)
      {
        int16_t rtt, button;
        memcpy(&rtt, body.data() + 4, 2);
        memcpy(&button, body.data() + 6, 2);
        p->rttMs = rtt;
        p->buttonMs = button;
        // its time back, and how far away everybody is
        const Netplay::NetInfo info = HostInfoNow();
        std::vector<char> out(body.begin(), body.begin() + 4);
        out.push_back((char) info.spectators);
        out.push_back((char) Netplay::kMaxSeats);
        for (const Netplay::SeatInfo &si : info.seats)
        {
          const int16_t v[2] = { (int16_t) si.rttMs, (int16_t) si.buttonMs };
          out.insert(out.end(), (const char *) v, (const char *) v + 4);
          out.push_back((char) si.name.size());
          out.insert(out.end(), si.name.begin(), si.name.end());
        }
        Queue(p, Pack(M_PONG, out.data(), out.size()));
      }
    }
    if (p->alive.exchange(false))
      Log("Host: %s (%s) left", p->name.c_str(), Who(*p).c_str());
    std::lock_guard<std::mutex> lk(p->lock);
    p->cv.notify_all();
  }

  // A new connection: the hello, then the settings or why not. Runs on a thread of its own.
  void Greet(Sock s, sockaddr_in from)
  {
    char ip[32] = {};
    inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
    NoDelay(s);
    std::string why;
    uint8_t type = 0;
    std::vector<char> body;
    int seat = 0;
    std::string name;
    if (!RecvMsg(s, type, body, s_hostOn, 10000, kMaxClientMsg) || type != M_HELLO)
      why = "no hello";
    else
    {
      const auto kv = ParseLines(std::string(body.begin(), body.end()));
      const auto mine = ParseLines(s_identity);
      seat = atoi(Value(kv, "seat").c_str());
      name = Value(kv, "name").substr(0, 32);
      if (name.empty())
        name = "player";
      if (Value(kv, "ver") != Value(mine, "ver"))
        why = "another version of the netplay protocol";
      else if (Value(kv, "game") != Value(mine, "game"))
        why = "the host runs another game (" + Value(mine, "game") + ")";
      else if (Value(kv, "exe") != Value(mine, "exe"))
        why = "another supermodel.exe than the host's (use the same release)";
      else if (Value(kv, "rom") != Value(mine, "rom"))
        why = "another ROM than the host's";
      else if (Value(kv, "inputs") != Value(mine, "inputs"))
        why = "the game's controls differ from the host's";
      else if (seat < 0 || seat > s_hostSetup.seats)
        why = "no such seat";
      else if (seat == 0)
      {
        // A spectator: from this PC / the home network as it is, from the internet with an entry ticket for our nonce
        if (!IsHomeAddress(from))
        {
          if (!s_hostSetup.spectator)
            why = "this host takes no spectators from the internet";
          else
          {
            std::random_device rd;
            const uint32_t nonce = ((uint32_t) rd() << 16) ^ (uint32_t) rd() ^ NowMs();
            if (!SendMsg(s, M_NONCE, &nonce, 4) || !RecvMsg(s, type, body, s_hostOn, 30000, kMaxClientMsg) || type != M_TICKET)
              why = "no entry ticket came";
            else
              why = s_hostSetup.spectator(nonce, std::string(body.begin(), body.end()), name);
          }
        }
      }
      else
      {
        // The room's session of this seat (entry ticket, password: SessionServer), named by its key. Without a
        // key: this PC and the home network only.
        const std::string key = Value(kv, "key");
        std::string roomName;
        if (s_hostSetup.room && !key.empty() && s_hostSetup.room(seat, (uint32_t) from.sin_addr.s_addr, (uint32_t) strtoul(key.c_str(), nullptr, 10), roomName))
        {
          if (!roomName.empty())
            name = roomName;
        }
        else if (!key.empty())
          why = "the seat's room session was not found (join from the lobby again)";
        else if (!IsHomeAddress(from))
          why = "join this host from the lobby";
      }
    }
    std::shared_ptr<Peer> p;
    if (why.empty())
    {
      std::lock_guard<std::mutex> lk(s_peersLock);
      int watching = 0;
      for (const auto &q : s_peers)
        if (q->alive.load() && q->seat == seat)
        {
          watching++;
          if (seat)
            why = "that seat is taken";
        }
      if (!seat && watching >= Netplay::kMaxSpectators)
        why = "the spectator seats of this host are taken (" + std::to_string(Netplay::kMaxSpectators) + ")";
      if (why.empty())
      {
        p = std::make_shared<Peer>();
        p->sock = s;
        p->seat = seat;
        p->name = name;
        p->ip = ip;
        s_peers.push_back(p);
      }
    }
    if (!p)
    {
      Log("Host: refused %s: %s", ip, why.c_str());
      SendMsg(s, M_ERROR, why.data(), why.size());
      CloseSock(s);
      return;
    }
    if (seat)
      Log("Host: %s (%s) takes seat %d", name.c_str(), ip, seat);
    else
      Log("Host: %s (%s) watches", name.c_str(), ip);
    Queue(p, Pack(M_SETTINGS, s_hostSetup.settings));
    p->writer = std::thread(PeerWriter, p);
    p->reader = std::thread(PeerReader, p);
  }

  void AcceptLoop()
  {
    while (s_hostOn.load())
    {
      fd_set rs;
      FD_ZERO(&rs);
      FD_SET(s_listen, &rs);
      timeval tv = { 0, 200000 };
      if (select((int) s_listen + 1, &rs, nullptr, nullptr, &tv) <= 0)
        continue;
      sockaddr_in from = {};
      socklen_t len = sizeof(from);
      Sock s = accept(s_listen, (sockaddr *) &from, &len);
      if (s == kNoSock)
        continue;
      std::thread(Greet, s, from).detach();
    }
  }

  void EndPeer(const std::shared_ptr<Peer> &p)
  {
    p->alive = false;
    {
      std::lock_guard<std::mutex> lk(p->lock);
      p->cv.notify_all();
    }
    if (p->writer.joinable())
      p->writer.join();
    if (p->reader.joinable())
      p->reader.join();
    CloseSock(p->sock);
  }

  // The peers that are alive; the ones that are not are closed and forgotten (game thread)
  std::vector<std::shared_ptr<Peer>> LivePeers()
  {
    std::vector<std::shared_ptr<Peer>> alive, dead;
    {
      std::lock_guard<std::mutex> lk(s_peersLock);
      for (const auto &p : s_peers)
        (p->alive.load() ? alive : dead).push_back(p);
      s_peers = alive;
    }
    for (const auto &p : dead)
      EndPeer(p);
    return alive;
  }

  // ---- client ----

  struct Event
  {
    uint8_t type = 0;
    uint32_t frame = 0;
    int64_t clockBase = 0;
    uint64_t hash = 0;
    std::vector<uint16_t> rec;
    std::vector<char> state;
    std::string text;
  };

  std::atomic<bool> s_clientOn{false};
  std::atomic<bool> s_clientRun{false};
  Sock s_client = kNoSock;
  std::thread s_clientThread;
  std::mutex s_evLock;
  std::condition_variable s_evCv;
  std::deque<Event> s_events;
  size_t s_evFrames = 0;                        // M_FRAME events in s_events
  std::string s_endWhy;
  bool s_ended = false;
  Netplay::StateIO s_clientIO;
  bool s_clientStarted = false;
  bool s_haveState = false;
  int s_seat = 0;
  std::vector<uint16_t> s_padSent;
  Clk::time_point s_padSentAt, s_resyncAt;
  Netplay::Stats s_stats;
  std::function<bool(const std::string &, uint32_t, std::string &, std::string &)> s_ticket;
  Clk::time_point s_pingAt;
  std::mutex s_netLock;                         // what the reader thread learns from the pongs
  int s_rttMs = -1;
  Netplay::NetInfo s_netInfo;
  // control -> frame: a change of our controls that waits for the frame that has it
  // (only buttons are timed, by the places that changed: a gun's position changes all the time)
  bool s_btnWait = false;
  uint32_t s_btnAt = 0;
  std::vector<std::pair<int, uint16_t>> s_btnPad;   // position in the pad, the value it got
  std::atomic<int> s_btnAvg{-1};

  void ClientEnd(const std::string &why)
  {
    std::lock_guard<std::mutex> lk(s_evLock);
    if (!s_ended)
    {
      s_ended = true;
      s_endWhy = why;
      Log("Client: over: %s", why.c_str());
    }
    s_evCv.notify_all();
  }

  void ClientReader()
  {
    uint8_t type;
    std::vector<char> body;
    bool streaming = false;   // (before the first state the host sends nothing: no time limit)
    while (s_clientRun.load() && RecvMsg(s_client, type, body, s_clientRun, streaming ? kHostSilenceMs : 0, kMaxHostMsg))
    {
      streaming = streaming || type == M_STATE;
      Event e;
      e.type = type;
      const size_t n = body.size();
      if (type == M_FRAME && n >= 4)
      {
        memcpy(&e.frame, body.data(), 4);
        e.rec.assign((n - 4) / 2, 0);
        if (!e.rec.empty())
          memcpy(e.rec.data(), body.data() + 4, e.rec.size() * 2);
      }
      else if (type == M_CHECK && n == 12)
      {
        memcpy(&e.frame, body.data(), 4);
        memcpy(&e.hash, body.data() + 4, 8);
      }
      else if (type == M_STATE && n >= 20)
      {
        uint32_t nRec, raw;
        memcpy(&e.frame, body.data(), 4);
        memcpy(&e.clockBase, body.data() + 4, 8);
        memcpy(&nRec, body.data() + 12, 4);
        if (nRec > 65536 || n < 20 + (size_t) nRec * 2)
          break;
        e.rec.assign(nRec, 0);
        if (nRec)
          memcpy(e.rec.data(), body.data() + 16, (size_t) nRec * 2);
        const size_t at = 16 + (size_t) nRec * 2;
        memcpy(&raw, body.data() + at, 4);
        if (raw == 0 || raw > kMaxHostMsg)
          break;
        e.state.resize(raw);
        uLongf got = raw;
        if (uncompress((Bytef *) e.state.data(), &got, (const Bytef *) body.data() + at + 4, (uLong) (n - at - 4)) != Z_OK || got != raw)
          break;
      }
      else if (type == M_BYE)
      {
        ClientEnd(std::string(body.begin(), body.end()));
        return;
      }
      else if (type == M_PONG && n >= 6)
      {
        uint32_t then;
        memcpy(&then, body.data(), 4);
        Netplay::NetInfo info;
        info.spectators = (uint8_t) body[4];
        const int seats = (uint8_t) body[5];
        size_t at = 6;
        for (int k = 0; k < seats && at + 5 <= n; k++)
        {
          int16_t v[2];
          memcpy(v, body.data() + at, 4);
          const size_t len = (uint8_t) body[at + 4];
          at += 5;
          if (at + len > n)
            break;
          if (k < Netplay::kMaxSeats)
          {
            info.seats[k].rttMs = v[0];
            info.seats[k].buttonMs = v[1];
            info.seats[k].name.assign(body.data() + at, len);
          }
          at += len;
        }
        std::lock_guard<std::mutex> lk(s_netLock);
        s_rttMs = (int) std::min<uint32_t>(NowMs() - then, 9999);
        s_netInfo = info;
        continue;
      }
      else
        continue;
      std::lock_guard<std::mutex> lk(s_evLock);
      if (type == M_FRAME)
        s_evFrames++;
      s_events.push_back(std::move(e));
      s_evCv.notify_all();
    }
    if (s_clientRun.load())
      ClientEnd("the connection to the host was lost");
  }

  bool ReadWholeFile(const std::string &path, std::vector<char> &out)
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
}

namespace Netplay
{
  void SetIdentity(const std::string &game, const std::vector<std::pair<const uint8_t *, size_t>> &romParts)
  {
    uint64_t exe = 0;
    std::vector<char> file;
#ifdef _WIN32
    char path[MAX_PATH] = {};
    if (GetModuleFileNameA(nullptr, path, MAX_PATH) && ReadWholeFile(path, file))
#else
    if (ReadWholeFile("/proc/self/exe", file))
#endif
      exe = DetTest::HashBytes(file.data(), file.size());
    uint64_t rom = 0;
    for (const auto &part : romParts)
      rom = (rom ^ DetTest::HashBytes(part.first, part.second)) * 0x9E3779B97F4A7C15ull + part.second;
    s_idGame = game;
    s_idExe = HashHex(exe);
    s_idRom = HashHex(rom);
  }

  void SetInputs(CInputs *inputs, uint32_t gameInputs)
  {
    s_rep.clear();
    s_seatOwned.clear();
    s_seatSrc.clear();
    s_seatSrcId.clear();
    for (auto &d : s_seatDst)
      d.clear();
    for (unsigned i = 0; i < inputs->Count(); i++)
    {
      CInput *in = (*inputs)[i].get();
      if (!in->IsUIInput() && (in->gameFlags & gameInputs))
        s_rep.push_back(i);
    }
    uint64_t sig = s_rep.size();
    for (size_t pos = 0; pos < s_rep.size(); pos++)
    {
      const char *id = (*inputs)[s_rep[pos]]->id;
      sig = (sig ^ DetTest::HashBytes(id, strlen(id))) * 0x9E3779B97F4A7C15ull;
      bool oper = false, second = false;
      for (const char *o : kOperator)
        oper = oper || !strcmp(id, o);
      for (const auto &pair : kPairs)
        second = second || !strcmp(id, pair[1]);
      s_seatOwned.push_back(!oper);
      if (oper || second)
        continue;
      // a control of player 1 (or the cabinet's only player): what a client sends
      int other = -1;
      for (const auto &pair : kPairs)
        if (!strcmp(id, pair[0]))
          other = FindRep(inputs, pair[1]);
      s_seatSrc.push_back((int) pos);
      s_seatSrcId.push_back(id);
      s_seatDst[0].push_back((int) pos);
      s_seatDst[1].push_back(other);
    }
    s_last.assign(s_rep.size(), 0);
    s_identity = "ver=" + std::to_string(kProtoVersion) + "\ngame=" + s_idGame + "\nexe=" + s_idExe + "\nrom=" + s_idRom +
                 "\ninputs=" + HashHex(sig) + "\n";
    Log("%u inputs replicated, %u per seat", (unsigned) s_rep.size(), (unsigned) s_seatSrc.size());
  }

  // ---- host ----

  bool HostStart(const HostSetup &setup)
  {
    if (s_hostOn.load() || !setup.io.save)
      return false;
    NetInit();
    s_hostSetup = setup;
    if (s_hostSetup.seats < 1 || s_hostSetup.seats > kMaxSeats)
      s_hostSetup.seats = kMaxSeats;
    s_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s_listen == kNoSock)
      return false;
    int one = 1;
    setsockopt(s_listen, SOL_SOCKET, SO_REUSEADDR, (const char *) &one, sizeof(one));
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t) s_hostSetup.port);
    if (bind(s_listen, (sockaddr *) &a, sizeof(a)) != 0 || listen(s_listen, 4) != 0)
    {
      Log("Host: cannot listen on TCP port %d", s_hostSetup.port);
      CloseSock(s_listen);
      s_listen = kNoSock;
      return false;
    }
    s_frame = 0;
    s_clockBase = (int64_t) DetTest::LocalNow();
    s_clockOn = true;
    s_hostOn = true;
    s_acceptThread = std::thread(AcceptLoop);
    Log("Host: %d seats on TCP port %d (%s), a check every %d frames", s_hostSetup.seats, s_hostSetup.port,
        s_hostSetup.room ? "players join through the room sessions" : "this PC and the home network only", s_hostSetup.checkEvery);
    return true;
  }

  void HostStop()
  {
    if (!s_hostOn.exchange(false))
      return;
    if (s_acceptThread.joinable())
      s_acceptThread.join();
    CloseSock(s_listen);
    s_listen = kNoSock;
    std::vector<std::shared_ptr<Peer>> peers;
    {
      std::lock_guard<std::mutex> lk(s_peersLock);
      peers.swap(s_peers);
    }
    for (const auto &p : peers)
      EndPeer(p);
    s_clockOn = false;
  }

  bool HostOn()
  {
    return s_hostOn.load();
  }

  void HostBeforeFrame(CInputs *inputs)
  {
    if (!s_hostOn.load())
      return;
    const auto peers = LivePeers();
    const auto now = Clk::now();

    // The record: the operator's switches from this PC, a seat's controls from its client (nobody: released)
    std::vector<uint16_t> rec(s_rep.size(), 0);
    for (size_t i = 0; i < s_rep.size(); i++)
      if (!s_seatOwned[i])
        rec[i] = (*inputs)[s_rep[i]]->NetValue();
    for (const auto &p : peers)
    {
      std::lock_guard<std::mutex> lk(p->lock);
      // (a client that still loads the game sends nothing: it gets more time)
      if (now - p->lastPad > std::chrono::milliseconds(p->live ? kPeerSilenceMs : kPeerLoadMs))
      {
        p->alive = false;
        Log("Host: %s (%s) is silent: dropped", p->name.c_str(), Who(*p).c_str());
        continue;
      }
      if (p->seat < 1)
        continue;   // a spectator
      const std::vector<int> &dst = s_seatDst[p->seat - 1];
      for (size_t k = 0; k < dst.size() && k < p->pad.size(); k++)
        if (dst[k] >= 0)
          rec[dst[k]] = p->pad[k];
    }
    ApplyRecord(inputs, rec);
    const uint32_t frame = ++s_frame;

    std::vector<char> body(4 + rec.size() * 2);
    memcpy(body.data(), &frame, 4);
    if (!rec.empty())
      memcpy(body.data() + 4, rec.data(), rec.size() * 2);
    for (const auto &p : peers)
      if (p->live && p->alive.load())
        Queue(p, Pack(M_FRAME, body.data(), body.size()));
  }

  void HostAfterFrame()
  {
    if (!s_hostOn.load())
      return;
    std::vector<std::shared_ptr<Peer>> peers;
    {
      std::lock_guard<std::mutex> lk(s_peersLock);
      peers = s_peers;
    }
    const uint32_t frame = s_frame.load();
    bool anyWant = false, anyLive = false;
    for (const auto &p : peers)
    {
      anyWant = anyWant || (p->alive.load() && p->wantState.load());
      anyLive = anyLive || (p->alive.load() && p->live);
    }
    const bool check = s_hostSetup.checkEvery > 0 && frame % (uint32_t) s_hostSetup.checkEvery == 0 && anyLive;
    if (!anyWant && !check)
      return;

    std::vector<char> st;
    if (!s_hostSetup.io.save(st) || st.empty())
    {
      Log("Host: could not save the state at frame %u", frame);
      return;
    }
    if (check)
    {
      uint64_t hash = 0;
      if (DetTest::HashOfState(st, &hash))
      {
        char body[12];
        memcpy(body, &frame, 4);
        memcpy(body + 4, &hash, 8);
        for (const auto &p : peers)
          if (p->live && p->alive.load() && !p->wantState.load())
            Queue(p, Pack(M_CHECK, body, sizeof(body)));
      }
    }
    if (anyWant)
    {
      uLongf packed = compressBound((uLong) st.size());
      const uint32_t nRec = (uint32_t) s_last.size(), raw = (uint32_t) st.size();
      const int64_t base = s_clockBase.load();
      const size_t head = 16 + (size_t) nRec * 2 + 4;
      std::vector<char> body(head + packed);
      memcpy(body.data(), &frame, 4);
      memcpy(body.data() + 4, &base, 8);
      memcpy(body.data() + 12, &nRec, 4);
      if (nRec)
        memcpy(body.data() + 16, s_last.data(), (size_t) nRec * 2);
      memcpy(body.data() + 16 + (size_t) nRec * 2, &raw, 4);
      if (compress2((Bytef *) body.data() + head, &packed, (const Bytef *) st.data(), (uLong) st.size(), 1) != Z_OK)
      {
        Log("Host: could not pack the state at frame %u", frame);
        return;
      }
      body.resize(head + packed);
      for (const auto &p : peers)
        if (p->alive.load() && p->wantState.exchange(false))
        {
          Log("Host: state of frame %u to %s (%s): %u bytes, %u packed%s", frame, p->name.c_str(), Who(*p).c_str(),
              raw, (unsigned) packed, p->live ? " - it was out of step" : "");
          p->live = true;
          Queue(p, Pack(M_STATE, body.data(), body.size()));
        }
    }
  }

  std::string HostSeatName(int seat)
  {
    std::lock_guard<std::mutex> lk(s_peersLock);
    for (const auto &p : s_peers)
      if (p->alive.load() && p->seat == seat)
        return p->name;
    return std::string();
  }

  NetInfo HostInfo()
  {
    return HostInfoNow();
  }

  void HostKick(int seat)
  {
    std::lock_guard<std::mutex> lk(s_peersLock);
    for (const auto &p : s_peers)
      if (seat > 0 && p->alive.load() && p->seat == seat)
      {
        Log("Host: %s (seat %d) removed by the host", p->name.c_str(), seat);
        // (instead of what is queued: the client leaves at once; the writer closes after the bye)
        std::lock_guard<std::mutex> pl(p->lock);
        p->out.clear();
        p->out.push_back(Pack(M_BYE, std::string("You were removed from the seat by the host.")));
        p->cv.notify_one();
      }
  }

  // ---- client ----

  void ClientSetTicket(std::function<bool(const std::string &host, uint32_t nonce, std::string &ticket, std::string &why)> get)
  {
    s_ticket = get;
  }

  bool ClientConnect(const std::string &host, int port, int seat, const std::string &name, uint32_t roomKey, int timeoutMs,
                     std::vector<std::pair<std::string, std::string>> &settings, std::string &error)
  {
    NetInit();
    if (s_clientOn.load())
    {
      error = "already connected";
      return false;
    }
    addrinfo hints = {}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res)
    {
      error = "the host's address was not found";
      return false;
    }
    Sock s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    const bool ok = s != kNoSock && connect(s, res->ai_addr, (int) res->ai_addrlen) == 0;
    char hostIp[32] = {};
    inet_ntop(AF_INET, &((const sockaddr_in *) res->ai_addr)->sin_addr, hostIp, sizeof(hostIp));
    freeaddrinfo(res);
    if (!ok)
    {
      if (s != kNoSock)
        CloseSock(s);
      error = "no answer from the host (is it started, and the port open?)";
      return false;
    }
    NoDelay(s);
    const std::string hello = s_identity + "seat=" + std::to_string(seat) + "\nname=" + name + "\n" +
                              (roomKey ? "key=" + std::to_string(roomKey) + "\n" : std::string());
    std::atomic<bool> run{true};
    uint8_t type = 0;
    std::vector<char> body;
    if (!SendMsg(s, M_HELLO, hello.data(), hello.size()) || !RecvMsg(s, type, body, run, timeoutMs, kMaxClientMsg * 16))
    {
      CloseSock(s);
      error = "the host did not answer the hello";
      return false;
    }
    // a spectator over the internet: the host wants an entry ticket for its nonce (nothing in it = we have none)
    if (type == M_NONCE && body.size() == 4)
    {
      uint32_t nonce;
      memcpy(&nonce, body.data(), 4);
      std::string ticket;
      if (s_ticket && !s_ticket(hostIp, nonce, ticket, error))
      {
        CloseSock(s);
        return false;
      }
      if (!SendMsg(s, M_TICKET, ticket.data(), ticket.size()) || !RecvMsg(s, type, body, run, timeoutMs, kMaxClientMsg * 16))
      {
        CloseSock(s);
        error = "the host did not answer the entry ticket";
        return false;
      }
    }
    if (type != M_SETTINGS)
    {
      CloseSock(s);
      error = type == M_ERROR ? std::string(body.begin(), body.end()) : std::string("an answer that is not understood");
      return false;
    }
    settings = ParseLines(std::string(body.begin(), body.end()));
    {
      std::lock_guard<std::mutex> lk(s_evLock);
      s_events.clear();
      s_evFrames = 0;
      s_ended = false;
      s_endWhy.clear();
    }
    s_client = s;
    s_seat = seat;
    s_haveState = false;
    s_clientStarted = false;
    s_stats = Stats();
    s_padSent.clear();
    s_padSentAt = s_resyncAt = s_pingAt = Clk::now() - std::chrono::hours(1);
    {
      std::lock_guard<std::mutex> lk(s_netLock);
      s_rttMs = -1;
      s_netInfo = NetInfo();
    }
    s_btnWait = false;
    s_btnAvg = -1;
    s_clientRun = true;
    s_clientOn = true;
    s_clientThread = std::thread(ClientReader);
    if (seat)
      Log("Client: joined %s:%d, seat %d", host.c_str(), port, seat);
    else
      Log("Client: joined %s:%d as a spectator", host.c_str(), port);
    return true;
  }

  void ClientStart(const StateIO &io)
  {
    if (!s_clientOn.load())
      return;
    s_clientIO = io;
    s_clientStarted = true;
    SendMsg(s_client, M_READY, nullptr, 0);   // the game is loaded: the host's state, please
  }

  void ClientStop()
  {
    if (!s_clientOn.exchange(false))
      return;
    s_clientRun = false;
    if (s_clientThread.joinable())
      s_clientThread.join();
    CloseSock(s_client);
    s_client = kNoSock;
    s_clockOn = false;
  }

  bool ClientOn()
  {
    return s_clientOn.load();
  }

  bool ClientEnded(std::string &why)
  {
    if (!s_clientOn.load())
      return false;
    std::lock_guard<std::mutex> lk(s_evLock);
    if (!s_ended)
      return false;
    why = s_endWhy;
    return true;
  }

  void ClientSendPad(CInputs *inputs)
  {
    if (!s_clientOn.load())
      return;
    const auto now = Clk::now();
    if (now - s_pingAt >= std::chrono::milliseconds(kPingEveryMs))
    {
      s_pingAt = now;
      char body[8];
      const uint32_t t = NowMs();
      int16_t rtt;
      {
        std::lock_guard<std::mutex> lk(s_netLock);
        rtt = (int16_t) s_rttMs;
      }
      const int16_t button = (int16_t) s_btnAvg.load();
      memcpy(body, &t, 4);
      memcpy(body + 4, &rtt, 2);
      memcpy(body + 6, &button, 2);
      if (!SendMsg(s_client, M_PING, body, sizeof(body)))
        ClientEnd("the connection to the host was lost");
    }
    if (s_seat < 1 || s_seat > kMaxSeats)
      return;   // a spectator has no controls
    std::vector<uint16_t> pad(s_seatSrc.size());
    for (size_t k = 0; k < s_seatSrc.size(); k++)
      pad[k] = (*inputs)[s_rep[s_seatSrc[k]]]->NetValue();
    if (pad == s_padSent && now - s_padSentAt < std::chrono::milliseconds(kPadEveryMs))
      return;
    // control -> frame: this change is timed until the frame that has it (ClientApply), one change at a time
    if (s_btnWait && NowMs() - s_btnAt > (uint32_t) kButtonGiveUpMs)
      s_btnWait = false;
    if (!s_btnWait && s_haveState && s_padSent.size() == pad.size())
    {
      const std::vector<int> &dst = s_seatDst[s_seat - 1];
      s_btnPad.clear();
      for (size_t k = 0; k < pad.size() && k < dst.size(); k++)
        if (dst[k] >= 0 && pad[k] != s_padSent[k] && pad[k] <= 3 && s_padSent[k] <= 3)   // a button (a trigger has 2 bits)
          s_btnPad.emplace_back((int) k, pad[k]);
      if (!s_btnPad.empty())
      {
        s_btnWait = true;
        s_btnAt = NowMs();
      }
    }
    s_padSent = pad;
    s_padSentAt = now;
    if (!SendMsg(s_client, M_PAD, pad.data(), pad.size() * 2))
      ClientEnd("the connection to the host was lost");
  }

  bool ClientReady(int waitMs)
  {
    if (!s_clientOn.load() || !s_clientStarted)
      return false;
    const auto until = Clk::now() + std::chrono::milliseconds(waitMs);
    for (;;)
    {
      Event e;
      {
        std::unique_lock<std::mutex> lk(s_evLock);
        if (s_ended)
          return false;
        if (s_events.empty())
        {
          if (s_evCv.wait_until(lk, until) == std::cv_status::timeout && s_events.empty())
            return false;
          continue;
        }
        const Event &front = s_events.front();
        if (front.type == M_FRAME)
        {
          if (s_haveState && front.frame == s_frame.load() + 1)
            return true;
          const bool old = !s_haveState || front.frame <= s_frame.load();
          const uint32_t got = front.frame;
          s_events.pop_front();   // a record from before our state
          s_evFrames--;
          if (!old)
          {
            lk.unlock();
            ClientEnd("frames from the host are missing (" + std::to_string(got) + " after " + std::to_string(s_frame.load()) + ")");
            return false;
          }
          continue;
        }
        e = std::move(s_events.front());
        s_events.pop_front();
      }
      if (e.type == M_STATE)
      {
        if (!s_clientIO.load || !s_clientIO.load(e.state))
        {
          ClientEnd("the host's state could not be loaded");
          return false;
        }
        s_frame = e.frame;
        s_last = e.rec;
        s_last.resize(s_rep.size(), 0);
        s_clockBase = e.clockBase;
        s_clockOn = true;
        if (s_haveState)
          s_stats.resyncs++;
        s_haveState = true;
        Log("Client: state of frame %u loaded (%u bytes)", e.frame, (unsigned) e.state.size());
      }
      else if (e.type == M_CHECK && s_haveState && e.frame == s_frame.load())
      {
        std::vector<char> st;
        uint64_t hash = 0;
        if (!s_clientIO.save || !s_clientIO.save(st) || !DetTest::HashOfState(st, &hash))
          continue;
        if (hash == e.hash)
        {
          s_stats.checksOk++;
          continue;
        }
        s_stats.checksBad++;
        const auto now = Clk::now();
        const bool ask = now - s_resyncAt >= std::chrono::milliseconds(kResyncEveryMs);
        Log("Client: our game and the host's differ at frame %u%s", e.frame, ask ? " - asking for the host's state" : "");
        if (ask)
        {
          s_resyncAt = now;
          SendMsg(s_client, M_READY, nullptr, 0);
        }
      }
    }
  }

  void ClientApply(CInputs *inputs)
  {
    Event e;
    {
      std::lock_guard<std::mutex> lk(s_evLock);
      if (s_events.empty() || s_events.front().type != M_FRAME)
        return;
      e = std::move(s_events.front());
      s_events.pop_front();
      s_evFrames--;
    }
    e.rec.resize(s_rep.size(), 0);
    if (s_btnWait && s_seat >= 1 && s_seat <= kMaxSeats)
    {
      // is this the frame that has the change we timed?
      const std::vector<int> &dst = s_seatDst[s_seat - 1];
      bool same = true;
      for (const auto &b : s_btnPad)
        same = same && e.rec[dst[b.first]] == b.second;
      if (same)
      {
        const int ms = (int) std::min<uint32_t>(NowMs() - s_btnAt, 9999);
        const int avg = s_btnAvg.load();
        s_btnWait = false;
        s_stats.buttonMs = ms;
        s_btnAvg = avg < 0 ? ms : (avg * 7 + ms + 4) / 8;
      }
    }
    ApplyRecord(inputs, e.rec);
    s_frame = e.frame;
  }

  bool ClientLocalValue(const char *id, uint16_t &value)
  {
    if (!s_clientOn.load() || s_seat < 1 || s_seat > kMaxSeats || s_padSent.size() != s_seatSrcId.size())
      return false;
    for (size_t k = 0; k < s_seatSrcId.size(); k++)
      if (s_seatSrcId[k] == id)
      {
        value = s_padSent[k];
        return true;
      }
    return false;
  }

  uint32_t ClientPadSignature()
  {
    return s_padSent.empty() ? 0 : (uint32_t) DetTest::HashBytes(s_padSent.data(), s_padSent.size() * 2);
  }

  int ClientBacklog()
  {
    std::lock_guard<std::mutex> lk(s_evLock);
    return (int) s_evFrames;
  }

  Stats ClientStats()
  {
    Stats st = s_stats;
    st.on = s_clientOn.load() && s_haveState;
    st.seat = s_seat;
    st.frame = s_frame.load();
    st.backlog = ClientBacklog();
    st.buttonAvgMs = s_btnAvg.load();
    std::lock_guard<std::mutex> lk(s_netLock);
    st.rttMs = s_rttMs;
    st.net = s_netInfo;
    return st;
  }

  bool Clock(time_t *t)
  {
    if (!s_clockOn.load())
      return false;
    *t = (time_t) (s_clockBase.load() + s_frame.load() / 60);
    return true;
  }
}
