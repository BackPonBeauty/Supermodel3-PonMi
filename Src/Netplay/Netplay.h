/*
 * Netplay.h
 *
 * Netplay, step 2: one cabinet played over the network by input replication.
 *
 * The host PC runs the game and does not play. Each player ("seat": 1P, 2P) runs the same game from
 * their own ROM. A joining client gets the host's save state; from there the host sends, for every
 * frame, the values of the game's inputs it used (the "record"), and every client runs the frame with
 * exactly those. A client's own controls (always its player 1 controls, read with its own ini) go to
 * the host, which puts them on the controls of the client's seat.
 *
 *   client -> host   hello (who we are: version, game, exe and ROM hashes, seat, name)
 *   host -> client   settings (the config keys that change the emulation), or an error
 *   host -> client   state (zlib'ed save state after frame F, the clock, the last record)
 *   host -> client   record of frame F+1, F+2, ...      client -> host   its controls
 *   host -> client   check (hash of the host's state after frame N, every NetplayCheckEvery frames)
 *   client -> host   resync request (its hash differs) -> a new state
 *
 * The host never waits for a client: one that falls too far behind is dropped.
 *
 * Who may join is the room session's business (Stream/SessionServer.h: Discord entry ticket, room password,
 * one seat per account, idle kick, kick): a client joins the seat's session first and names its session key
 * in the hello; the host asks HostSetup::room whether that key is the seat's session, from that address.
 * Without a key the host accepts this PC and the home network only (a test without the lobby).
 *
 * Spectators (seat 0, up to kMaxSpectators): the same state and records, no controls. From this PC and the home
 * network freely; from the internet only with an entry ticket for a nonce of the host's (HostSetup::spectator).
 *
 * Latency (the F3 display): a client pings the host once a second and measures the time from a change of its
 * controls to the frame that has it; the host tells everybody both seats' numbers.
 *
 * Guns: a client's gun position (its mouse / gun on its own window), trigger and off-screen state are controls like
 * the others. Its crosshair is drawn from ClientLocalValue, so it follows the hand without the network's delay.
 *
 * The emulated clock (RTC) follows the host's frame number on every machine while netplay is on.
 */

#ifndef INCLUDED_NETPLAY_NETPLAY_H
#define INCLUDED_NETPLAY_NETPLAY_H

#include <cstdint>
#include <ctime>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class CInputs;

namespace Netplay
{
  constexpr int kDefaultPort = 55002;         // TCP (the number of slot 1's video port, as a NETLINK slot uses)
  constexpr int kMaxSeats = 2;
  constexpr int kMaxSpectators = 4;

  // Save the whole machine into mem / load it from mem. Called between frames only.
  struct StateIO
  {
    std::function<bool(std::vector<char> &mem)> save;
    std::function<bool(const std::vector<char> &mem)> load;
  };

  // The config keys that change what the emulation computes: the host sends its values, the client uses them
  extern const char *const kSettingKeys[];
  extern const int kSettingKeyCount;

  // Who we are (both sides, once the ROM set is loaded): the game, a hash of our exe and of the ROM
  void SetIdentity(const std::string &game, const std::vector<std::pair<const uint8_t *, size_t>> &romParts);
  // The game's controls (both sides, before the first frame): which inputs are replicated and which belong
  // to a seat. gameInputs: Game::inputs.
  void SetInputs(CInputs *inputs, uint32_t gameInputs);

  // ---- host ----
  struct HostSetup
  {
    int port = kDefaultPort;
    int seats = kMaxSeats;
    int checkEvery = 300;                     // frames between state hash checks (0 = none)
    std::string settings;                     // "key=value\n" lines of kSettingKeys
    StateIO io;
    // The room: is key the session key of the client in this seat, and is it at this IPv4 address (network byte
    // order)? name: the session's player name. Not set = no room, this PC and the home network only.
    std::function<bool(int seat, uint32_t ip, uint32_t key, std::string &name)> room;
    // A spectator from the internet answered our nonce with this entry ticket: "" = accepted (name: who), else why
    // not. Not set = spectators from this PC and the home network only.
    std::function<std::string(uint32_t nonce, const std::string &ticket, std::string &name)> spectator;
  };
  bool HostStart(const HostSetup &setup);
  void HostStop();
  bool HostOn();
  // Before a frame, after the inputs were polled: the seats' controls are put on the inputs and the frame's
  // record goes to the clients
  void HostBeforeFrame(CInputs *inputs);
  // After that frame: states for new clients, hash checks
  void HostAfterFrame();
  // The player of a seat (1-based): "" = nobody
  std::string HostSeatName(int seat);
  void HostKick(int seat);

  // Who is here and how far away (host: HostInfo, client: Stats::net - as the host last told us)
  struct SeatInfo
  {
    std::string name;                         // "" = nobody
    int rttMs = -1;                           // round trip to the host
    int buttonMs = -1;                        // control -> the frame that has it, average
  };
  struct NetInfo
  {
    SeatInfo seats[kMaxSeats];
    int spectators = 0;
  };
  NetInfo HostInfo();

  // ---- client ----
  // Before the game is loaded: connect and wait for the host's settings. false = refused or no answer (error says why)
  // roomKey: our session key in the seat's room (0 = none: a test from the host's own network)
  // seat 0 = a spectator. ClientSetTicket (before ClientConnect): how a spectator gets the entry ticket the host asks
  // for over the internet (host: the host's address; false = none, why says it)
  void ClientSetTicket(std::function<bool(const std::string &host, uint32_t nonce, std::string &ticket, std::string &why)> get);
  bool ClientConnect(const std::string &host, int port, int seat, const std::string &name, uint32_t roomKey, int timeoutMs,
                     std::vector<std::pair<std::string, std::string>> &settings, std::string &error);
  void ClientStart(const StateIO &io);        // the game is loaded: states may be loaded from now on
  void ClientStop();
  bool ClientOn();
  // The game is over for us (host gone, kicked, refused): why
  bool ClientEnded(std::string &why);
  // Every loop, after the inputs were polled: our controls go to the host
  void ClientSendPad(CInputs *inputs);
  // Loads a state / checks a hash if that is next; true = the record of the next frame is here (waits up to waitMs)
  bool ClientReady(int waitMs);
  // Before the frame: the record replaces the inputs
  void ClientApply(CInputs *inputs);
  int ClientBacklog();                        // records received and not played yet
  // A seat's own control as it was last polled here, not delayed by the network (id: the player 1 side control, e.g.
  // "GunX"; a gun's "AutoTrigger": bit 1 = off screen). false = we are no seat's client or have no such control.
  // For what must follow the hand at once: the gun's crosshair.
  bool ClientLocalValue(const char *id, uint16_t &value);
  // A number that changes when our controls change (the room session's idle kick counts changes)
  uint32_t ClientPadSignature();

  struct Stats
  {
    bool on = false;
    int seat = 0;
    uint32_t frame = 0;
    int backlog = 0;
    int resyncs = 0;                          // states loaded after the first one
    int checksOk = 0, checksBad = 0;
    int rttMs = -1;                           // our round trip to the host
    int buttonMs = -1, buttonAvgMs = -1;      // our control -> the frame that has it: last, average
    NetInfo net;
  };
  Stats ClientStats();

  // The machine's clock while netplay is on (host and client): depends only on the frame number. The time is
  // the host's local time; read it with gmtime. false = netplay is off.
  bool Clock(time_t *t);
}

#endif  // INCLUDED_NETPLAY_NETPLAY_H
