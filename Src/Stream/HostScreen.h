/*
 * HostScreen.h
 *
 * Netplay, step 2: the host screen ("supermodel.exe -host"), the launcher inside Supermodel. It is to the
 * host what the lobby (Lobby.h, "-lobby") is to the client: it replaces the settings GUI while it is open.
 *
 * The host PC does not play: the screen picks a one-cabinet game, starts it as a child process (this same
 * exe with the game's ROM and the host settings on the command line, "-set=Key=Value") and stops it again.
 * The players join the cabinet's seats (1P / 2P) from the lobby, each with their own ROM.
 *
 * The screen's own settings are kept in Config/NetplayHost.ini (not in Supermodel.ini).
 */

#ifndef INCLUDED_STREAM_HOSTSCREEN_H
#define INCLUDED_STREAM_HOSTSCREEN_H

#include <map>
#include <string>

struct Game;

namespace HostScreen
{
  enum class Action { None, Exit };

  // spikeout = the Spikeout FE 1-8 link host ("supermodel.exe -spikehost", 12/15 owner): the link nodes 01..0N of this
  // folder's PonMi layout (bin64\PonMi\01..08), one cabinet each, as the launcher (PonNvram's LUNCH) starts them
  void Open(bool spikeout = false);
  // Stops the game if it runs, and closes the screen
  void Close();
  bool IsOpen();

  // The games of Games.xml and the ROM folder (the GUI's). The list of games that can be hosted is made
  // from them: the ROM is there and the cabinet has two players' controls.
  void SetGames(const std::map<std::string, Game> &games, const std::string &romDir);

  // Draw the screen as the whole GUI window content. Returns what the user chose this frame.
  Action Draw(float scale);
}

#endif  // INCLUDED_STREAM_HOSTSCREEN_H
