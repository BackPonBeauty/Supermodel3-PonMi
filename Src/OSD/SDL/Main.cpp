/**
 ** Supermodel
 ** A Sega Model 3 Arcade Emulator.
 ** Copyright 2003-2026 The Supermodel Team
 **
 ** This file is part of Supermodel.
 **
 ** Supermodel is free software: you can redistribute it and/or modify it under
 ** the terms of the GNU General Public License as published by the Free
 ** Software Foundation, either version 3 of the License, or (at your option)
 ** any later version.
 **
 ** Supermodel is distributed in the hope that it will be useful, but WITHOUT
 ** ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 ** FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 ** more details.
 **
 ** You should have received a copy of the GNU General Public License along
 ** with Supermodel.  If not, see <http://www.gnu.org/licenses/>.
 **/

/*
 * Main.cpp
 *
 * Main program driver for the SDL port.
 *
 * Bugs and Issues to Address
 * --------------------------
 * - -gfx-state crashes when ENABLE_DEBUGGER is also enabled:
 *
 *    #0  0x00007ff6586392a0 in CSoundBoard::GetDSB (this=0x1128) at Src/Model3/SoundBoard.cpp:552
 *    #1  0x00007ff6587072cf in Debugger::CSupermodelDebugger::CreateDSBCPUDebug (model3=0x0) at Src/Debugger/SupermodelDebugger.cpp:269
 *    #2  0x00007ff6587076e9 in Debugger::CSupermodelDebugger::AddCPUs (this=0x185da75df40) at Src/Debugger/SupermodelDebugger.cpp:361
 *    #3  0x00007ff6586f91a6 in Debugger::CDebugger::Attach (this=0x185da75df40) at Src/Debugger/Debugger.cpp:263
 *    #4  0x00007ff658705312 in Debugger::CConsoleDebugger::Attach (this=0x185da75df40) at Src/Debugger/ConsoleDebugger.cpp:2707
 *    #5  0x00007ff65862c6fc in Supermodel (game=..., rom_set=0x6cc8dff0e0, Model3=0x185da7598d0, Inputs=0x185da752590, Outputs=0x0, Debugger=std::shared_ptr<Debugger::CDebugger> (use count 3, weak count 0) = {...})
 *        at Src/OSD/SDL/Main.cpp:978
 *    #6  0x00007ff658634ba3 in SDL_main (argc=3, argv=0x185da4e68a0) at Src/OSD/SDL/Main.cpp:2056
 *    #7  0x00007ff658720141 in main_getcmdline ()
 *    #8  0x00007ff6585b13b1 in __tmainCRTStartup () at C:/M/mingw-w64-crt-git/src/mingw-w64/mingw-w64-crt/crt/crtexe.c:321
 *    #9  0x00007ff6585b14e6 in mainCRTStartup () at C:/M/mingw-w64-crt-git/src/mingw-w64/mingw-w64-crt/crt/crtexe.c:202
 * - Need to address all the stale TO-DOs below and clear them out :)
 *
 * To Do Before Next Release
 * -------------------------
 * - Thoroughly test config system (do overrides work as expected? XInput
 *   force settings?)
 * - Remove all occurrences of "using namespace std" from Nik's code.
 * - Standardize variable naming (recently introduced vars_like_this should be
 *   converted back to varsLikeThis).
 * - Update save state file revision (strings > 1024 chars are now supported).
 * - Fix BlockFile.cpp to use fstream!
 * - Check to make sure save states use explicitly-sized types for 32/64-bit
 *   compatibility (i.e., size_t, int, etc. not allowed).
 * - Make sure quitting while paused works.
 * - Add UI keys for balance setting?
 * - 5.1 audio support?
 *
 * Compile-Time Options
 * --------------------
 * - SUPERMODEL_WIN32: Define this if compiling on Windows.
 * - SUPERMODEL_OSX: Define this if compiling on Mac OS X.
 * - SUPERMODEL_DEBUGGER: Enable the debugger.
 * - DEBUG: Debug mode (use with caution, produces large logs of game behavior)
 */

#include <new>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <memory>
#include <optional>
#include <vector>
#include <algorithm>
#include <GL/glew.h>

#ifdef SUPERMODEL_WIN32
#include "DirectInputSystem.h"
#include "WinOutputs.h"
#endif
#include "NetOutputs.h"

#include "Supermodel.h"
#include "Util/Format.h"
#include "Util/NewConfig.h"
#include "Util/ConfigBuilders.h"
#include "OSD/FileSystemPath.h"
#include "GameLoader.h"
#include "Model3/SBPack.h"
#include "DATFile.h"
#include "SDLInputSystem.h"
#include "Stream/RemoteInputSystem.h"
#include "Stream/Lobby.h"
#include "Stream/HostScreen.h"
#include "Stream/StreamClient.h"
#include "Stream/Version.h"
#include "Stream/RoomPassword.h"
#include "Stream/Ticket.h"
#include "SDLIncludes.h"
#include "Debugger/SupermodelDebugger.h"
#ifndef SUPERMODEL_OSX
#include "Graphics/Legacy3D/Legacy3D.h"
#endif
#include "Graphics/New3D/New3D.h"
#include "Model3/IEmulator.h"
#include "Model3/Model3.h"
#include "Pro1000/Pro1000.h"
#include "Network/NetServer.h"
#include "Graphics/Pro1000Render2D.h"
#include "Model1/Model1.h"
#include "Model2/Model2.h"
#include "System32/System32.h"
#include "NamcoSystem22/NamcoSystem22.h"
#include "Graphics/Model1Render.h"
#include "Graphics/System32Render.h"
#include "Graphics/NamcoSystem22Render.h"
#include "Graphics/IRender2D.h"
#include "OSD/Audio.h"
#include "OSD/ConsoleInput.h"
#include "OSD/RefreshRate.h"
#include "Graphics/New3D/VBO.h"
#include "Graphics/SuperAA.h"
#include "Sound/MPEG/MpegAudio.h"

#include <iostream>
#include "Util/BMPFile.h"

#include "Crosshair.h"
#include "OSD/DefaultConfigFile.h"
#include "Gui.h"
#include "Inputs/ReplayRecorder.h"
#include "Inputs/ReplayPlayer.h"
#include "Netplay/DetTest.h"
#include "Netplay/Netplay.h"
#include <cstdlib>
#include <chrono>
#include <ctime>
// #include <windows.h>
#include <shellapi.h>
#include "Stream/SessionServer.h"
#include "Pkgs/imgui/imgui.h"
#include "Pkgs/imgui/imgui_impl_sdl2.h"
#include "Pkgs/imgui/imgui_impl_opengl3.h"

// -------------------------------------------------------
// Lobby slot state (Firebase). P1 (11/16): the ViGEm / XInput remote-controller parts were removed;
// remote input comes back as a CInputSystem in P3 (design: RemoteInputSystem).
// -------------------------------------------------------
#ifdef SUPERMODEL_WIN32
#include "Remote/RemoteSlotManager.h"
#include "Remote/UPnPHelper.h"
static RemoteSlotManager s_remoteSlotMgr;
#endif

/******************************************************************************
 Global Run-time Config
******************************************************************************/

static std::string s_configFilePath = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Config) << "Supermodel.ini";
static std::string s_nvramSuffix;
static const std::string s_gameXMLFilePath = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Config) << "Games.xml";
static const std::string s_gameXMLOverlayPath = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Config) << "Overlays";
static const std::string s_musicXMLFilePath = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Config) << "Music.xml";
static const std::string s_logFilePath = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Log) << "Supermodel.log";

Util::Config::Node s_runtime_config("Global");

/******************************************************************************
 Display Management
******************************************************************************/

SDL_Window *s_window = nullptr;
// 11/24 Headless (ini, owner): a bot cabinet runs with its window hidden and draws nothing (the game, the link and the
// bot go on as before). Ignored with Streaming = 1 (the encoder needs the picture) unless NetlinkServe (a NETLINK slot
// sends link data, no video). Set before CreateGLScreen.
static bool s_headless = false;
// 11/24 boot timeline (NetlinkTime) on a netlink client / satellite, or with BootTimeLog = 1
static bool s_bootTime = false;
#define BOOT_TIME(text) do { if (s_bootTime) NetlinkTime("boot: %s", text); } while (0)

/*
 * Position and size of rectangular region within OpenGL display to render to.
 * Unlike the config tree, these end up containing the actual resolution (and
 * computed offsets within the viewport) that will be rendered based on what
 * was obtained from SDL.
 */
static unsigned xOffset, yOffset;           // offset of renderer output within OpenGL viewport
static unsigned xRes, yRes;                 // renderer output resolution (can be smaller than GL viewport)
static unsigned totalXRes, totalYRes;       // total resolution (the whole GL viewport)
static int aaValue = 1;                     // default is 1 which is no aa
static const char *title;                   // title
static float xAr = 496.0, yAr = 384.0;      // AspectRatio 496*384 or 512*384)
static CRTcolor CRTcolors = CRTcolor::None; // default to no gamma/color adaption being done
int scanlineStrength = 9;
int BarrelStrength = 1;
bool replayRequested = false;
bool replayStarted = false;
std::string replayFile;
// Netplay step 1: the determinism test (-dettest / -dettest-verify, Netplay/DetTest.h)
static DetTest::Setup s_detTest;
// Netplay step 2 (Netplay/Netplay.h): we joined a host as a seat's client (the NVRAM on the disk stays ours)
static bool s_netplayClient = false;
static bool lastLoadStatePressed = false;
static SessionServer s_session;   // P4: this server's slot session
// Netplay step 2 (Netplay/Netplay.h): the host of a one-cabinet game has one room session per seat (seat n = slot n
// of the lobby: Discord entry ticket, room password, idle kick, kick) and, online, one lobby entry per seat
static SessionServer s_npSession[Netplay::kMaxSeats];
#ifdef SUPERMODEL_WIN32
static RemoteSlotManager s_npSlot[Netplay::kMaxSeats];
#endif
static int s_npSeats = 0;                       // seats whose session was started
// ... and takes spectators from the internet once it knows its public address (an online room without a password)
static std::mutex s_npPublicLock;
static std::string s_npPublicIp;
static std::thread s_npPublicThread;
// ... and a seat's client that joined from the lobby is in that seat's room (name / password from the lobby)
static bool s_netplayRoom = false;
static std::string s_netplayRoomName, s_netplayRoomPassword;

// --- Debug panel / bitrate overlay ---
static bool      s_debugPanelVisible = false;
static IEncoder* s_debugEncoder      = nullptr;

struct BitrateNotification {
    std::string message;
    float expireTime;
};
static BitrateNotification s_bitrateNotify = {"", 0.0f};

static void PushBitrateNotify(int avgBps, const char* reason)
{
    char buf[128];
    snprintf(buf, sizeof(buf), "Bitrate: %.1f Mbps  [%s]", avgBps / 1000000.0f, reason);
    s_bitrateNotify = {buf, SDL_GetTicks() / 1000.0f + 4.0f};
    // 11/24 (owner): the client draws it (a NOTICE, like the idle-kick warning) - no longer drawn into the video, so a
    // STREAM node's window can be minimized (ImGui draws nothing at window size 0)
    s_session.Notify(buf);
}

static int       s_currentAvgBitrate = 4000000;   // 12/05 (owner): 4 Mbps start, up to 6 (was 2.5 / 3)
static const int s_bitrateStep       = 500000;
static const int s_bitrateMin        = 500000;
static const int s_bitrateMax        = 6000000;

/*
 * Crosshair stuff
 */
static CCrosshair *s_crosshair = nullptr;

static Result SetGLGeometry(unsigned *xOffsetPtr, unsigned *yOffsetPtr, unsigned *xResPtr, unsigned *yResPtr, unsigned *totalXResPtr, unsigned *totalYResPtr, bool keepAspectRatio)
{
  // What resolution did we actually get?
  int actualWidth;
  int actualHeight;
  SDL_GetWindowSize(s_window, &actualWidth, &actualHeight);
  *totalXResPtr = actualWidth;
  *totalYResPtr = actualHeight;

  // If required, fix the aspect ratio of the resolution that the user passed to match Model 3 ratio
  float xResF = float(*xResPtr);
  float yResF = float(*yResPtr);
  if (keepAspectRatio)
  {
    float model3Ratio = float(xAr / yAr); // float model3Ratio = float(496.0/384.0);
    if (yResF < (xResF / model3Ratio))
      xResF = yResF * model3Ratio;
    if (xResF < (yResF * model3Ratio))
      yResF = xResF / model3Ratio;
  }

  // Center the visible area
  *xOffsetPtr = (*xResPtr - (unsigned)xResF) / 2;
  *yOffsetPtr = (*yResPtr - (unsigned)yResF) / 2;

  // If the desired resolution is smaller than what we got, re-center again
  if (int(*xResPtr) < actualWidth)
    *xOffsetPtr += (actualWidth - *xResPtr) / 2;
  if (int(*yResPtr) < actualHeight)
    *yOffsetPtr += (actualHeight - *yResPtr) / 2;

  // OpenGL initialization
  glViewport(0, 0, *xResPtr, *yResPtr);
  glClearColor(0.0, 0.0, 0.0, 0.0);
  glClearDepth(1.0);
  glDepthFunc(GL_LESS);
  glEnable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);

  // Clear both buffers to ensure a black border
  for (int i = 0; i < 3; i++)
  {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    SDL_GL_SwapWindow(s_window);
  }

  // Write back resolution parameters
  *xResPtr = (unsigned)xResF;
  *yResPtr = (unsigned)yResF;

  UINT32 correction = (UINT32)(((*yResPtr / yAr) * 2.) + 0.5); // UINT32 correction = (UINT32)(((*yResPtr / 384.) * 2.) + 0.5); // due to the 2D layer compensation (2 pixels off)

  glEnable(GL_SCISSOR_TEST);

  // Scissor box (to clip visible area)
  if (s_runtime_config["WideScreen"].ValueAsDefault<bool>(false))
  {
    glScissor(0 * aaValue, correction * aaValue, *totalXResPtr * aaValue, (*totalYResPtr - (correction * 2)) * aaValue);
  }
  else
  {
    glScissor((*xOffsetPtr + correction) * aaValue, (*yOffsetPtr + correction) * aaValue, (*xResPtr - (correction * 2)) * aaValue, (*yResPtr - (correction * 2)) * aaValue);
  }
  return Result::OKAY;
}

void RelaunchHidden(int argc, char **argv)
{
  // Check if already started in "hidden mode" (prevent infinite loop)
  // If "--hidden" is not in arguments, relaunch self in a hidden state
  bool isHidden = false;
  for (int i = 0; i < argc; i++)
  {
    if (std::string(argv[i]) == "--hidden")
      isHidden = true;
  }

  if (!isHidden)
  {
    // (the command line's first word is the child's argv[0]: "--hidden")
    std::string cmdLine = "--hidden";
    // 11/23 netlink: keep the lobby's message and our ini (-netlink-lobby=..., -ini=...); nothing else is passed on
    for (int i = 1; i < argc; i++)
    {
      std::string a = argv[i];
      // 12/15: the host screens too (with HideCMD on they opened the settings screen instead)
      if (a.rfind("-netlink-lobby=", 0) == 0 || a.rfind("-ini=", 0) == 0 || a == "-lobby" || a == "-host" || a == "-spikehost")   // 11/24: -lobby too
      {
        for (char &c : a)
          if (c == '"') c = '\'';
        cmdLine += " \"" + a + "\"";
      }
    }
    // Retrieve own executable path
    char szPath[MAX_PATH];
    GetModuleFileNameA(NULL, szPath, MAX_PATH);

    // Start a new instance of self with the CREATE_NO_WINDOW flag
    STARTUPINFOA si = {sizeof(si)};
    PROCESS_INFORMATION pi;
    if (CreateProcessA(szPath, (LPSTR)cmdLine.c_str(), NULL, NULL, FALSE,
                       CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
    {

      CloseHandle(pi.hProcess);
      CloseHandle(pi.hThread);
      exit(0); // The parent (with console window) terminates immediately
    }
  }
}

// static void GLAPIENTRY DebugCallback(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *message, const void *userParam)
//{
//   printf("OGLDebug:: 0x%X: %s\n", id, message);
// }

// In windows with an nvidia card (sorry not tested anything else) you can customise the resolution.
// This also allows you to set a totally custom refresh rate. Apparently you can drive most monitors at
// 57.5fps with no issues. Anyway this code will automatically pick up your custom refresh rate, and set it if it exists.
// If it doesn't exist, then it'll probably just default to 60 or whatever your refresh rate is.
static void SetFullScreenRefreshRate(double refreshRateHz)
{
  if (refreshRateHz > 57.0 && refreshRateHz < 58.0)
  {

    int display_in_use = 0; /* Only using first display */

    int display_mode_count = SDL_GetNumDisplayModes(display_in_use);
    if (display_mode_count < 1)
    {
      return;
    }

    for (int i = 0; i < display_mode_count; ++i)
    {

      SDL_DisplayMode mode;

      if (SDL_GetDisplayMode(display_in_use, i, &mode) != 0)
      {
        return;
      }

      if (SDL_BITSPERPIXEL(mode.format) >= 24 && (unsigned)mode.w == totalXRes && (unsigned)mode.h == totalYRes)
      {
        if (mode.refresh_rate == 57 || mode.refresh_rate == 58)
        {                                                         // nvidia is fairly flexible in what refresh rate windows will show, so we can match either 57 or 58,
          int result = SDL_SetWindowDisplayMode(s_window, &mode); // both are totally non standard frequencies and shouldn't be set incorrectly
          if (result == 0)
          {
            printf("Custom fullscreen mode set: %ix%i@%d Hz\n", mode.w, mode.h, mode.refresh_rate);
          }
          break;
        }
      }
    }
  }
}

/*
 * CreateGLScreen():
 *
 * Creates an OpenGL display surface of the requested size. xOffset and yOffset
 * are used to return a display surface offset (for OpenGL viewport commands)
 * because the actual drawing area may need to be adjusted to preserve the
 * Model 3 aspect ratio. The new resolution will be passed back as well -- both
 * the adjusted viewable area resolution and the total resolution.
 *
 * NOTE: keepAspectRatio should always be true. It has not yet been tested with
 * the wide screen hack.
 */
static Result CreateGLScreen(bool coreContext, bool quadRendering, const std::string &caption, bool focusWindow, unsigned *xOffsetPtr, unsigned *yOffsetPtr, unsigned *xResPtr, unsigned *yResPtr, unsigned *totalXResPtr, unsigned *totalYResPtr, bool keepAspectRatio, bool fullScreen)
{
  GLenum err;

  // Call only once per program session (this is because of issues with
  // DirectInput when the window is destroyed and a new one created). Use
  // ResizeGLScreen() to change resolutions instead.
  if (s_window != nullptr)
  {
    return ErrorLog("Internal error: CreateGLScreen() called more than once");
  }

  // Initialize video subsystem
  if (SDL_Init(SDL_INIT_VIDEO) != 0)
    return ErrorLog("Unable to initialize SDL video subsystem: %s\n", SDL_GetError());

  // Important GL attributes
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
  if (s_runtime_config["New3DEngine"].ValueAsDefault<bool>(true))
  {
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
  }
  else
  {
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  }
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

  if (coreContext)
  {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);

    if (quadRendering)
    {
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    }
    else
    {
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    }
  }

  // Set video mode
  s_window = SDL_CreateWindow(caption.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, *xResPtr, *yResPtr, SDL_WINDOW_OPENGL | (s_headless ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) | (fullScreen ? SDL_WINDOW_FULLSCREEN : 0));
  if (nullptr == s_window)
  {
    ErrorLog("Unable to create an OpenGL display: %s\n", SDL_GetError());
    return Result::FAIL;
  }

  if (focusWindow && !s_headless)
  {
    SDL_RaiseWindow(s_window);
  }

  // Create OpenGL context
  SDL_GLContext context = SDL_GL_CreateContext(s_window);
  if (nullptr == context)
  {
    ErrorLog("Unable to create OpenGL context: %s\n", SDL_GetError());
    return Result::FAIL;
  }

  // Set vsync
  SDL_GL_SetSwapInterval(s_runtime_config["VSync"].ValueAsDefault<bool>(false) ? 1 : 0);

  // Set the context as the current window context
  SDL_GL_MakeCurrent(s_window, context);

  // Initialize GLEW, allowing us to use features beyond OpenGL 1.2
  err = glewInit();
  if (GLEW_OK != err)
  {
    ErrorLog("OpenGL initialization failed: %s\n", glewGetErrorString(err));
    return Result::FAIL;
  }

  // print some basic GPU info
  GLint profile = 0;
  glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);

  printf("GPU info: %s ", glGetString(GL_VERSION));

  if (profile & GL_CONTEXT_CORE_PROFILE_BIT)
  {
    printf("(core profile)");
  }

  if (profile & GL_CONTEXT_COMPATIBILITY_PROFILE_BIT)
  {
    printf("(compatibility profile)");
  }

  printf("\n\n");

  // glDebugMessageCallback(DebugCallback, NULL);
  // glDebugMessageControl(GL_DONT_CARE,GL_DONT_CARE,GL_DONT_CARE, 0, 0, GL_TRUE);
  // glEnable(GL_DEBUG_OUTPUT);

  return SetGLGeometry(xOffsetPtr, yOffsetPtr, xResPtr, yResPtr, totalXResPtr, totalYResPtr, keepAspectRatio);
}

static void DestroyGLScreen()
{
  if (s_window != nullptr)
  {
    SDL_GL_DeleteContext(SDL_GL_GetCurrentContext());
    SDL_DestroyWindow(s_window);
  }
}

static Result ResizeGLScreen(unsigned *xOffsetPtr, unsigned *yOffsetPtr, unsigned *xResPtr, unsigned *yResPtr, unsigned *totalXResPtr, unsigned *totalYResPtr, bool keepAspectRatio, bool fullScreen)
{
  // Set full screen mode
  if (SDL_SetWindowFullscreen(s_window, fullScreen ? SDL_WINDOW_FULLSCREEN : 0) < 0)
  {
    ErrorLog("Unable to enter %s mode: %s\n", fullScreen ? "fullscreen" : "windowed", SDL_GetError());
    return Result::FAIL;
  }

  return SetGLGeometry(xOffsetPtr, yOffsetPtr, xResPtr, yResPtr, totalXResPtr, totalYResPtr, keepAspectRatio);
}

/*
 * PrintGLInfo():
 *
 * Queries and prints OpenGL information. A full list of extensions can
 * optionally be printed.
 */
static void PrintGLInfo(bool createScreen, bool infoLog, bool printExtensions)
{
  unsigned xOffset, yOffset, xRes = xAr, yRes = yAr, totalXRes, totalYRes; // unsigned xOffset, yOffset, xRes=496, yRes=384, totalXRes, totalYRes;
  if (createScreen)
  {
    if (Result::OKAY != CreateGLScreen(false, false, "Supermodel - Querying OpenGL Information...", false, &xOffset, &yOffset, &xRes, &yRes, &totalXRes, &totalYRes, false, false))
    {
      ErrorLog("Unable to query OpenGL.\n");
      return;
    }
  }

  GLint value;
  if (infoLog)
    InfoLog("OpenGL information:");
  else
    puts("OpenGL information:\n");
  const GLubyte *str = glGetString(GL_VENDOR);
  if (infoLog)
    InfoLog("  Vendor                   : %s", str);
  else
    printf("  Vendor                   : %s\n", str);
  str = glGetString(GL_RENDERER);
  if (infoLog)
    InfoLog("  Renderer                 : %s", str);
  else
    printf("  Renderer                 : %s\n", str);
  str = glGetString(GL_VERSION);
  if (infoLog)
    InfoLog("  Version                  : %s", str);
  else
    printf("  Version                  : %s\n", str);
  str = glGetString(GL_SHADING_LANGUAGE_VERSION);
  if (infoLog)
    InfoLog("  Shading Language Version : %s", str);
  else
    printf("  Shading Language Version : %s\n", str);
  glGetIntegerv(GL_MAX_ELEMENTS_VERTICES, &value);
  if (infoLog)
    InfoLog("  Maximum Vertex Array Size: %d vertices", value);
  else
    printf("  Maximum Vertex Array Size: %d vertices\n", value);
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &value);
  if (infoLog)
    InfoLog("  Maximum Texture Size     : %d texels", value);
  else
    printf("  Maximum Texture Size     : %d texels\n", value);
  glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &value);
  if (infoLog)
    InfoLog("  Maximum Vertex Attributes: %d", value);
  else
    printf("  Maximum Vertex Attributes: %d\n", value);
  glGetIntegerv(GL_MAX_VERTEX_UNIFORM_COMPONENTS, &value);
  if (infoLog)
    InfoLog("  Maximum Vertex Uniforms  : %d", value);
  else
    printf("  Maximum Vertex Uniforms  : %d\n", value);
  glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &value);
  if (infoLog)
    InfoLog("  Maximum Texture Img Units: %d", value);
  else
    printf("  Maximum Texture Img Units: %d\n", value);
  if (printExtensions)
  {
    str = glGetString(GL_EXTENSIONS);
    char *strLocal = (char *)malloc((strlen((char *)str) + 1) * sizeof(char));
    if (NULL == strLocal)
    {
      if (infoLog)
        InfoLog("  Supported Extensions     : %s", str);
      else
        printf("  Supported Extensions     : %s\n", str);
    }
    else
    {
      strcpy(strLocal, (char *)str);
      if (infoLog)
        InfoLog("  Supported Extensions     : %s", (strLocal = strtok(strLocal, " \t\n")));
      else
        printf("  Supported Extensions     : %s\n", (strLocal = strtok(strLocal, " \t\n")));
      char *strLocalTmp = strLocal;
      while ((strLocalTmp = strtok(NULL, " \t\n")) != NULL)
      {
        if (infoLog)
          InfoLog("                             %s", strLocalTmp);
        else
          printf("                             %s\n", strLocalTmp);
      }
    }
    free(strLocal);
  }
  if (infoLog)
    InfoLog("");
  else
    printf("\n");
}

#ifdef DEBUG
static void PrintBAT(unsigned regu, unsigned regl)
{
  uint32_t batu = ppc_read_spr(regu);
  uint32_t batl = ppc_read_spr(regl);
  uint32_t bepi = batu >> (31 - 14);
  uint32_t bl = (batu >> (31 - 29)) & 0x7ff;
  bool vs = batu & 2;
  bool vp = batu & 1;
  uint32_t brpn = batl >> (31 - 14);
  uint32_t wimg = (batl >> (31 - 28)) & 0xf;
  uint32_t pp = batl & 3;
  uint32_t size = (bl + 1) * 128 * 1024;
  uint32_t ea_base = bepi << (31 - 14);
  uint32_t ea_limit = ea_base + size - 1;
  uint32_t pa_base = brpn << (31 - 14);
  uint32_t pa_limit = pa_base + size - 1;
  printf("%08X-%08X -> %08X-%08X ", ea_base, ea_limit, pa_base, pa_limit);
  printf("%c%c%c%c ", (wimg & 8) ? 'W' : '-', (wimg & 4) ? 'I' : '-', (wimg & 2) ? 'M' : '-', (wimg & 1) ? 'G' : '-');
  printf("PP=");
  if (pp == 0)
    printf("NA");
  else if (pp == 2)
    printf("RW");
  else
    printf("RO");
  printf(" Vs=%d Vp=%d", vs, vp);
}
#endif

#ifdef DEBUG
static void DumpPPCRegisters(IBus *bus)
{
  for (int i = 0; i < 32; i += 4)
  {
    printf("R%d=%08X\tR%d=%08X\tR%d=%08X\tR%d=%08X\n",
           i + 0, ppc_get_gpr(i + 0),
           i + 1, ppc_get_gpr(i + 1),
           i + 2, ppc_get_gpr(i + 2),
           i + 3, ppc_get_gpr(i + 3));
  }
  printf("PC =%08X\n", ppc_get_pc());
  printf("LR =%08X\n", ppc_get_lr());
  printf("DBAT0U=%08X\tIBAT0U=%08X\n", ppc_read_spr(SPR603E_DBAT0U), ppc_read_spr(SPR603E_IBAT0U));
  printf("DBAT0L=%08X\tIBAT0L=%08X\n", ppc_read_spr(SPR603E_DBAT0L), ppc_read_spr(SPR603E_IBAT0L));
  printf("DBAT1U=%08X\tIBAT1U=%08X\n", ppc_read_spr(SPR603E_DBAT1U), ppc_read_spr(SPR603E_IBAT1U));
  printf("DBAT1L=%08X\tIBAT1L=%08X\n", ppc_read_spr(SPR603E_DBAT1L), ppc_read_spr(SPR603E_IBAT1L));
  printf("DBAT2U=%08X\tIBAT2U=%08X\n", ppc_read_spr(SPR603E_DBAT2U), ppc_read_spr(SPR603E_IBAT2U));
  printf("DBAT2L=%08X\tIBAT2L=%08X\n", ppc_read_spr(SPR603E_DBAT2L), ppc_read_spr(SPR603E_IBAT2L));
  printf("DBAT3U=%08X\tIBAT3U=%08X\n", ppc_read_spr(SPR603E_DBAT3U), ppc_read_spr(SPR603E_IBAT3U));
  printf("DBAT3L=%08X\tIBAT3L=%08X\n", ppc_read_spr(SPR603E_DBAT3L), ppc_read_spr(SPR603E_IBAT3L));
  for (int i = 0; i < 10; i++)
    printf("SR%d =%08X VSID=%06X\n", i, ppc_read_sr(i), ppc_read_sr(i) & 0x00ffffff);
  for (int i = 10; i < 16; i++)
    printf("SR%d=%08X VSID=%06X\n", i, ppc_read_sr(i), ppc_read_sr(i) & 0x00ffffff);
  printf("SDR1=%08X\n", ppc_read_spr(SPR603E_SDR1));
  printf("\n");
  printf("DBAT0: ");
  PrintBAT(SPR603E_DBAT0U, SPR603E_DBAT0L);
  printf("\n");
  printf("DBAT1: ");
  PrintBAT(SPR603E_DBAT1U, SPR603E_DBAT1L);
  printf("\n");
  printf("DBAT2: ");
  PrintBAT(SPR603E_DBAT2U, SPR603E_DBAT2L);
  printf("\n");
  printf("DBAT3: ");
  PrintBAT(SPR603E_DBAT3U, SPR603E_DBAT3L);
  printf("\n");
  printf("IBAT0: ");
  PrintBAT(SPR603E_IBAT0U, SPR603E_IBAT0L);
  printf("\n");
  printf("IBAT1: ");
  PrintBAT(SPR603E_IBAT1U, SPR603E_IBAT1L);
  printf("\n");
  printf("IBAT2: ");
  PrintBAT(SPR603E_IBAT2U, SPR603E_IBAT2L);
  printf("\n");
  printf("IBAT3: ");
  PrintBAT(SPR603E_IBAT3U, SPR603E_IBAT3L);
  printf("\n");
  printf("\n");
  /*
  printf("First PTEG:\n");
  uint32_t ptab = ppc_read_spr(SPR603E_SDR1) & 0xffff0000;
  for (int i = 0; i < 65536/8; i++)
  {
    uint64_t pte = bus->Read64(ptab + i*8);
    uint32_t vsid = (pte >> (32 + (31 - 24))) & 0x00ffffff;
    uint32_t rpn = pte & 0xfffff000;
    int wimg = (pte >> 3) & 0xf;
    bool v = pte & 0x8000000000000000ULL;
    printf("  %d: %016llX V=%d VSID=%06X RPN=%08X WIMG=%c%c%c%c\n", i, pte, v, vsid, rpn, (wimg&8)?'W':'-', (wimg&4)?'I':'-', (wimg&2)?'M':'-', (wimg&1)?'G':'-');
  }
  */
}
#endif

static void SaveFrameBuffer(const std::string &file)
{
  std::shared_ptr<uint8_t> pixels(new uint8_t[totalXRes * totalYRes * 4], std::default_delete<uint8_t[]>());
  glReadPixels(0, 0, totalXRes, totalYRes, GL_RGBA, GL_UNSIGNED_BYTE, pixels.get());
  Util::WriteSurfaceToBMP<Util::RGBA8>(file, pixels.get(), totalXRes, totalYRes, true);
}

void Screenshot()
{
  // Make a screenshot
  time_t now = std::time(nullptr);
  tm *ltm = std::localtime(&now);
  std::string file = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Screenshots)
                                    << "Screenshot_"
                                    << std::setfill('0') << std::setw(4) << (1900 + ltm->tm_year)
                                    << '-'
                                    << std::setw(2) << (1 + ltm->tm_mon)
                                    << '-'
                                    << std::setw(2) << ltm->tm_mday
                                    << "_("
                                    << std::setw(2) << ltm->tm_hour
                                    << '-'
                                    << std::setw(2) << ltm->tm_min
                                    << '-'
                                    << std::setw(2) << ltm->tm_sec
                                    << ").bmp";

  std::cout << "Screenshot created: " << file << std::endl;
  SaveFrameBuffer(file);
}

/******************************************************************************
 Render State Analysis
******************************************************************************/

#ifdef DEBUG

#include "Model3/Model3GraphicsState.h"
#include "OSD/SDL/PolyAnalysis.h"
#include <filesystem>
#include <fstream>

static std::string s_gfxStatePath;
static const std::string k_gfxAnalysisPath = "GraphicsAnalysis/";

static std::string GetFileBaseName(const std::string &file)
{
  return std::filesystem::path(file).filename().string();
}

static void TestPolygonHeaderBits(IEmulator *Emu)
{
  const static std::vector<uint32_t> unknownPolyBits{
      0xffffffff,
      0x000000ab, // actual color
      0x000000fc,
      0x000000c0,
      0x000000a0,
      0xffffff60,
      0xff0300ff // contour, luminous, etc.
  };

  const std::vector<uint32_t> unknownCullingNodeBits{
      0xffffffff,
      0x00000000,
      0x00000000,
      0x00000000,
      0x00000000,
      0x00000000,
      0x00000000,
      0x00000000,
      0x00000000,
      0x00000000};

  GLint readBuffer;
  glGetIntegerv(GL_READ_BUFFER, &readBuffer);
  glReadBuffer(GL_FRONT);

  // Render separate image for each unknown bit
  s_runtime_config.Set("Debug/ForceFlushModels", true);
  for (int idx = 0; idx < 7; idx++)
  {
    for (int bit = 0; bit < 32; bit++)
    {
      uint32_t mask = 1 << bit;
      s_runtime_config.Set("Debug/HighlightPolyHeaderIdx", idx);
      s_runtime_config.Set("Debug/HighlightPolyHeaderMask", mask);
      if ((unknownPolyBits[idx] & mask))
      {
        Emu->RenderFrame();
        std::string file = Util::Format() << k_gfxAnalysisPath << GetFileBaseName(s_gfxStatePath) << "." << "poly" << "." << idx << "_" << Util::Hex(mask) << ".bmp";
        SaveFrameBuffer(file);
      }
    }
  }

  for (int idx = 0; idx < 10; idx++)
  {
    for (int bit = 0; bit < 32; bit++)
    {
      uint32_t mask = 1 << bit;
      s_runtime_config.Set("Debug/HighlightCullingNodeIdx", idx);
      s_runtime_config.Set("Debug/HighlightCullingNodeMask", mask);
      if ((unknownCullingNodeBits[idx] & mask))
      {
        Emu->RenderFrame();
        std::string file = Util::Format() << k_gfxAnalysisPath << GetFileBaseName(s_gfxStatePath) << "." << "culling" << "." << idx << "_" << Util::Hex(mask) << ".bmp";
        SaveFrameBuffer(file);
      }
    }
  }

  glReadBuffer(readBuffer);

  // Generate the HTML GUI
  std::string file = Util::Format() << k_gfxAnalysisPath << "_" << GetFileBaseName(s_gfxStatePath) << ".html";
  std::ofstream fs(file);
  if (!fs.good())
    ErrorLog("Unable to open '%s' for writing.", file.c_str());
  else
  {
    std::string contents = s_polyAnalysisHTMLPrologue;
    contents += "    var g_file_base_name = '" + GetFileBaseName(s_gfxStatePath) + "';\n";
    contents += "    var g_unknown_poly_bits = [" + std::string(Util::Format(",").Join(unknownPolyBits)) + "];\n";
    contents += "    var g_unknown_culling_bits = [" + std::string(Util::Format(",").Join(unknownCullingNodeBits)) + "];\n";
    contents += s_polyAnalysisHTMLEpilogue;
    fs << contents;
    printf("Produced: %s\n", file.c_str());
  }
}

#endif

/******************************************************************************
 Save States and NVRAM

 Save states and NVRAM use the same basic format. When anything changes that
 breaks compatibility with previous versions of Supermodel, the save state
 and NVRAM version numbers must be incremented as needed.

 Header block name: "Supermodel Save State" or "Supermodel NVRAM State"
 Data: Save state file version (4-byte integer), ROM set ID (up to 9 bytes,
 including terminating \0).

 Different subsystems output their own blocks.
******************************************************************************/

static const int STATE_FILE_VERSION = 6; // save state file version
static const int NVRAM_FILE_VERSION = 0; // NVRAM file version
static unsigned s_saveSlot = 0;          // save state slot #
#include "Network/Netlink.h"
#include "OSD/SDL/PonUI.h"
#include "Model3/SimNetBoard.h"
#include "Stream/Satellite.h"
#include "Stream/DiscordAuth.h"
#include "Stream/Http.h"      // 12/11: the Discord icons on the name tags
#include "Stream/Secrets.h"
#include "Graphics/stb_image.h"
#include <map>
#include <thread>
// 11/23 netlink phase 3: a NETLINK slot chosen in the lobby runs the ROM here as that slot's clone; when the game ends
// (left, kicked, the host gone) this process starts itself again with the lobby and why (-netlink-lobby=<why>).
static bool s_netlinkFromLobby = false;
static uint64_t s_slotChosenTick = 0;          // 11/24: GetTickCount64() when the NETLINK slot was chosen in the lobby
static bool s_netlinkHud = false;               // F3: the frame rate, and the latency in a netlink / netplay game
static double s_fps = 0.0;                      // measured every second (the number of ShowFrameRate; 0 = not yet)
static int s_netlinkBuffer = 1;                 // ini NetlinkBuffer: frames kept in hand (0..2, default 1)
static std::string s_netlinkLeave;              // why we left (empty: the player closed the game)
static std::thread s_watchMapThread;            // 12/05: opens the spectator port (an online room's node with NetlinkWatchPort)
static int s_watchMapPort = 0;
static std::string s_netlinkLobbyMessage;       // -netlink-lobby=: open the lobby with this at start-up
static bool s_spikeHostAtStart = false;         // 12/15: -spikehost: the host screen's Spikeout mode
static bool s_hostAtStart = false;              // netplay step 2: -host: open the host screen (Stream/HostScreen.h) at start-up
static bool s_lobbyAtStart = false;             // 11/24: -lobby: open the lobby at start-up
static std::vector<std::string> s_netlinkPassArgs;   // our own options to give the new process (-ini=...)
#ifdef _WIN32
static HANDLE s_clientMutex = nullptr;          // "one client per PC" (released just before starting the lobby again)
#endif

static void NetlinkReturnToLobby(const std::string &why)
{
#ifdef _WIN32
  if (s_clientMutex)
  {
    CloseHandle(s_clientMutex);
    s_clientMutex = nullptr;
  }
  char exe[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  std::string msg = why.empty() ? std::string("You left the game.") : why;
  for (char &c : msg)
    if (c == '"') c = '\'';
  std::string cmd = std::string("\"") + exe + "\" \"-netlink-lobby=" + msg + "\"";
  for (const auto &a : s_netlinkPassArgs)
    cmd += " \"" + a + "\"";
  STARTUPINFOA si = {};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {};
  if (CreateProcessA(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
  {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  }
#endif
}
// 11/23 main6: save / load on the same frame on every linked node (Network/SimNetBoard.cpp)
extern bool g_netStateSyncOn;
extern bool g_spkResetWanted; // Model3.cpp, 12/27: a new NVRAM has got its COMM ID, start the game again
extern bool g_skipTileDraw;   // Model3.cpp, 11/27: no 2D line drawing when Headless
extern int g_netStateReq, g_netStateReqSlot;
extern int g_netStateDo, g_netStateDoSlot;

// Netplay step 1: one emulated frame. The determinism test (Netplay/DetTest.h) records / replaces the inputs
// before it and hashes the state after it; HOME starts the test.
// Netplay step 2 (Netplay/Netplay.h): a client sends its controls and plays the frame with the host's record of
// it - when that has not come yet (waits up to 40 ms) the last picture is drawn again; the host puts the seats'
// controls on the inputs, sends the record, and after the frame the states / hash checks.
static void RunEmuFrame(IEmulator *Model3, CInputs *Inputs)
{
  if (Netplay::ClientOn())
  {
    Netplay::ClientSendPad(Inputs);
    if (!Netplay::ClientReady(40))
    {
      Model3->RenderFrame();
      return;
    }
    Netplay::ClientApply(Inputs);
    Model3->RunFrame();
    return;
  }
  Netplay::HostBeforeFrame(Inputs);
  DetTest::BeforeFrame(Inputs);
  Model3->RunFrame();
  if (DetTest::On())
    DetTest::AfterFrame(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_HOME] != 0);
  Netplay::HostAfterFrame();
  if (g_spkResetWanted)
  {
    g_spkResetWanted = false;
    Model3->PauseThreads();
    Model3->Reset();
    Model3->ResumeThreads();
  }
}

// 11/24: mem != nullptr = save into / load from memory (file_path is only a name for the log)
static int s_sharedNode = 0;	// 12/27 ini SharedNode (the host screen's STANDALONE): this cabinet's number when several run in one folder
static std::string NodeSuffix() { return s_sharedNode > 1 ? "_" + std::to_string(s_sharedNode) : std::string(); }

static void SaveState(IEmulator *Model3, std::string file_path = std::string(), std::vector<char> *mem = nullptr, bool quiet = false)
{
  CBlockFile SaveState;

  if (file_path.empty())
    file_path = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Saves) << Model3->GetGame().name << NodeSuffix() << ".st" << s_saveSlot;
  if (Result::OKAY != (mem ? SaveState.Create(*mem, "Supermodel Save State", "Supermodel Version " + SupermodelVersion())
                           : SaveState.Create(file_path, "Supermodel Save State", "Supermodel Version " + SupermodelVersion())))
  {
    ErrorLog("Unable to save state to '%s'.", file_path.c_str());
    return;
  }

  // Write file format version and ROM set ID to header block
  int32_t fileVersion = STATE_FILE_VERSION;
  SaveState.Write(&fileVersion, sizeof(fileVersion));
  SaveState.Write(Model3->GetGame().name);

  // Save state
  Model3->SaveState(&SaveState);
  SaveState.Close();
  if (quiet)   // (the determinism test saves every few frames)
    return;
  printf("Saved state to '%s'.\n", file_path.c_str());
  InfoLog("Saved state to '%s'.", file_path.c_str());
}

static void LoadState(IEmulator *Model3, std::string file_path = std::string(), const std::vector<char> *mem = nullptr, bool quiet = false)
{
  CBlockFile SaveState;

  // Generate file path
  if (file_path.empty())
    file_path = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Saves) << Model3->GetGame().name << NodeSuffix() << ".st" << s_saveSlot;

  // Open and check to make sure format is correct
  if (Result::OKAY != (mem ? SaveState.Load(*mem) : SaveState.Load(file_path)))
  {
    ErrorLog("Unable to load state from '%s'.", file_path.c_str());
    return;
  }

  if (Result::OKAY != SaveState.FindBlock("Supermodel Save State"))
  {
    ErrorLog("'%s' does not appear to be a valid save state file.", file_path.c_str());
    return;
  }

  int32_t fileVersion;
  SaveState.Read(&fileVersion, sizeof(fileVersion));
  if (fileVersion != STATE_FILE_VERSION)
  {
    ErrorLog("'%s' is incompatible with this version of Supermodel.", file_path.c_str());
    return;
  }

  // Load
  Model3->LoadState(&SaveState);
  SaveState.Close();
  if (quiet)
    return;
  printf("Loaded state from '%s'.\n", file_path.c_str());
  InfoLog("Loaded state from '%s'.", file_path.c_str());
}

// The whole machine saved into / loaded from memory, between frames (the determinism test, netplay)
static Netplay::StateIO MakeStateIO(IEmulator *Model3, const char *what)
{
  Netplay::StateIO io;
  io.save = [Model3, what](std::vector<char> &mem)
  {
    Model3->PauseThreads();
    SaveState(Model3, what, &mem, true);
    Model3->ResumeThreads();
    return !mem.empty();
  };
  io.load = [Model3, what](const std::vector<char> &mem)
  {
    if (mem.empty())
      return false;
    Model3->PauseThreads();
    LoadState(Model3, what, &mem, true);
    Model3->ResumeThreads();
    return true;
  };
  return io;
}

// Netplay step 2: the rooms of a hosted one-cabinet game - a session per seat and, if the entry-ticket server lets
// this PC host online, the seats in the lobby (as NETLINK slots of this game) and their ports through UPnP.
// Without that the host still takes players from this PC and the home network.
static void NetplayStartRooms(const std::string &gameName, int seats)
{
  bool unreadable = false;
  const std::string pw = RoomPassword::FromIni(s_runtime_config["StreamPassword"].ValueAsDefault<std::string>(""), &unreadable);
  if (unreadable)
    printf("[Netplay] StreamPassword cannot be decrypted -> nobody can join. Set it again.\n");
  const bool online = Ticket::HostAllowed();
  if (!online)
    printf("[Netplay] The entry-ticket server did not allow an online host: this PC and the home network only.\n");
  const std::string serverName = s_runtime_config["ServerName"].ValueAsDefault<std::string>("");
  for (int seat = 1; seat <= seats && seat <= Netplay::kMaxSeats; seat++)
  {
    SessionServer::Callbacks cb;
    cb.onConnected = [seat](const std::string &name, const std::string &ip) {
      printf("[Netplay] Seat %d: %s is in the room\n", seat, name.c_str());
#ifdef SUPERMODEL_WIN32
      s_npSlot[seat - 1].SetSlotClientCount(seat, 1);
      s_npSlot[seat - 1].SetSlotPlayer(seat, name);
      s_npSlot[seat - 1].SetSlotOccupied();
#endif
    };
    cb.onDisconnected = [seat](const char *why) {
      printf("[Netplay] Seat %d: the player left the room (%s)\n", seat, why ? why : "");
      Netplay::HostKick(seat);   // the game data stops with the session
#ifdef SUPERMODEL_WIN32
      s_npSlot[seat - 1].SetSlotClientCount(seat, 0);
      s_npSlot[seat - 1].SetSlotPlayer(seat, "");
      s_npSlot[seat - 1].SetSlotAvailable();
#endif
    };
    SessionServer &ss = s_npSession[seat - 1];
    ss.SetPassword(pw);
    ss.SetNetlink(true);   // (the clients say codecs = 0: no video)
    ss.SetWatch(true);     // the lobby's WATCH (not with a password, SessionServer)
    const int base = StreamProto::SlotBasePort(seat);
    if (!ss.Start(seat, base + StreamProto::PORT_SESSION, base + StreamProto::PORT_INPUT, 0, 0, "H264", cb))
    {
      printf("[Netplay] Seat %d: the room session could not start (UDP ports %d / %d)\n", seat, base + StreamProto::PORT_INPUT, base + StreamProto::PORT_SESSION);
      continue;
    }
    s_npSeats = seat;
#ifdef SUPERMODEL_WIN32
    if (online)
    {
      UPnPHelper::netlinkTcp = true;   // TCP base + 2 too: seat 1's is the game data port (Netplay::kDefaultPort)
      s_npSlot[seat - 1].SetNetlink(true);
      s_npSlot[seat - 1].SetLocked(!pw.empty());
      s_npSlot[seat - 1].StartStreaming(seat);
      s_npSlot[seat - 1].StartFirebaseAsync(gameName, serverName);
    }
#endif
  }
  // spectators from the internet show an entry ticket that names this address
  if (online && pw.empty() && Ticket::Configured())
    s_npPublicThread = std::thread([]() {
      const std::string ip = FirebaseMatchingCpp::GetExternalIp();
      std::lock_guard<std::mutex> lk(s_npPublicLock);
      s_npPublicIp = ip;
    });
}

// A spectator from the internet answered the host's nonce with this entry ticket (signature + payload): "" = fine
static std::string NetplayCheckSpectator(uint32_t nonce, const std::string &ticket, std::string &name)
{
  std::string myIp;
  {
    std::lock_guard<std::mutex> lk(s_npPublicLock);
    myIp = s_npPublicIp;
  }
  if (myIp.empty())
    return "this room takes no spectators from the internet";
  if ((int) ticket.size() <= Ticket::kSigLength)
    return "please log in to Discord (top of the lobby) to watch over the internet";
  Ticket::Info info;
  if (ticket.size() > (size_t) (Ticket::kSigLength + Ticket::kMaxPayload) ||
      !Ticket::Verify(ticket.substr(Ticket::kSigLength), ticket.substr(0, Ticket::kSigLength), info) || info.nonce != nonce ||
      info.slot != StreamProto::kWatchTicketSlot || info.host != myIp || (long long) time(nullptr) > info.exp + 300)
    return "the entry ticket was not accepted, please try again";
  name = info.name;
  return std::string();
}

static void NetplayStopRooms()
{
  if (s_npPublicThread.joinable())
    s_npPublicThread.join();
  {
    std::lock_guard<std::mutex> lk(s_npPublicLock);
    s_npPublicIp.clear();
  }
  for (int i = 0; i < s_npSeats; i++)
  {
    s_npSession[i].Stop();
#ifdef SUPERMODEL_WIN32
    s_npSlot[i].Shutdown();
#endif
  }
  s_npSeats = 0;
}

static void SaveNVRAM(IEmulator *Model3)
{
  if (s_sharedNode > 1)
    return;   // 12/27: a further cabinet of the host's STANDALONE link runs in slot 1's folder - the file is slot 1's
  CBlockFile NVRAM;

  std::string file_path = Util::Format() << FileSystemPath::GetPath(FileSystemPath::NVRAM) << Model3->GetGame().name << s_nvramSuffix << ".nv";
  if (Result::OKAY != NVRAM.Create(file_path, "Supermodel NVRAM State", "Supermodel Version " + SupermodelVersion()))
  {
    ErrorLog("Unable to save NVRAM to '%s'. Make sure directory exists!", file_path.c_str());
    return;
  }

  // Write file format version and ROM set ID to header block
  int32_t fileVersion = NVRAM_FILE_VERSION;
  NVRAM.Write(&fileVersion, sizeof(fileVersion));
  NVRAM.Write(Model3->GetGame().name);

  // Save NVRAM
  Model3->SaveNVRAM(&NVRAM);
  NVRAM.Close();
  InfoLog("Saved NVRAM to '%s'.", file_path.c_str());
}

static void LoadNVRAM(IEmulator *Model3)
{
  CBlockFile NVRAM;

  // Generate file path
  std::string file_path = Util::Format() << FileSystemPath::GetPath(FileSystemPath::NVRAM) << Model3->GetGame().name << s_nvramSuffix << ".nv";

  // Open and check to make sure format is correct
  if (Result::OKAY != NVRAM.Load(file_path))
  {
    // ErrorLog("Unable to restore NVRAM from '%s'.", filePath);
    return;
  }

  if (Result::OKAY != NVRAM.FindBlock("Supermodel NVRAM State"))
  {
    ErrorLog("'%s' does not appear to be a valid NVRAM file.", file_path.c_str());
    return;
  }

  int32_t fileVersion;
  NVRAM.Read(&fileVersion, sizeof(fileVersion));
  if (fileVersion != NVRAM_FILE_VERSION)
  {
    ErrorLog("'%s' is incompatible with this version of Supermodel.", file_path.c_str());
    return;
  }

  // Load
  Model3->LoadNVRAM(&NVRAM);
  NVRAM.Close();
  InfoLog("Loaded NVRAM from '%s'.", file_path.c_str());
}

/*
static void PrintGLError(GLenum error)
{
  switch (error)
  {
  case GL_INVALID_ENUM:       printf("invalid enum\n"); break;
  case GL_INVALID_VALUE:      printf("invalid value\n"); break;
  case GL_INVALID_OPERATION:  printf("invalid operation\n"); break;
  case GL_STACK_OVERFLOW:     printf("stack overflow\n"); break;
  case GL_STACK_UNDERFLOW:    printf("stack underflow\n"); break;
  case GL_OUT_OF_MEMORY:      printf("out of memory\n"); break;
  case GL_TABLE_TOO_LARGE:    printf("table too large\n"); break;
  case GL_NO_ERROR:           break;
  default:                    printf("unknown error\n"); break;
  }
}
*/

/******************************************************************************
 Video Callbacks
******************************************************************************/

static CInputs *videoInputs = NULL;
static uint32_t currentInputs = 0;

bool BeginFrameVideo()
{
  return !s_headless;   // 11/24 Headless: no drawing at all
}

/*
 * 11/15 Spikeout AITargetMarker (Model3.cpp fills g_spkMarker; New3D.cpp g_spkMainVp): on a bot cabinet, a ball in
 * the bot's own colour above the enemy it is after, and a thin line to it from above its own head. Drawn over the
 * finished picture (no depth test), with the game camera (fa_camera pos +0x10, interest +0x404) and the frustum of
 * New3D's full-screen viewport. Camera right = (-fz, 0, fx) - the same axes the bot's lever uses (calibrated).
 */
struct SpikeoutMarker { uint32_t f; int on; float cam[3], itr[3], me[3], tg[3]; unsigned colour; };
extern SpikeoutMarker g_spkMarker;
namespace New3D { extern float g_spkMainVp[9]; extern float g_spkEyeMat[17]; extern float g_spkEyeVp[9]; }
using New3D::g_spkMainVp;
using New3D::g_spkEyeMat;
using New3D::g_spkEyeVp;

// 12/05 (owner): name tags over the players' heads (Model3.cpp SpikeoutNameTagsUpdate fills g_spkNameTags each frame).
// Drawn with ImGui into our window (F4 here) and into the stream picture (F4 on the stream client -> META_NAMES).
// ini NameTags = 1: on at start (12/29, owner: off unless asked for); NameTagSelf = 0: not over our own player.
struct SpkNameTag { float pos[3]; int slot; bool bot; char name[132]; int col; int hp, hpMax; int sp; bool boss; bool mob; int chr; bool help; uint8_t av[25]; };   // 12/11: av = the player's Discord avatar (link record +0x2DC)   // 12/07: mob = small fry; chr = the player's character (Rob +0x3F00)   // col: costume colour 0-7; hp / hpMax: Rob +0x3F02 / +0x3F04; sp: special stock +0x3F25 (12/05)
struct SpkNameTags { uint32_t f; int n; int self; float cam[3], itr[3]; SpkNameTag t[28]; };   // 12/07: 8 players + the enemies (slots up to 19)
extern SpkNameTags g_spkNameTags;
extern SpkNameTags g_spkNameTagHist[4];
extern volatile unsigned g_spkNameTagHi;
void SpikeoutSetPlayerName(const std::string &name);
void SpikeoutSetNetlinkClientName(const std::string &name);
void SpikeoutSetPlayerAvatar(const uint8_t av[25]);   // 12/11: Model3.cpp
// 12/11 (owner): our Discord icon for the tags (link record +0x2DC, Model3.cpp): ID, hash, flags - from the member check
static void SpkBuildAvatar(const std::string &id, const std::string &avh, bool gav, uint8_t av[25])
{
  memset(av, 0, 25);
  const unsigned long long uid = strtoull(id.c_str(), nullptr, 10);
  for (int i = 0; i < 8; i++) av[i] = (uint8_t) (uid >> (56 - 8 * i));
  av[24] = uid ? 1 : 0;
  std::string hx = avh;
  if (hx.size() == 34 && hx.compare(0, 2, "a_") == 0) { hx = hx.substr(2); av[24] |= 4; }
  bool ok = hx.size() == 32;
  for (int i = 0; ok && i < 16; i++)
  {
    unsigned v = 0;
    ok = sscanf(hx.c_str() + 2 * i, "%2x", &v) == 1;
    av[8 + i] = (uint8_t) v;
  }
  if (ok) av[24] |= 2 | (gav ? 8 : 0);
  else { memset(av + 8, 0, 16); av[24] &= 1; }
}
// 12/07 (owner): F4 cycles the tags: 0 everyone + bosses + small fry, 1 all but our own player + bosses + small fry,
// 2 bosses + small fry, 3 bosses only, 4 none
static int s_tagModeLocal = 0, s_tagModeStream = 0;
static bool s_tagNamesLocal = true;   // 12/10 (owner): Tab = the names on our window on / off (the HP bar and the special marks stay)
static const char *const kTagModeName[5] = { "everyone + bosses + small fry", "all but self + bosses + small fry", "bosses + small fry", "bosses only", "off" };
static ImFont *s_tagFont = nullptr;
// 12/27 (owner): what F2 / F4 just switched to, on our window for two seconds
static std::string s_modeNotice;
static Uint32 s_modeNoticeAt = 0;
static void ShowModeNotice(const std::string &text) { s_modeNotice = text; s_modeNoticeAt = SDL_GetTicks(); }
static bool ModeNoticeOn() { return !s_modeNotice.empty() && SDL_GetTicks() - s_modeNoticeAt < 2000; }
static void DrawModeNotice(int w, int h)
{
  if (!ModeNoticeOn()) return;
  ImFont *font = s_tagFont ? s_tagFont : ImGui::GetFont();
  const float size = std::max(18.0f, h / 26.0f), pad = size * 0.5f;
  const ImVec2 t = font->CalcTextSizeA(size, FLT_MAX, 0.0f, s_modeNotice.c_str());
  const ImVec2 at((w - t.x) * 0.5f, h * 0.27f);
  ImDrawList *dl = ImGui::GetForegroundDrawList();
  dl->AddRectFilled(ImVec2(at.x - pad, at.y - pad * 0.6f), ImVec2(at.x + t.x + pad, at.y + t.y + pad * 0.6f), IM_COL32(0, 0, 0, 180), pad * 0.6f);
  dl->AddText(font, size, at, IM_COL32(255, 255, 255, 255), s_modeNotice.c_str());
}
// 12/11 (owner: "the Discord profile icon on the tag, left of the HP bar"): the avatar picture from Discord's CDN, fetched once
// per picture in the background (64 px PNG), turned into a GL texture here (the drawing thread). av = link record +0x2DC
// (Model3.cpp): user ID, hash, flags 1 set / 2 hash / 4 "a_" / 8 the server avatar; no hash = Discord's default picture
struct SpkAvTex { int st; GLuint tex; std::vector<unsigned char> px; int w, h; };   // st: 0 fetching, 1 pixels, 2 texture, 3 none
static std::mutex s_avMx;
static std::map<std::string, SpkAvTex> s_avTex;
static GLuint SpkAvatarTex(const uint8_t *av, int botSlot = -1)
{
  std::string path;
  uint64_t id = 0;
  if (botSlot >= 0)   // 12/11 (owner): a bot - Discord's default picture (the 6 colours by slot: 0 blue .. 5 pink)
    path = "/embed/avatars/" + std::to_string(botSlot % 6) + ".png";
  else
  {
  if (!(av[24] & 1)) return 0;
  for (int i = 0; i < 8; i++) id = (id << 8) | av[i];
  if (!id) return 0;
  }
  const std::string ids = std::to_string((unsigned long long) id);
  if (!path.empty()) {}
  else if (av[24] & 2)
  {
    char hx[33];
    for (int i = 0; i < 16; i++) snprintf(hx + 2 * i, 3, "%02x", av[8 + i]);
    const std::string h = std::string((av[24] & 4) ? "a_" : "") + hx;
    if ((av[24] & 8) && !StreamSecrets::Get().discordGuildId.empty())
      path = "/guilds/" + StreamSecrets::Get().discordGuildId + "/users/" + ids + "/avatars/" + h + ".png?size=64";
    else
      path = "/avatars/" + ids + "/" + h + ".png?size=64";
  }
  else
    path = "/embed/avatars/" + std::to_string((unsigned) ((id >> 22) % 6)) + ".png";
  std::lock_guard<std::mutex> lk(s_avMx);
  auto it = s_avTex.find(path);
  if (it == s_avTex.end())
  {
    if (s_avTex.size() >= 64) return 0;
    s_avTex[path] = SpkAvTex{ 0, 0, {}, 0, 0 };
    std::thread([path]() {
      std::string body;
      const int st = StreamHttp::Request(L"cdn.discordapp.com", L"GET", path, "", "", &body, 8000);
      int w = 0, h = 0, n = 0;
      unsigned char *px = st == 200 && !body.empty() ? stbi_load_from_memory((const unsigned char *) body.data(), (int) body.size(), &w, &h, &n, 4) : nullptr;
      std::lock_guard<std::mutex> lk2(s_avMx);
      SpkAvTex &e = s_avTex[path];
      if (px && w > 0 && h > 0) { e.px.assign(px, px + (size_t) w * h * 4); e.w = w; e.h = h; e.st = 1; }
      else e.st = 3;
      if (px) stbi_image_free(px);
      printf("[NameTags] Discord icon: HTTP %d%s\n", st, e.st == 1 ? "" : " (not shown)");
    }).detach();
    return 0;
  }
  SpkAvTex &e = it->second;
  if (e.st == 1)
  {
    GLint prev = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    glGenTextures(1, &e.tex);
    glBindTexture(GL_TEXTURE_2D, e.tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, e.w, e.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, e.px.data());
    glBindTexture(GL_TEXTURE_2D, (GLuint) prev);
    std::vector<unsigned char>().swap(e.px);
    e.st = 2;
  }
  return e.st == 2 ? e.tex : 0;
}

// 12/22 (owner): ini HitSpheres = 1 - the hit spheres (Model3.cpp SpkHitVizFill) over the picture, from the same frame as the
// name tags (the one whose camera is the picture's): red = a Spikers Battle player's attack, yellow = another player's attack,
// blue = an enemy's body
struct SpkHitViz { int n; float p[320][4]; uint8_t kind[320]; };
extern SpkHitViz g_spkHitVizHist[4];
extern bool g_spkHitViz;
static void DrawHitSpheres()
{
  if (g_spkEyeMat[16] == 0.0f || g_spkEyeVp[8] == 0.0f) return;
  float E[16];
  memcpy(E, g_spkEyeMat, sizeof(E));
  float eye[3];
  for (int c = 0; c < 3; c++)
    eye[c] = -(E[c * 4 + 0] * E[12] + E[c * 4 + 1] * E[13] + E[c * 4 + 2] * E[14]);
  const unsigned hiNow = g_spkNameTagHi;
  unsigned pick = (hiNow - 1) & 3;
  float best = 1e30f;
  for (unsigned k = 1; k <= 4 && k <= hiNow; k++)
  {
    const SpkNameTags &h = g_spkNameTagHist[(hiNow - k) & 3];
    const float dx = h.cam[0] - eye[0], dy = h.cam[1] - eye[1], dz = h.cam[2] - eye[2];
    const float d = dx * dx + dy * dy + dz * dz;
    if (d < best - 1e-6f) { best = d; pick = (hiNow - k) & 3; }
  }
  const SpkHitViz &v = g_spkHitVizHist[pick];
  const float L = g_spkEyeVp[0], R = g_spkEyeVp[1], B = g_spkEyeVp[2], T = g_spkEyeVp[3];
  const float a = (float) (aaValue > 0 ? aaValue : 1);
  const float vx = g_spkEyeVp[4] / a, vy = g_spkEyeVp[5] / a, vw = g_spkEyeVp[6] / a, vh = g_spkEyeVp[7] / a;
  if (vw <= 0 || vh <= 0 || R == L || T == B) return;
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  ImDrawList *dl = ImGui::GetForegroundDrawList();
  dl->PushClipRect(ImVec2(std::floor(vx), std::floor(disp.y - (vy + vh))), ImVec2(std::ceil(vx + vw), std::ceil(disp.y - vy)), true);
  for (int i = 0; i < v.n && i < 320; i++)
  {
    const float *p = v.p[i];
    const float ex = E[0] * p[0] + E[4] * p[1] + E[8] * p[2] + E[12];
    const float ey = E[1] * p[0] + E[5] * p[1] + E[9] * p[2] + E[13];
    const float ez = -(E[2] * p[0] + E[6] * p[1] + E[10] * p[2] + E[14]);
    if (ez < 0.2f) continue;
    const float nx = (2.0f * (ex / ez) - (R + L)) / (R - L);
    const float ny = (2.0f * (ey / ez) - (T + B)) / (T - B);
    const float sx = vx + (nx + 1.0f) * 0.5f * vw;
    const float sy = disp.y - (vy + (ny + 1.0f) * 0.5f * vh);
    const float sr = p[3] / ez * vw / (R - L);
    if (sr < 1.0f || sr > disp.y) continue;
    const ImU32 fill = v.kind[i] == 1 ? IM_COL32(255, 40, 40, 70) : v.kind[i] == 2 ? IM_COL32(255, 220, 40, 60) : IM_COL32(60, 140, 255, 50);
    const ImU32 line = v.kind[i] == 1 ? IM_COL32(255, 60, 60, 230) : v.kind[i] == 2 ? IM_COL32(255, 230, 60, 200) : IM_COL32(80, 160, 255, 180);
    dl->AddCircleFilled(ImVec2(sx, sy), sr, fill, 24);
    dl->AddCircle(ImVec2(sx, sy), sr, line, 24, 1.5f);
  }
  dl->PopClipRect();
}

static void DrawNameTags(int mode, bool names = true)
{
  // 12/05 (owner): the world -> eye matrix and frustum the 3D world of this picture was drawn with (New3D.cpp), not the
  // game's camera from RAM - the tags stay on the models. The game's RAM runs a frame (or so) ahead of the picture: of the
  // last 4 frames' Rob positions, the one whose camera is the picture's camera is used
  if (g_spkEyeMat[16] == 0.0f || g_spkEyeVp[8] == 0.0f) return;
  float E[16];
  memcpy(E, g_spkEyeMat, sizeof(E));
  float eye[3];
  for (int c = 0; c < 3; c++)
    eye[c] = -(E[c * 4 + 0] * E[12] + E[c * 4 + 1] * E[13] + E[c * 4 + 2] * E[14]);
  const unsigned hiNow = g_spkNameTagHi;
  SpkNameTags nt = g_spkNameTagHist[(hiNow - 1) & 3];
  float best = 1e30f;
  for (unsigned k = 1; k <= 4 && k <= hiNow; k++)
  {
    const SpkNameTags &h = g_spkNameTagHist[(hiNow - k) & 3];
    const float dx = h.cam[0] - eye[0], dy = h.cam[1] - eye[1], dz = h.cam[2] - eye[2];
    const float d = dx * dx + dy * dy + dz * dz;
    if (d < best - 1e-6f) { best = d; nt = h; }
  }
  if (nt.n <= 0) return;
  const float L = g_spkEyeVp[0], R = g_spkEyeVp[1], B = g_spkEyeVp[2], T = g_spkEyeVp[3];
  const float a = (float) (aaValue > 0 ? aaValue : 1);
  const float vx = g_spkEyeVp[4] / a, vy = g_spkEyeVp[5] / a, vw = g_spkEyeVp[6] / a, vh = g_spkEyeVp[7] / a;
  if (vw <= 0 || vh <= 0 || R == L || T == B) return;
  const ImVec2 disp = ImGui::GetIO().DisplaySize;
  ImFont *font = s_tagFont ? s_tagFont : ImGui::GetFont();
  const float size = std::min(34.0f, std::max(13.0f, disp.y * 0.032f));
  struct Item { float x, y, z; const SpkNameTag *t; bool edge; };   // edge (12/11): an ally off the screen, at its edge
  Item items[28];
  int ni = 0;
  for (int i = 0; i < nt.n && i < 28; i++)
  {
    const SpkNameTag &t = nt.t[i];
    const bool player = !t.boss && !t.mob;
    if (mode >= 4 || (mode == 3 && !t.boss) || (mode == 2 && player) || (mode == 1 && player && t.slot == nt.self)) continue;
    const float *p = t.pos;   // eye = E (p, 1); GL eye space looks down -z
    const float ex = E[0] * p[0] + E[4] * p[1] + E[8] * p[2] + E[12];
    const float ey = E[1] * p[0] + E[5] * p[1] + E[9] * p[2] + E[13];
    const float ez = -(E[2] * p[0] + E[6] * p[1] + E[10] * p[2] + E[14]);
    // 12/11 (owner): an ally (a player, not us) off the screen / behind us - only its Discord icon, held at the picture's
    // edge in its direction (from the picture's centre)
    const float scrL = vx, scrT = disp.y - (vy + vh), cxs = vx + vw * 0.5f, cys = scrT + vh * 0.5f;
    const bool ally = player && t.slot != nt.self;
    if (ez < 0.2f)                                              // behind us / at the lens
    {
      if (!ally) continue;
      float dx = ex, dy = -ey;
      if (std::fabs(dx) < 1e-4f && std::fabs(dy) < 1e-4f) dy = 1.0f;
      const float k = std::min(std::fabs(dx) > 1e-6f ? vw * 0.5f / std::fabs(dx) : 1e30f, std::fabs(dy) > 1e-6f ? vh * 0.5f / std::fabs(dy) : 1e30f);
      items[ni++] = { cxs + dx * k, cys + dy * k, std::fabs(ez) + 1.0f, &t, true };
      continue;
    }
    const float nx = (2.0f * (ex / ez) - (R + L)) / (R - L);
    const float ny = (2.0f * (ey / ez) - (T + B)) / (T - B);
    const float sx = vx + (nx + 1.0f) * 0.5f * vw;
    const float sy = disp.y - (vy + (ny + 1.0f) * 0.5f * vh);
    if (ally && (sx < scrL || sx > scrL + vw || sy < scrT || sy > scrT + vh))
    {
      const float dx = sx - cxs, dy = sy - cys;
      const float k = std::min(std::fabs(dx) > 1e-6f ? vw * 0.5f / std::fabs(dx) : 1e30f, std::fabs(dy) > 1e-6f ? vh * 0.5f / std::fabs(dy) : 1e30f);
      items[ni++] = { cxs + dx * k, cys + dy * k, ez, &t, true };
      continue;
    }
    if (sx < -200.0f || sx > disp.x + 200.0f || sy < -50.0f || sy > disp.y + 50.0f) continue;
    items[ni++] = { sx, sy, ez, &t, false };
  }
  std::sort(items, items + ni, [](const Item &p, const Item &q) { return p.z > q.z; });   // the far ones first
  ImDrawList *dl = ImGui::GetForegroundDrawList();
  // 12/05 (owner: name garbage along the top / bottom): only inside the 3D picture - the window's bars outside it are not
  // drawn again every frame, so a tag reaching into them stayed there
  dl->PushClipRect(ImVec2(std::floor(vx), std::floor(disp.y - (vy + vh))), ImVec2(std::ceil(vx + vw), std::ceil(disp.y - vy)), true);
  for (int i = 0; i < ni; i++)
  {
    const Item &it = items[i];
    const float sz = it.t->boss ? size : it.t->mob ? std::floor(size * 0.85f * 0.5f) : std::floor(size * 0.85f * 0.75f);   // 12/07 (owner): the players' names a little smaller (85 %, later 75 % of that); small fry half of the 85 %
    // 12/11 (owner): the name up to 11 characters (UTF-8: 11 code points)
    char nm[132];
    {
      size_t o = 0; int cps = 0;
      const char *s = it.t->name;
      while (s[o] && o < sizeof(nm) - 1)
      {
        if ((s[o] & 0xC0) != 0x80 && ++cps > 11) break;
        nm[o] = s[o]; o++;
      }
      nm[o] = 0;
    }
    // 12/11 (owner): HELP - the name and "HELP!!" by turns (16 frames each, as the game's HUD); the box keeps the wider one's size
    const char *shown = (it.t->help && (nt.f & 16u)) ? "HELP!!" : nm;
    const ImVec2 tsN = font->CalcTextSizeA(sz, FLT_MAX, 0.0f, nm), tsS = font->CalcTextSizeA(sz, FLT_MAX, 0.0f, shown);
    const ImVec2 ts = it.t->help ? ImVec2(std::max(tsN.x, font->CalcTextSizeA(sz, FLT_MAX, 0.0f, "HELP!!").x), tsN.y) : tsN;
    const float pad = sz * 0.25f;
    // 12/05 (owner: "just above the head, whatever the camera does"): it.y is the top of the head on the screen; the tag
    // sits the same few pixels above it at any camera angle / distance
    const float gap = sz * 0.35f;
    const float th = std::max(1.0f, std::floor(sz * 0.08f));   // the frames' thickness (12/11)
    // 12/05 (owner): a small HP bar under the name - green over 50 %, yellow over 25 %, red below
    const float barH = std::max(4.0f, std::floor(sz * 0.27f)) * ((!it.t->boss && !it.t->mob) ? 2.0f : 1.0f)   /* 12/10 (owner): a little thicker (was 0.18, at least 3); 12/11 (owner): a player's twice that */, barGap = std::max(2.0f, std::floor(sz * 0.12f)) + th;
    // 12/07 (owner): the background - a boss gold; a player by character (12/07 later: Spike dark blue, White dark yellow,
    // Linda dark pink, Tenshin dark green); small fry black
    static const ImU32 kChrBg[4] = { IM_COL32(15, 30, 110, 200), IM_COL32(110, 95, 0, 200), IM_COL32(120, 25, 75, 200), IM_COL32(15, 85, 25, 200) };
    const ImU32 tagBg = it.t->boss ? IM_COL32(255, 200, 40, 235) : (!it.t->mob && it.t->chr >= 0 && it.t->chr < 4) ? kChrBg[it.t->chr] : IM_COL32(0, 0, 0, 140);
    static const ImU32 kFlash[2] = { IM_COL32(240, 50, 50, 255), IM_COL32(60, 220, 80, 255) };
    const ImU32 flashC = kFlash[(nt.f / 2u) % 2u];   // 12/10 (owner): the HELP state - red / green, 2 frames each
    const ImU32 frameC = it.t->help ? flashC : IM_COL32(230, 230, 230, 220);   // 12/11 (owner): the frames light grey; HELP flashes them
    // 12/11 later (owner, with a picture): the tag as one block -
    //   [Discord icon, large] [ name box           ]
    //                         [ HP bar ][ SP x5 box ]
    // the name box and the HP bar + SP box are the same width; the icon is the block's height, left of both (a player only,
    // hidden with the name by Tab); the SP box always has room for 5 marks
    const bool player = !it.t->boss && !it.t->mob;
    const bool hasBar = it.t->hpMax > 0, hasSp = player && hasBar;
    // 12/11 later (owner): the SP box right against the HP bar's frame, 5 yellow squares the bar's height (no lightning marks)
    // 12/11 later still (owner: "the count is hard to see"): back to the lightning marks, the box as tall as they are; the
    // HP bar sits in the middle of that row
    const float bh = std::max(11.0f, std::floor(sz * 0.75f)), bw = std::floor(bh * 0.6f);
    const float spW = hasSp ? 5.0f * bw + 4.0f + 4.0f : 0.0f, spGap = hasSp ? th + 3.0f : 0.0f;   // 12/11 later (owner): a little gap after all
    const float rowH = hasBar ? (hasSp ? bh + 2.0f : barH) : 0.0f;
    const float nameH = names ? ts.y + pad : 0.0f;
    const float W = std::floor(std::max(names ? ts.x + 2.0f * pad : 0.0f, hasBar ? sz * 2.5f + spGap + spW : 0.0f));
    const float totalH = nameH + (names && hasBar ? barGap : 0.0f) + rowH;
    const GLuint avTex = (names && player) ? SpkAvatarTex(it.t->av, it.t->bot ? it.t->slot : -1) : 0;
    const float avSide = std::floor(totalH), avW = avTex ? avSide + th + 3.0f : 0.0f;
    if (it.edge)   // 12/11 (owner): off the screen - the icon alone, kept inside the picture (also with Tab); its round frame
    {              // flashes in HELP like the tag's
      const GLuint eTex = avTex ? avTex : SpkAvatarTex(it.t->av, it.t->bot ? it.t->slot : -1);
      if (eTex)
      {
        const float side = std::floor(tsN.y + pad + barGap + rowH);
        const float scrT = disp.y - (vy + vh);
        const float ax = std::floor(std::min(std::max(it.x - side * 0.5f, vx + 2.0f), vx + vw - side - 2.0f));
        const float ay = std::floor(std::min(std::max(it.y - side * 0.5f, scrT + 2.0f), scrT + vh - side - 2.0f));
        dl->AddImageRounded((ImTextureID) (intptr_t) eTex, ImVec2(ax, ay), ImVec2(ax + side, ay + side), ImVec2(0, 1), ImVec2(1, 0), IM_COL32(255, 255, 255, 255), side * 0.5f);
        dl->AddCircle(ImVec2(ax + side * 0.5f, ay + side * 0.5f), side * 0.5f, frameC, 0, th);
      }
      continue;
    }
    const float x0 = std::floor(it.x - (avW + W) * 0.5f), bx = x0 + avW, top = std::floor(it.y - gap - totalH);
    if (avTex)
      dl->AddImageRounded((ImTextureID) (intptr_t) avTex, ImVec2(x0, top), ImVec2(x0 + avSide, top + avSide), ImVec2(0, 1), ImVec2(1, 0) /* 12/11 (owner): it came out upside down; later (owner): mirrored - only the up-down flip */, IM_COL32(255, 255, 255, 255), avSide * 0.5f);
    if (names)   // 12/10 (owner): Tab hides the name and its box; the bar stays
    {
      const ImVec2 n0(bx, top), n1(bx + W, top + nameH);
      dl->AddRectFilled(n0, n1, tagBg, sz * 0.25f);
      // 12/11 (owner): a frame round the name - a boss dark brown on the gold, the others light grey (HELP: flashing)
      dl->AddRect(n0, n1, it.t->boss ? IM_COL32(70, 40, 0, 255) : frameC, sz * 0.25f, 0, th);
      // the name: a boss black on gold, small fry red, a player white (12/11)
      dl->AddText(font, sz, ImVec2(std::floor(bx + (W - tsS.x) * 0.5f), top + std::floor(pad * 0.5f)),
                  it.t->boss ? IM_COL32(0, 0, 0, 255) : it.t->mob ? IM_COL32(240, 60, 60, 255) : IM_COL32(255, 255, 255, 255), shown);
    }
    if (hasBar)
    {
      const float f = std::min(1.0f, std::max(0.0f, (float) it.t->hp / (float) it.t->hpMax));
      const float rowTop = std::floor(top + totalH - rowH);   // 12/11 (owner: the SP box sat 1 px lower): whole pixels for both
      const float barW = W - spGap - spW;
      const ImVec2 b0(bx, std::floor(rowTop + (rowH - barH) * 0.5f));
      const ImVec2 b1(b0.x + std::floor(barW), b0.y + barH);
      ImU32 c = f > 0.5f ? IM_COL32(60, 220, 80, 255) : (f > 0.25f ? IM_COL32(250, 210, 40, 255) : IM_COL32(240, 50, 50, 255));
      if (it.t->help)
        c = flashC;   // 12/10 (owner): HELP - red / green, 2 frames each
      dl->AddRectFilled(b0, b1, IM_COL32(0, 0, 0, 170));
      if (f > 0.0f) dl->AddRectFilled(b0, ImVec2(b0.x + std::max(1.0f, std::floor(barW * f)), b1.y), c);
      dl->AddRect(b0, b1, frameC, 0.0f, 0, th);   // 12/11 (owner): the HP bar's frame
      // 12/05 (owner): the special stock as yellow lightning marks right of the bar (0-5); 12/11 later (owner): in a box
      // with room for 5
      if (hasSp)
      {
        const ImVec2 s0(bx + W - spW, rowTop), s1(bx + W, rowTop + rowH);
        const int sp = std::min(5, std::max(0, it.t->sp));
        static const float kBolt[6][2] = { { 0.62f, 0.0f }, { 0.08f, 0.56f }, { 0.44f, 0.56f }, { 0.30f, 1.0f }, { 0.92f, 0.42f }, { 0.54f, 0.42f } };
        for (int k = 0; k < sp; k++)
        {
          const float px = s0.x + 2.0f + k * (bw + 1.0f), py = rowTop + 1.0f;
          ImVec2 pts[6];
          for (int j = 0; j < 6; j++) pts[j] = ImVec2(px + kBolt[j][0] * bw, py + kBolt[j][1] * bh);
          dl->AddConcavePolyFilled(pts, 6, IM_COL32(255, 220, 40, 255));
          dl->AddPolyline(pts, 6, IM_COL32(0, 0, 0, 200), ImDrawFlags_Closed, 1.0f);
        }
        (void) s1;   // 12/11 later (owner): no box round the SP marks
      }
    }
  }
  dl->PopClipRect();
}

static void SpkDrawTris(const std::vector<float> &vb, int vx, int vy, int vw, int vh);
static void SpikeoutDrawMarker()
{
  static uint32_t lastF = 0; static int still = 0;
  const SpikeoutMarker mk = g_spkMarker;
  if (mk.f == lastF) still++; else { still = 0; lastF = mk.f; }
  if (!mk.on || still > 3 || g_spkMainVp[8] == 0.0f) return;
  const float L = g_spkMainVp[0], R = g_spkMainVp[1], B = g_spkMainVp[2], T = g_spkMainVp[3];
  const int vx = (int) g_spkMainVp[4], vy = (int) g_spkMainVp[5], vw = (int) g_spkMainVp[6], vh = (int) g_spkMainVp[7];
  if (vw <= 0 || vh <= 0 || R == L || T == B) return;

  // camera axes
  float f[3] = { mk.itr[0] - mk.cam[0], mk.itr[1] - mk.cam[1], mk.itr[2] - mk.cam[2] };
  float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
  if (fl < 1e-4f) return;
  for (float &c : f) c /= fl;
  float r[3] = { -f[2], 0.0f, f[0] };
  float rl = std::sqrt(r[0] * r[0] + r[2] * r[2]);
  if (rl < 1e-4f) return;
  r[0] /= rl; r[2] /= rl;
  float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
  if (u[1] < 0) { u[0] = -u[0]; u[1] = -u[1]; u[2] = -u[2]; }
  auto toView = [&](const float *p, float *v) {
    float d[3] = { p[0] - mk.cam[0], p[1] - mk.cam[1], p[2] - mk.cam[2] };
    v[0] = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
    v[1] = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    v[2] = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
  };
  auto toNdc = [&](const float *v, float *n) {
    n[0] = (2.0f * (v[0] / v[2]) - (R + L)) / (R - L);
    n[1] = (2.0f * (v[1] / v[2]) - (T + B)) / (T - B);
  };
  const float NEARZ = 0.2f;

  static const float pal[8][3] = {
    { 0.86f, 0.16f, 0.16f }, { 0.16f, 0.36f, 0.92f }, { 0.16f, 0.72f, 0.24f }, { 0.98f, 0.55f, 0.08f },
    { 1.00f, 0.43f, 0.71f }, { 0.60f, 0.28f, 0.84f }, { 0.12f, 0.12f, 0.12f }, { 0.96f, 0.96f, 0.96f },
  };
  // 11/17 (user): the line and the ball red for every character (was the bot's own colour, pal[mk.colour & 7])
  static const float s_red[3] = { 0.92f, 0.10f, 0.10f };
  const float *col = s_red;
  (void) pal;

  // vertices: x, y (NDC), r, g, b, a
  std::vector<float> vb;
  auto vert = [&](float x, float y, float cr, float cg, float cb, float ca) { vb.insert(vb.end(), { x, y, cr, cg, cb, ca }); };
  const float pxX = 2.0f / vw, pxY = 2.0f / vh;   // one pixel in NDC

  // 11/17 (user): attack-range rings on the floor round the bot - 0.8 (closer: it backs off), 1.5 (it walks in to
  // here and attacks), 2.5 (the attack range it keeps once in). Floor = own Rob y - 1.15 (players stand 1.15 above
  // the floor); mk.me is Rob + 0.3 up. 48 segments each, as thin screen-space quads; segments reaching the near
  // plane are dropped. Over the picture like the rest (no depth).
  {
    const float fy = mk.me[1] - 0.3f - 1.15f;
    auto seg = [&](const float *pa, const float *pb, float hw, float al, const float *rc) {
      float va[3], vb2[3]; toView(pa, va); toView(pb, vb2);
      if (va[2] < NEARZ || vb2[2] < NEARZ) return;
      float na[2], nb[2]; toNdc(va, na); toNdc(vb2, nb);
      float dx = (nb[0] - na[0]) / pxX, dy = (nb[1] - na[1]) / pxY, dl = std::sqrt(dx * dx + dy * dy);
      if (dl < 0.01f) return;
      float ox = -dy / dl * hw * pxX, oy = dx / dl * hw * pxY;
      vert(na[0] + ox, na[1] + oy, rc[0], rc[1], rc[2], al); vert(na[0] - ox, na[1] - oy, rc[0], rc[1], rc[2], al);
      vert(nb[0] + ox, nb[1] + oy, rc[0], rc[1], rc[2], al);
      vert(na[0] - ox, na[1] - oy, rc[0], rc[1], rc[2], al); vert(nb[0] - ox, nb[1] - oy, rc[0], rc[1], rc[2], al);
      vert(nb[0] + ox, nb[1] + oy, rc[0], rc[1], rc[2], al);
    };
    // 11/17 (user, 2nd): 0.8 red, 1.5 yellow, 2.5 green; thin, all the same width, faint (10% opaque)
    const float RING_HW = 0.5f, RING_AL = 0.50f;   // 11/18 (user): 50% (11/17: 30%, was 10%)
    static const float cR[3] = { 1.0f, 0.10f, 0.10f }, cY[3] = { 1.0f, 0.90f, 0.10f }, cG[3] = { 0.15f, 0.95f, 0.20f };
    const struct { float r, hw, al; const float *c; } rings[3] = { { 0.8f, RING_HW, RING_AL, cR }, { 1.5f, RING_HW, RING_AL, cY }, { 2.5f, RING_HW, RING_AL, cG } };
    const int NSEG = 48;
    for (const auto &rg : rings)
      for (int i = 0; i < NSEG; i++)
      {
        float a0 = 6.2831853f * i / NSEG, a1 = 6.2831853f * (i + 1) / NSEG;
        float pa[3] = { mk.me[0] + rg.r * std::cos(a0), fy, mk.me[2] + rg.r * std::sin(a0) };
        float pb[3] = { mk.me[0] + rg.r * std::cos(a1), fy, mk.me[2] + rg.r * std::sin(a1) };
        seg(pa, pb, rg.hw, rg.al, rg.c);
      }
  }

  // line: own head -> target head, clipped to the near plane
  float a[3], b[3];
  toView(mk.me, a); toView(mk.tg, b);
  if (a[2] >= NEARZ || b[2] >= NEARZ)
  {
    if (a[2] < NEARZ) { float t = (NEARZ - a[2]) / (b[2] - a[2]); for (int k = 0; k < 3; k++) a[k] += (b[k] - a[k]) * t; }
    if (b[2] < NEARZ) { float t = (NEARZ - b[2]) / (a[2] - b[2]); for (int k = 0; k < 3; k++) b[k] += (a[k] - b[k]) * t; }
    float na[2], nb[2]; toNdc(a, na); toNdc(b, nb);
    float dx = (nb[0] - na[0]) / pxX, dy = (nb[1] - na[1]) / pxY, dl = std::sqrt(dx * dx + dy * dy);
    if (dl > 0.5f)
    {
      const float hw = 1.0f;   // half width in pixels
      float ox = -dy / dl * hw * pxX, oy = dx / dl * hw * pxY;
      vert(na[0] + ox, na[1] + oy, col[0], col[1], col[2], 0.9f); vert(na[0] - ox, na[1] - oy, col[0], col[1], col[2], 0.9f);
      vert(nb[0] + ox, nb[1] + oy, col[0], col[1], col[2], 0.9f);
      vert(na[0] - ox, na[1] - oy, col[0], col[1], col[2], 0.9f); vert(nb[0] - ox, nb[1] - oy, col[0], col[1], col[2], 0.9f);
      vert(nb[0] + ox, nb[1] + oy, col[0], col[1], col[2], 0.9f);
    }
  }

  // ball above the target: world radius 0.25 (smaller further away), at least 3 px; outline, then a shaded disc
  // with the highlight up-left so it reads as a sphere
  float tv[3]; toView(mk.tg, tv);
  if (tv[2] >= NEARZ)
  {
    // 11/17 (user): a real sphere with light instead of the flat shaded disc. A UV sphere built in view space round
    // the target point, each vertex projected with the same frustum, lit per vertex (ambient + diffuse + a white
    // specular), back faces dropped. Still drawn over the finished picture (it does not hide behind walls).
    float WR = 0.125f;   // 11/15: 0.25 -> 0.125 (user: half)
    {
      float rpx = WR / tv[2] * 2.0f / (R - L) / pxX;   // radius on screen in pixels
      if (rpx < 2.0f) WR *= 2.0f / rpx;                 // at least 2 px
    }
    const int SLAT = 12, SLON = 20;
    const bool black = false;   // 11/17: always red now
    const float base[3] = { black ? 0.10f : col[0], black ? 0.10f : col[1], black ? 0.10f : col[2] };
    float ld[3] = { -0.45f, 0.70f, -0.55f };            // toward the light: up-left, a little toward us
    { float l = std::sqrt(ld[0] * ld[0] + ld[1] * ld[1] + ld[2] * ld[2]); for (float &x : ld) x /= l; }
    auto shade = [&](const float *n, const float *p, float *o) {
      float diff = n[0] * ld[0] + n[1] * ld[1] + n[2] * ld[2]; if (diff < 0) diff = 0;
      float vl = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); if (vl < 1e-6f) vl = 1e-6f;
      float v[3] = { -p[0] / vl, -p[1] / vl, -p[2] / vl };                 // toward the eye
      float h[3] = { ld[0] + v[0], ld[1] + v[1], ld[2] + v[2] };
      float hl = std::sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]); if (hl < 1e-6f) hl = 1e-6f;
      float sp = (n[0] * h[0] + n[1] * h[1] + n[2] * h[2]) / hl; sp = sp > 0 ? std::pow(sp, 24.0f) * (black ? 0.55f : 0.65f) : 0.0f;
      for (int k = 0; k < 3; k++) { float c2 = base[k] * (0.30f + 0.75f * diff) + sp; o[k] = c2 > 1.0f ? 1.0f : c2; }
    };
    auto spherePt = [&](int i, int j, float *p, float *n) {
      float th = 3.14159265f * i / SLAT, ph = 6.2831853f * j / SLON;
      n[0] = std::sin(th) * std::cos(ph); n[1] = std::cos(th); n[2] = std::sin(th) * std::sin(ph);
      for (int k = 0; k < 3; k++) p[k] = tv[k] + n[k] * WR;
    };
    for (int i = 0; i < SLAT; i++)
      for (int j = 0; j < SLON; j++)
      {
        float P[4][3], Nn[4][3];
        spherePt(i, j, P[0], Nn[0]); spherePt(i + 1, j, P[1], Nn[1]); spherePt(i + 1, j + 1, P[2], Nn[2]); spherePt(i, j + 1, P[3], Nn[3]);
        const int tri[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
        for (const auto &t : tri)
        {
          float cn[3] = { 0, 0, 0 }, cp[3] = { 0, 0, 0 };
          for (int q : t) for (int k = 0; k < 3; k++) { cn[k] += Nn[q][k]; cp[k] += P[q][k]; }
          if (cn[0] * -cp[0] + cn[1] * -cp[1] + cn[2] * -cp[2] <= 0.0f) continue;   // facing away
          if (P[t[0]][2] < NEARZ || P[t[1]][2] < NEARZ || P[t[2]][2] < NEARZ) continue;
          for (int q : t)
          {
            float nd[2], cc[3]; toNdc(P[q], nd); shade(Nn[q], P[q], cc);
            vert(nd[0], nd[1], cc[0], cc[1], cc[2], 1.0f);
          }
        }
      }
  }
  if (vb.empty()) return;
  SpkDrawTris(vb, vx, vy, vw, vh);
}

// 11/17: the GL part of the overlay (was the end of SpikeoutDrawMarker), shared with the wall view: triangles of
// (x, y NDC, r, g, b, a) in the given viewport, GL state put back as found.
static void SpkDrawTris(const std::vector<float> &vb, int vx, int vy, int vw, int vh)
{
  static GLuint prog = 0, vao = 0, vbo = 0; static bool failed = false;
  if (failed) return;
  if (!prog)
  {
    const char *vs = "#version 410 core\nlayout(location=0) in vec2 p; layout(location=1) in vec4 c; out vec4 vc;\n"
                     "void main(){ gl_Position = vec4(p, 0.0, 1.0); vc = c; }\n";
    const char *fs = "#version 410 core\nin vec4 vc; out vec4 o; void main(){ o = vc; }\n";
    auto sh = [](GLenum type, const char *src) { GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, NULL); glCompileShader(s);
                                                 GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok); return ok ? s : 0u; };
    GLuint v = sh(GL_VERTEX_SHADER, vs), fr = sh(GL_FRAGMENT_SHADER, fs);
    if (!v || !fr) { failed = true; ErrorLog("AITargetMarker: shader compile failed\n"); return; }
    prog = glCreateProgram(); glAttachShader(prog, v); glAttachShader(prog, fr); glLinkProgram(prog);
    GLint ok = 0; glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { failed = true; ErrorLog("AITargetMarker: shader link failed\n"); return; }
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *) 0);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *) (2 * sizeof(float)));
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
  }
  // 11/15: keep the GL state as we found it - the scissor test left off let the next frames draw over the black
  // frame round the picture (textures in the border). The scissor stays as it is (it also keeps the marker inside
  // the picture).
  GLint oldVp[4]; glGetIntegerv(GL_VIEWPORT, oldVp);
  const GLboolean oldDepth = glIsEnabled(GL_DEPTH_TEST), oldCull = glIsEnabled(GL_CULL_FACE), oldStencil = glIsEnabled(GL_STENCIL_TEST), oldBlend = glIsEnabled(GL_BLEND);
  GLint oldSrc = 0, oldDst = 0, oldProg = 0, oldVao = 0, oldBuf = 0;
  glGetIntegerv(GL_BLEND_SRC_RGB, &oldSrc); glGetIntegerv(GL_BLEND_DST_RGB, &oldDst);
  glGetIntegerv(GL_CURRENT_PROGRAM, &oldProg); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuf);
  glViewport(vx, vy, vw, vh);
  glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_STENCIL_TEST);
  glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(prog);
  glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, vb.size() * sizeof(float), vb.data(), GL_STREAM_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, (GLsizei) (vb.size() / 6));
  glBindVertexArray((GLuint) oldVao); glBindBuffer(GL_ARRAY_BUFFER, (GLuint) oldBuf); glUseProgram((GLuint) oldProg);
  glViewport(oldVp[0], oldVp[1], oldVp[2], oldVp[3]);
  if (oldDepth) glEnable(GL_DEPTH_TEST);
  if (oldCull) glEnable(GL_CULL_FACE);
  if (oldStencil) glEnable(GL_STENCIL_TEST);
  glBlendFunc((GLenum) oldSrc, (GLenum) oldDst);
  if (!oldBlend) glDisable(GL_BLEND);
}

/*
 * 11/17 AIWallView (Model3.cpp SpikeoutWallViewGet): the walls round a bot as lines over the picture - each wall's
 * top edge and bottom edge in 3D with the game camera and New3D's main frustum (like the target marker). Can't pass:
 * thick, orange-red. Can be got over (a step, a jump, or player-passable): thin, cyan. Segments are clipped at the
 * near plane. Not drawn when the data is stale (the AI did not run for a few frames).
 */
void SpikeoutWallViewGet(std::vector<float> &out, float *cam6, uint32_t *f);
static void SpikeoutDrawWalls()
{
  static std::vector<float> walls; float cam6[6]; uint32_t wf = 0;
  static uint32_t lastF = 0; static int still = 0;
  SpikeoutWallViewGet(walls, cam6, &wf);
  if (wf == lastF) still++; else { still = 0; lastF = wf; }
  if (walls.empty() || still > 3 || g_spkMainVp[8] == 0.0f) return;
  const float L = g_spkMainVp[0], R = g_spkMainVp[1], B = g_spkMainVp[2], T = g_spkMainVp[3];
  const int vx = (int) g_spkMainVp[4], vy = (int) g_spkMainVp[5], vw = (int) g_spkMainVp[6], vh = (int) g_spkMainVp[7];
  if (vw <= 0 || vh <= 0 || R == L || T == B) return;
  float f[3] = { cam6[3] - cam6[0], cam6[4] - cam6[1], cam6[5] - cam6[2] };
  float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
  if (fl < 1e-4f) return;
  for (float &c : f) c /= fl;
  float r[3] = { -f[2], 0.0f, f[0] };
  float rl = std::sqrt(r[0] * r[0] + r[2] * r[2]);
  if (rl < 1e-4f) return;
  r[0] /= rl; r[2] /= rl;
  float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
  if (u[1] < 0) { u[0] = -u[0]; u[1] = -u[1]; u[2] = -u[2]; }
  auto toView = [&](const float *p, float *v) {
    float d[3] = { p[0] - cam6[0], p[1] - cam6[1], p[2] - cam6[2] };
    v[0] = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
    v[1] = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    v[2] = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
  };
  auto toNdc = [&](const float *v, float *n) {
    n[0] = (2.0f * (v[0] / v[2]) - (R + L)) / (R - L);
    n[1] = (2.0f * (v[1] / v[2]) - (T + B)) / (T - B);
  };
  const float NEARZ = 0.2f, pxX = 2.0f / vw, pxY = 2.0f / vh;
  std::vector<float> vb;
  auto line = [&](const float *pa, const float *pb, float hw, const float *col, float al) {
    float a[3], b[3]; toView(pa, a); toView(pb, b);
    if (a[2] < NEARZ && b[2] < NEARZ) return;
    if (a[2] < NEARZ) { float t = (NEARZ - a[2]) / (b[2] - a[2]); for (int k = 0; k < 3; k++) a[k] += (b[k] - a[k]) * t; }
    if (b[2] < NEARZ) { float t = (NEARZ - b[2]) / (a[2] - b[2]); for (int k = 0; k < 3; k++) b[k] += (a[k] - b[k]) * t; }
    float na[2], nb[2]; toNdc(a, na); toNdc(b, nb);
    float dx = (nb[0] - na[0]) / pxX, dy = (nb[1] - na[1]) / pxY, dl = std::sqrt(dx * dx + dy * dy);
    if (dl < 0.01f || dl > 20000.0f) return;
    float ox = -dy / dl * hw * pxX, oy = dx / dl * hw * pxY;
    const float q[6][2] = { { na[0] + ox, na[1] + oy }, { na[0] - ox, na[1] - oy }, { nb[0] + ox, nb[1] + oy },
                            { na[0] - ox, na[1] - oy }, { nb[0] - ox, nb[1] - oy }, { nb[0] + ox, nb[1] + oy } };
    for (const auto &p : q) vb.insert(vb.end(), { p[0], p[1], col[0], col[1], col[2], al });
  };
  static const float cBlock[3] = { 1.00f, 0.35f, 0.15f }, cPass[3] = { 0.30f, 0.90f, 1.00f };
  for (size_t i = 0; i + 9 <= walls.size(); i += 9)
  {
    const float *w = &walls[i];
    const bool pass = w[8] > 0.5f;
    if (pass) continue;   // 11/17 (user): walls that can be got over are not shown
    const float *col = pass ? cPass : cBlock;
    const float hw = pass ? 0.7f : 2.0f, al = pass ? 0.75f : 0.9f;
    const float b0[3] = { w[0], w[1], w[2] }, b1[3] = { w[3], w[4], w[5] };
    const float t0[3] = { w[0], w[6], w[2] }, t1[3] = { w[3], w[7], w[5] };
    line(t0, t1, hw, col, al);                 // top edge
    line(b0, b1, hw * 0.6f, col, al * 0.7f);   // bottom edge (on the floor)
  }
  if (!vb.empty()) SpkDrawTris(vb, vx, vy, vw, vh);
}

void EndFrameVideo()
{
  if (s_headless) return;   // 11/24 Headless: nothing drawn, nothing to swap

  // Show crosshairs for light gun games
  if (videoInputs)
  {
    // Netplay: a seat's client draws its own gun from its own controls (the inputs hold the host's record, late by
    // the network's delay)
    CCrosshair::LocalGun local;
    const Netplay::Stats np = Netplay::ClientStats();
    uint16_t v = 0, w = 0;
    if (np.on && np.seat >= 1 && np.seat <= 2)
    {
      if (Netplay::ClientLocalValue("GunX", v) && Netplay::ClientLocalValue("GunY", w))
      {
        local.gun = true;
        local.gunX = v;
        local.gunY = w;
        local.gunOffscreen = Netplay::ClientLocalValue("AutoTrigger", v) && (v & 2);
      }
      if (Netplay::ClientLocalValue("AnalogGunX", v) && Netplay::ClientLocalValue("AnalogGunY", w))
      {
        local.analog = true;
        local.analogX = v;
        local.analogY = w;
        local.analogTrigger = (Netplay::ClientLocalValue("AnalogTriggerLeft", v) && v) || (Netplay::ClientLocalValue("AnalogTriggerRight", w) && w);
      }
      if (local.gun || local.analog)
        local.player = np.seat - 1;
    }
    s_crosshair->Update(currentInputs, videoInputs, xOffset, yOffset, xRes, yRes, local.player >= 0 ? &local : nullptr);
  }

  SpikeoutDrawWalls();    // 11/17 AIWallView (does nothing unless a bot filled the wall list lately)
  SpikeoutDrawMarker();   // 11/15 AITargetMarker (does nothing unless a bot filled g_spkMarker this frame)

  // Debug: save the frame to shot_<frame>.bmp at the video frames listed in ScreenshotFrames
  static unsigned s_videoFrame = 0;
  ++s_videoFrame;
  std::string shotFrames = s_runtime_config["ScreenshotFrames"].ValueAsDefault<std::string>("");
  if (!shotFrames.empty())
  {
    std::string list = "," + shotFrames + ",";
    if (list.find("," + std::to_string(s_videoFrame) + ",") != std::string::npos)
      SaveFrameBuffer("shot_" + std::to_string(s_videoFrame) + ".bmp");
  }

  // Swap the buffers
  SDL_GL_SwapWindow(s_window);
}

/******************************************************************************
 Frame Timing
******************************************************************************/

static uint64_t s_perfCounterFrequency = 0;

static uint64_t GetDesiredRefreshRateMilliHz(double refreshRateHz)
{
  // The refresh rate is expressed as mHz (millihertz -- Hz * 1000) in order to
  // be expressable as an integer. E.g.: 57.524 Hz -> 57524 mHz.
  uint64_t refreshRateMilliHz = uint64_t(1000.0 * refreshRateHz);
  return refreshRateMilliHz;
}

// 11/24 (owner, plan 1): a netlink client used to read its pad once a frame (17.4 ms) and send it then, so a press
// waited 0-17 ms (8.7 on average) before it left. Now it also reads the pad about every 1 ms while the main loop
// waits between frames, and sends a change at once. The once-a-frame send stays (a lost UDP packet is mended by the
// next one; the host's idle kick sees the same stream). PeekSwitch reads the mapped sources (keyboard, any pad,
// with the client's own ini) without touching the inputs' value / prevValue, so nothing else sees an extra poll.
static CInputs *s_nlPadInputs = nullptr;        // set while a netlink client (not the satellite) runs
static uint32_t s_nlSentButtons = 0xFFFFFFFFu;  // the last message sent
static uint8_t s_nlSentHat = 0xFF;

static NetlinkInputMsg NetlinkPadMsg(CInputs *Inputs, bool peek)
{
  NetlinkInputMsg m;
  auto on = [peek](const std::shared_ptr<CSwitchInput> &s) { return s && (peek ? s->PeekSwitch() : s->value != 0); };
  if (on(Inputs->shift))    m.buttons |= 1u << 0;
  if (on(Inputs->beat))     m.buttons |= 1u << 2;
  if (on(Inputs->charge))   m.buttons |= 1u << 3;
  if (on(Inputs->jump))     m.buttons |= 1u << 5;
  if (on(Inputs->coin[0]))  m.buttons |= 1u << 6;
  if (on(Inputs->start[0])) m.buttons |= 1u << 7;
  if (on(Inputs->up[0]))    m.hat |= 0x01;
  if (on(Inputs->right[0])) m.hat |= 0x02;
  if (on(Inputs->down[0]))  m.hat |= 0x04;
  if (on(Inputs->left[0]))  m.hat |= 0x08;
  return m;
}

static void NetlinkPadSend(const NetlinkInputMsg &m)
{
  NetlinkClientSendInput(m);
  NetlinkLatencyMarkInput(m.buttons, m.hat);   // the latency display (F3)
  s_nlSentButtons = m.buttons;
  s_nlSentHat = m.hat;
}

// between frames: refresh SDL's keyboard / pad state (events stay queued for the main loop) and send a change
static void NetlinkPadPeek()
{
  if (!s_nlPadInputs)
    return;
  SDL_PumpEvents();
  NetlinkInputMsg m = NetlinkPadMsg(s_nlPadInputs, true);
  if (m.buttons != s_nlSentButtons || m.hat != s_nlSentHat)
    NetlinkPadSend(m);
}

static void SuperSleepUntil(const uint64_t target)
{
  uint64_t time = SDL_GetPerformanceCounter();

  // If we're ahead of the target, we're done
  if (time >= target)
  {
    return;
  }

  // Because OS sleep is not accurate,
  // we actually sleep until a maximum of 2 milliseconds are left.
  while (int64_t(target - time) * 1000 > 2 * int64_t(s_perfCounterFrequency))
  {
    SDL_Delay(1);
    NetlinkPadPeek();   // 11/24: a netlink client's pad, about every 1 ms (nothing otherwise)
    time = SDL_GetPerformanceCounter();
  }

  // Spin until requested time
  int64_t remain;
  do
  {
// according to all available processor documentation for x86 and arm,
// spinning should pause the processor for a short while for better
// power efficiency and (surprisingly) overall faster system performance
#ifdef SDL_CPUPauseInstruction
    SDL_CPUPauseInstruction();
#endif
    remain = target - SDL_GetPerformanceCounter();
  } while (remain > 0);
}

/******************************************************************************
 Main Program Loop
******************************************************************************/

// 12/05 (owner): F12 / F11 in a window (netlink client, satellite, and local since 12/05 evening) - the next / previous window size, up
// to 1920x1080, from Resolution.txt (the launcher's list, next to the exe; a built-in list without it); sizes larger than the
// display are skipped; the window is put in the middle of the display it is on. 12/25 (owner): the last size goes into the ini
// on closing (SaveWindowPosToINI), so the next start has it.
static bool s_windowSizeStepped = false;
static bool NextNetlinkWindowSize(int curW, int curH, int step, int &outW, int &outH)
{
  std::vector<std::pair<int, int>> sizes;
  {
    char path[MAX_PATH] = {};
    std::string dir;
    if (GetModuleFileNameA(nullptr, path, MAX_PATH))
    {
      dir = path;
      size_t slash = dir.find_last_of("\\/");
      dir = slash == std::string::npos ? std::string() : dir.substr(0, slash + 1);
    }
    std::ifstream in(dir + "Resolution.txt");
    std::string line;
    while (std::getline(in, line))
    {
      int w = 0, h = 0;
      if (sscanf(line.c_str(), " %dx%d", &w, &h) == 2 && w > 0 && h > 0)
        sizes.emplace_back(w, h);
    }
  }
  if (sizes.empty())
    sizes = { { 640, 360 }, { 854, 480 }, { 960, 540 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 } };
  SDL_Rect screen = { 0, 0, 1 << 20, 1 << 20 };   // the whole display (a size that does not fit with the frame goes borderless)
  int disp = SDL_GetWindowDisplayIndex(s_window);
  if (disp >= 0)
    SDL_GetDisplayBounds(disp, &screen);
  std::vector<std::pair<int, int>> ok;
  for (const auto &s : sizes)
    if (s.first <= 1920 && s.second <= 1080 && s.first <= screen.w && s.second <= screen.h)
      ok.push_back(s);
  if (ok.empty())
    return false;
  // the one after (step 1) / before (step -1) the current size in the list, round; not in it: the first one past it / the
  // last one under it (width, then height)
  const int n = (int) ok.size();
  int next = step > 0 ? 0 : n - 1;
  bool found = false;
  for (int i = 0; i < n; i++)
    if (ok[i].first == curW && ok[i].second == curH)
    {
      next = (i + (step > 0 ? 1 : n - 1)) % n;
      found = true;
      break;
    }
  if (!found)
    for (int k = 0; k < n; k++)
    {
      int i = step > 0 ? k : n - 1 - k;
      bool past = ok[i].first > curW || (ok[i].first == curW && ok[i].second > curH);
      if (past == (step > 0))
      {
        next = i;
        break;
      }
    }
  outW = ok[next].first;
  outH = ok[next].second;
  return true;
}

// Creates the 2D layer renderer that the emulator needs
static IRender2D *CreateRender2D(IEmulator *Emu)
{
  if (dynamic_cast<CPro1000 *>(Emu))
    return new CPro1000Render2D();
  if (dynamic_cast<CModel1 *>(Emu) || dynamic_cast<CModel2 *>(Emu))
    return new CModel1Render();
  if (dynamic_cast<CSystem32 *>(Emu))
    return new CSystem32Render();
  if (dynamic_cast<CNamcoSystem22 *>(Emu))
    return new CNamcoSystem22Render();
  return new CRender2D(s_runtime_config);
}

// The Real3D renderer, for the emulators that have a Real3D (Model 3,
// Pro-1000). The others (Model 1, Model 2, System 32) get none.
static IRender3D *CreateRender3D(IEmulator *Emu)
{
  bool real3D = dynamic_cast<CModel3 *>(Emu) || dynamic_cast<CPro1000 *>(Emu);
#ifdef DEBUG
  real3D |= dynamic_cast<CModel3GraphicsState *>(Emu) != nullptr;
#endif
  if (!real3D)
    return nullptr;
#ifndef SUPERMODEL_OSX
  if (!s_runtime_config["New3DEngine"].ValueAs<bool>())
    return new Legacy3D::CLegacy3D(s_runtime_config);
#endif
  // (Legacy renderer is not supported on Mac, always use new engine)
  return new New3D::CNew3D(s_runtime_config, Emu->GetGame().name);
}

#ifdef SUPERMODEL_DEBUGGER
int Supermodel(const Game &game, ROMSet *rom_set, IEmulator *Model3, CInputs *Inputs, COutputs *Outputs, std::shared_ptr<Debugger::CDebugger> Debugger)
{
  std::shared_ptr<CLogger> oldLogger;
#else
int Supermodel(const Game &game, ROMSet *rom_set, IEmulator *Model3, CInputs *Inputs, COutputs *Outputs)
{
#endif // SUPERMODEL_DEBUGGER
  std::string initialState = FileSystemPath::Native(s_runtime_config["InitStateFile"].ValueAs<std::string>());
  uint64_t prevFPSTicks;
  unsigned fpsFramesElapsed;
  bool gameHasLightguns = false;
  bool quit = false;
  bool paused = false;
  bool dumpTimings = false;

  // The frame limiter and the fullscreen mode read the rate once
  const double refreshRateHz = RefreshRate::GetHz(s_runtime_config, Model3->GetNativeRefreshRateHz());
  InfoLog("Refresh rate: %g Hz (system's own rate: %g Hz).", refreshRateHz, Model3->GetNativeRefreshRateHz());

  // Initialize and load ROMs
  BOOT_TIME("Supermodel() start");
  if (Result::OKAY != Model3->Init(game, *rom_set))
    return 1;
  BOOT_TIME("LoadGame done (patches, costumes)");
  *rom_set = ROMSet(); // free up this memory we won't need anymore

  // Customized music for games with MPEG boards
  MpegDec::LoadCustomTracks(s_musicXMLFilePath, game);

  // Load NVRAM
  LoadNVRAM(Model3);
  BOOT_TIME("NVRAM loaded");

  // Set the video mode
  char baseTitleStr[128];
  char titleStr[128];
  if (s_runtime_config["true-ar"].ValueAs<bool>())
  {
    xAr = 512.0;
    yAr = 384.0;
  }
  else
  {
    xAr = 496.0;
    yAr = 384.0;
  }
  totalXRes = xRes = s_runtime_config["XResolution"].ValueAs<unsigned>();
  totalYRes = yRes = s_runtime_config["YResolution"].ValueAs<unsigned>();
  title = s_runtime_config["Title"].ValueAs<std::string>().c_str();
  sprintf(baseTitleStr, "%s - %s", title, game.title.c_str());
  SDL_SetWindowTitle(s_window, baseTitleStr);
  SDL_SetWindowSize(s_window, totalXRes, totalYRes);

  int xpos = s_runtime_config["WindowXPosition"].ValueAsDefault<int>(SDL_WINDOWPOS_CENTERED);
  int ypos = s_runtime_config["WindowYPosition"].ValueAsDefault<int>(SDL_WINDOWPOS_CENTERED);
  if (s_netlinkFromLobby && !s_runtime_config["FullScreen"].ValueAs<bool>())
  {
    // 12/05 (owner): joined from the lobby (NETLINK / WATCH) - the window in the middle of the display the lobby was on,
    // its title bar and frame counted (the folder's ini position is the host node's, not ours)
    int disp = SDL_GetWindowDisplayIndex(s_window);
    SDL_Rect usable = { 0, 0, (int) totalXRes, (int) totalYRes }, screen = usable;
    if (disp >= 0)
    {
      SDL_GetDisplayUsableBounds(disp, &usable);
      SDL_GetDisplayBounds(disp, &screen);
    }
    int bt = 0, bl = 0, bb = 0, br = 0;
    if (!s_runtime_config["BorderlessWindow"].ValueAs<bool>())
      SDL_GetWindowBordersSize(s_window, &bt, &bl, &bb, &br);
    if ((int) totalXRes + bl + br > usable.w || (int) totalYRes + bt + bb > usable.h)
    {
      usable = screen;   // does not fit with the frame: the middle of the whole display, without it (12/25, below)
      bt = bl = bb = br = 0;
    }
    xpos = usable.x + (usable.w - ((int) totalXRes + bl + br)) / 2 + bl;
    ypos = usable.y + (usable.h - ((int) totalYRes + bt + bb)) / 2 + bt;
  }
  SDL_SetWindowPosition(s_window, xpos, ypos);

  if (s_runtime_config["BorderlessWindow"].ValueAs<bool>())
  {
    SDL_SetWindowBordered(s_window, SDL_FALSE);
  }
  else if (!s_runtime_config["FullScreen"].ValueAs<bool>() && !s_headless)
  {
    // 12/25: F11 / F12 show a size that does not fit with its frame without one, in the middle of the display. A window
    // kept in the ini at just that place was such a one: without the frame again
    SDL_Rect usable, screen;
    const int disp = SDL_GetWindowDisplayIndex(s_window), w = (int) totalXRes, h = (int) totalYRes;
    int bt = 0, bl = 0, bb = 0, br = 0;
    if (disp >= 0 && !SDL_GetDisplayUsableBounds(disp, &usable) && !SDL_GetDisplayBounds(disp, &screen) &&
        !SDL_GetWindowBordersSize(s_window, &bt, &bl, &bb, &br) && (w + bl + br > usable.w || h + bt + bb > usable.h) &&
        xpos == screen.x + (screen.w - w) / 2 && ypos == screen.y + (screen.h - h) / 2)
    {
      SDL_SetWindowBordered(s_window, SDL_FALSE);
      SDL_SetWindowSize(s_window, w, h);
      SDL_SetWindowPosition(s_window, xpos, ypos);
    }
  }

  SetFullScreenRefreshRate(refreshRateHz);

  bool stretch = s_runtime_config["Stretch"].ValueAs<bool>();
  bool fullscreen = s_runtime_config["FullScreen"].ValueAs<bool>();
  if (Result::OKAY != ResizeGLScreen(&xOffset, &yOffset, &xRes, &yRes, &totalXRes, &totalYRes, !stretch, fullscreen))
    return 1;

  // Info log GL information
  PrintGLInfo(false, true, false);

  // Initialize audio system
  bool streamingEnabled = s_runtime_config["Streaming"].ValueAsDefault<bool>(false);
  // 11/23 netlink phase 3: a NETLINK slot (launcher: Streaming = 1 + NetlinkServe = 1) has the room's session
  // (tickets, password, idle kick, Firebase, UPnP) but sends link data instead of video and sound: no encoders
  const bool netlinkHost = streamingEnabled && s_runtime_config["NetlinkServe"].ValueAsDefault<int>(0) == 1;
  // 11/24 (owner) REMOTE slot (Streaming = 1 + NetlinkServe = 2): the client picks STREAM (video) or NETLINK (its own
  // ROM) - its HELLO says which (codecs = 0: netlink). The encoder is made as on a STREAM slot but encodes only while a
  // stream client is in; the link data port (TCP base + 2) is open as on a NETLINK slot.
  const bool remoteSlot = streamingEnabled && s_runtime_config["NetlinkServe"].ValueAsDefault<int>(0) == 2;
  s_netlinkHud = s_runtime_config["NetlinkHud"].ValueAsDefault<bool>(false);   // 11/23: the latency display at start (F3 toggles)
  s_netlinkBuffer = std::min(2, std::max(0, s_runtime_config["NetlinkBuffer"].ValueAsDefault<int>(1)));
  SetAudioType(game.audio);
  if (Result::OKAY != OpenAudio(s_runtime_config, streamingEnabled && !netlinkHost))
    return 1;

  // Hide mouse if fullscreen, enable crosshairs for gun games
  Inputs->GetInputSystem()->SetMouseVisibility(!s_runtime_config["FullScreen"].ValueAs<bool>());
  gameHasLightguns = !!(game.inputs & (Game::INPUT_GUN1 | Game::INPUT_GUN2));
  gameHasLightguns |= game.name == "lostwsga";
  gameHasLightguns |= Netplay::ClientOn() && !!(game.inputs & (Game::INPUT_ANALOG_GUN1 | Game::INPUT_ANALOG_GUN2));   // netplay: our own crosshair
  currentInputs = game.inputs;
  if (gameHasLightguns)
    videoInputs = Inputs;
  else
    videoInputs = nullptr;

  // Frame timing
  s_perfCounterFrequency = SDL_GetPerformanceFrequency();
  bool frameInterpolation120 = s_runtime_config["FrameInterpolation120"].ValueAsDefault<bool>(false);
  uint64_t perfCountPerFrame = s_perfCounterFrequency * 1000 / GetDesiredRefreshRateMilliHz(refreshRateHz);
  if (frameInterpolation120)
  {
    perfCountPerFrame /= 2; // Target 120fps period (half of the 60fps frame period)
  }
  uint64_t nextTime = 0;

  // Initialize the renderers
  scanlineStrength = s_runtime_config["ScanlineStrength"].ValueAs<int>();
  BarrelStrength = s_runtime_config["BarrelStrength"].ValueAs<int>();
  bool m_wideScreen = s_runtime_config["WideScreen"].ValueAs<bool>();
  bool m_Overlay = s_runtime_config["Overlay"].ValueAs<bool>();
  bool m_scanLine = s_runtime_config["DefaultScanline"].ValueAs<bool>();
  int videoPort = s_runtime_config["VideoPort"].ValueAs<int>();
  std::string decoderCodec = "H265";
  if (s_runtime_config.TryGet("Codec") && !s_runtime_config["Codec"].Empty())
    decoderCodec = s_runtime_config["Codec"].ValueAs<std::string>();
  else if (s_runtime_config.TryGet("Decoder") && !s_runtime_config["Decoder"].Empty())
    decoderCodec = s_runtime_config["Decoder"].ValueAs<std::string>();
  else if (s_runtime_config.TryGet("Decorder") && !s_runtime_config["Decorder"].Empty())
    decoderCodec = s_runtime_config["Decorder"].ValueAs<std::string>();

  std::string videoEncoder = "AUTO";
  if (s_runtime_config.TryGet("VideoEncoder") && !s_runtime_config["VideoEncoder"].Empty())
    videoEncoder = s_runtime_config["VideoEncoder"].ValueAs<std::string>();

  SuperAA *superAA = new SuperAA(aaValue, CRTcolors, m_scanLine, scanlineStrength, totalXRes, totalYRes, BarrelStrength, game.title.c_str(), m_wideScreen, m_Overlay, s_configFilePath.c_str());
  BOOT_TIME("SuperAA Init start");
  superAA->Init(totalXRes, totalYRes, videoPort, streamingEnabled && !netlinkHost, decoderCodec, videoEncoder); // pass actual frame sizes here
  BOOT_TIME("SuperAA Init done");
  if (remoteSlot)
    superAA->SetEncodeOn(false);   // 11/24: nobody yet

  // Re-initialize ImGui for gameplay overlay
  if (!ImGui::GetCurrentContext())
    ImGui::CreateContext();
  if (ImGui::GetIO().Fonts->Fonts.empty())
    PonUI::AddWindowsFont(16.0f);   // 11/24 (owner): the overlay's text in a Windows font
  s_tagFont = PonUI::AddWindowsFont(24.0f, true);   // 12/05: the name tags (Japanese names: the glyphs load as needed)
  g_spkHitViz = s_runtime_config["HitSpheres"].ValueAsDefault<bool>(false);   // 12/22 (owner): the hit spheres over the picture
  s_tagModeLocal = !s_runtime_config["NameTags"].ValueAsDefault<bool>(false) ? 4 : !s_runtime_config["NameTagSelf"].ValueAsDefault<bool>(true) ? 1 : 0;
  s_tagModeStream = s_tagModeLocal;
  // 12/27 (owner): shadows cast by the sun, darkened corners, glowing lights and water (Graphics/New3D/R3DEffects.h), F2 switches them
  g_r3dEffects.shadows = s_runtime_config["Shadows"].ValueAsDefault<bool>(false);
  g_r3dEffects.ao = s_runtime_config["AmbientOcclusion"].ValueAsDefault<bool>(false);
  g_r3dEffects.bloom = s_runtime_config["Bloom"].ValueAsDefault<bool>(false);
  g_r3dEffects.bloomStrength = std::clamp(s_runtime_config["BloomStrength"].ValueAsDefault<int>(60), 0, 100) / 100.0f;
  g_r3dEffects.water = s_runtime_config["WaterReflection"].ValueAsDefault<bool>(false);
  g_r3dEffects.waterStrength = std::clamp(s_runtime_config["WaterReflectionStrength"].ValueAsDefault<int>(70), 0, 100) / 100.0f;
  g_r3dEffects.lights = s_runtime_config["EffectLights"].ValueAsDefault<bool>(false);
  g_r3dEffects.lightStrength = std::clamp(s_runtime_config["EffectLightStrength"].ValueAsDefault<int>(60), 0, 100) / 100.0f;
  g_r3dEffects.colour = s_runtime_config["ColourGrading"].ValueAsDefault<bool>(false);
  g_r3dEffects.colourStrength = std::clamp(s_runtime_config["ColourGradingStrength"].ValueAsDefault<int>(60), 0, 100) / 100.0f;
  g_r3dEffects.wet = s_runtime_config["WetFloor"].ValueAsDefault<bool>(false);
  g_r3dEffects.wetStrength = std::clamp(s_runtime_config["WetFloorStrength"].ValueAsDefault<int>(50), 0, 100) / 100.0f;
  g_r3dEffects.shafts = s_runtime_config["LightShafts"].ValueAsDefault<bool>(false);
  g_r3dEffects.shaftStrength = std::clamp(s_runtime_config["LightShaftsStrength"].ValueAsDefault<int>(50), 0, 100) / 100.0f;
  g_r3dEffects.haze = s_runtime_config["HeatHaze"].ValueAsDefault<bool>(false);
  g_r3dEffects.hazeStrength = std::clamp(s_runtime_config["HeatHazeStrength"].ValueAsDefault<int>(50), 0, 100) / 100.0f;
  g_r3dEffects.rim = s_runtime_config["RimLight"].ValueAsDefault<bool>(false);
  g_r3dEffects.rimStrength = std::clamp(s_runtime_config["RimLightStrength"].ValueAsDefault<int>(50), 0, 100) / 100.0f;
  g_r3dEffects.blur = s_runtime_config["DistanceBlur"].ValueAsDefault<bool>(false);
  g_r3dEffects.blurStrength = std::clamp(s_runtime_config["DistanceBlurStrength"].ValueAsDefault<int>(50), 0, 100) / 100.0f;
  g_r3dEffects.shadowStrength = std::clamp(s_runtime_config["ShadowStrength"].ValueAsDefault<int>(50), 0, 100) / 100.0f;
  g_r3dEffects.aoStrength = std::clamp(s_runtime_config["AmbientOcclusionStrength"].ValueAsDefault<int>(80), 0, 100) / 100.0f;
  // 12/05 (owner): our player's name for the others' tags - a LOCAL cabinet's ini PlayerName (or "P<slot>"); a stream /
  // netlink slot gets its player's Discord name when one connects (below)
  if (!streamingEnabled && !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false))
  {
    std::string pn = s_runtime_config["PlayerName"].ValueAsDefault<std::string>("");
    const int lp = (int) s_runtime_config["LinkPlay"].ValueAsDefault<int64_t>(0);
    if (pn.empty())
      pn = "P" + std::to_string(lp >= 1 && lp <= 8 ? lp : 1);
    SpikeoutSetPlayerName(pn);
    // 12/07 (owner): the launcher's login, PonMi/Config/DiscordLogin.ini (one up from the cabinet folder), when it is there
    if (std::ifstream("../Config/DiscordLogin.ini").good())
      DiscordAuth::SetLoginFile("../Config/DiscordLogin.ini");
    // 12/07 (owner: "on a LOCAL cabinet my tag = my Discord nickname"): logged in to Discord (the login file above)
    // -> the server nickname (else the Discord display name), looked up in the background (network, a few seconds); until
    // then / without a login: PlayerName / P<slot> as above
    if (DiscordAuth::GetState() == DiscordAuth::State::LoggedIn)
    {
      std::thread([]() {
        std::string name = DiscordAuth::UserName();
        std::string token;
        if (DiscordAuth::HostConfigured() && DiscordAuth::GetAccessToken(token) && !token.empty())
        {
          std::string nick, id, avh;
          bool gav = false;
          if (DiscordAuth::CheckMember(token, nick, id, &avh, &gav) == DiscordAuth::Check::Member)
          {
            if (!nick.empty())
              name = nick;
            uint8_t av[25];
            SpkBuildAvatar(id, avh, gav, av);
            if (!name.empty())
              SpikeoutSetPlayerName(name);
            SpikeoutSetPlayerAvatar(av);
            printf("[NameTags] our name: the Discord name, icon %s\n", (av[24] & 2) ? "set" : "the default");
            return;
          }
        }
        if (!name.empty())
        {
          SpikeoutSetPlayerName(name);
          printf("[NameTags] our name: the Discord name\n");
        }
      }).detach();
    }
  }
  ImGui_ImplSDL2_InitForOpenGL(s_window, SDL_GL_GetCurrentContext());
  ImGui_ImplOpenGL3_Init("#version 150");

  s_debugEncoder = (streamingEnabled && superAA->IsStreamingEnabled()) ? &superAA->GetEncoder() : nullptr;

  // P1 (11/16): the remote meta keys (Alt+D, bitrate up/down) came in through the ViGEm/XInput receiver,
  // which was removed. They come back through the new SessionServer in P4 (design SV-15, D-6).

  // 11/23 netlink: the client's latency display (F3), on our own window
  superAA->SetLocalOverlayCallback([](GLuint fbo, int w, int h) {
    if (!ImGui::GetCurrentContext())
      return;
    NetlinkStats st = NetlinkClientStats();
    const bool hud = s_netlinkHud;                    // 12/29 (owner): the frame rate in every mode
    const bool tags = (s_tagModeLocal < 4 && g_spkNameTags.n > 0) || g_spkHitViz;   // 12/05 (owner): name tags on our window (F4); 12/22 HitSpheres
    // Netplay step 2: the latency display of a one-cabinet game (F3) - a seat, a spectator, the host
    const Netplay::Stats np = Netplay::ClientStats();
    if (s_netlinkHud && (np.on || Netplay::HostOn()))
    {
      const bool host = Netplay::HostOn();
      const Netplay::NetInfo net = host ? Netplay::HostInfo() : np.net;
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
      glViewport(0, 0, w, h);
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplSDL2_NewFrame();
      ImGui::NewFrame();
      ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_Always);
      ImGui::SetNextWindowBgAlpha(0.6f);
      ImGui::Begin("##netplay_latency", nullptr,
                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
      const ImVec4 head(0.55f, 0.85f, 1.0f, 1.0f), val(1.0f, 1.0f, 1.0f, 1.0f), dim(0.7f, 0.7f, 0.7f, 1.0f);
      if (host)
        ImGui::TextColored(head, "NETPLAY  host");
      else if (np.seat)
        ImGui::TextColored(head, "NETPLAY  %dP%s", np.seat, s_netplayRoom ? "" : "  (home test)");
      else
        ImGui::TextColored(head, "NETPLAY  spectator");
      if (s_fps > 0.0)
        ImGui::TextColored(val, "FPS:                 %.3f", s_fps);
      else
        ImGui::TextColored(dim, "FPS:                 -");
      // both seats, as the host tells everybody: round trip to the host, control -> the frame that has it
      for (int k = 0; k < Netplay::kMaxSeats; k++)
      {
        const Netplay::SeatInfo &si = net.seats[k];
        const char *me = !host && np.seat == k + 1 ? "  (you)" : "";
        if (si.name.empty())
          ImGui::TextColored(dim, "%dP  -", k + 1);
        else if (si.rttMs < 0)
          ImGui::TextColored(val, "%dP  %-16s ping    - ms%s", k + 1, si.name.c_str(), me);
        else if (si.buttonMs < 0)
          ImGui::TextColored(val, "%dP  %-16s ping %4d ms%s", k + 1, si.name.c_str(), si.rttMs, me);
        else
          ImGui::TextColored(val, "%dP  %-16s ping %4d ms   button -> game %4d ms%s", k + 1, si.name.c_str(), si.rttMs, si.buttonMs, me);
      }
      ImGui::TextColored(net.spectators ? val : dim, "Spectators:          %d of %d", net.spectators, Netplay::kMaxSpectators);
      if (!host)
      {
        if (np.rttMs >= 0)
          ImGui::TextColored(val, "Round trip (ping):   %d ms", np.rttMs);
        else
          ImGui::TextColored(dim, "Round trip (ping):   -");
        ImGui::TextColored(val, "Buffer:              %d frames, setting %d", np.backlog, s_netlinkBuffer);
        if (np.seat && np.buttonMs >= 0)
          ImGui::TextColored(val, "Button -> game:      %d ms  (avg %d)", np.buttonMs, np.buttonAvgMs);
        else if (np.seat)
          ImGui::TextColored(dim, "Button -> game:      press a button");
        if (np.seat)
          ImGui::TextColored(dim, "  on screen about one frame later");
        ImGui::TextColored(np.checksBad ? ImVec4(1.0f, 0.75f, 0.3f, 1.0f) : val, "Checks:              %d ok, %d differed, %d resyncs", np.checksOk, np.checksBad, np.resyncs);
      }
      ImGui::End();
      DrawModeNotice(w, h);
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      return;
    }
    if (!hud && !tags && !ModeNoticeOn())
      return;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();
    if (g_spkHitViz)
      DrawHitSpheres();
    if (s_tagModeLocal < 4 && g_spkNameTags.n > 0)
      DrawNameTags(s_tagModeLocal, s_tagNamesLocal);
    DrawModeNotice(w, h);
    if (!hud)
    {
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      return;
    }
    ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("##netlink_latency", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
    const ImVec4 head(0.55f, 0.85f, 1.0f, 1.0f), val(1.0f, 1.0f, 1.0f, 1.0f), dim(0.7f, 0.7f, 0.7f, 1.0f);
    if (st.on)
      ImGui::TextColored(head, "NETLINK  slot %d  node %d%s", st.slot, st.node, st.session ? "" : "  (home test)");
    const char *gap = st.on ? "                " : "";   // (alone: short, beside the game's own icon)
    if (s_fps > 0.0)
      ImGui::TextColored(val, "FPS: %s%.3f", gap, s_fps);
    else
      ImGui::TextColored(dim, "FPS: %s-", gap);
    if (!st.on)
    {
      ImGui::End();
      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      return;
    }
    if (st.rttMs >= 0)
      ImGui::TextColored(val, "Round trip (ping):   %d ms", st.rttMs);
    else
      ImGui::TextColored(dim, "Round trip (ping):   -");
    ImGui::TextColored(val, "Buffer:              %d frames (%d ms), setting %d", st.backlog, (st.backlog * 1000 + 28) / 57, s_netlinkBuffer);
    if (st.inputMs >= 0)
      ImGui::TextColored(val, "Button -> game:      %d ms  (avg %d)", st.inputMs, st.inputAvgMs);
    else
      ImGui::TextColored(dim, "Button -> game:      press a button after a pause");
    ImGui::TextColored(dim, "  on screen about one frame (17 ms) later");
    ImGui::TextColored(val, "Link data:           %.0f kbit/s", st.kbps);
    ImGui::End();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
  });

  // Pre-encode callback: render debug panel / notifications into the stream
  superAA->SetPreEncodeCallback([decoderCodec, superAA](GLuint fboID, int w, int h) {
    if (!ImGui::GetCurrentContext())
      return;

    float now = SDL_GetTicks() / 1000.0f;

    bool hasBitrate = false;   // 11/24: the bitrate notice is the client's now (PushBitrateNotify sends a NOTICE)
    (void) now;
    // 12/05 (owner): the name tags in the stream picture (the stream client's F4 turns them off / on)
    const bool tags = s_tagModeStream < 4 && g_spkNameTags.n > 0 && superAA->IsStreamingEnabled() && superAA->IsEncodeOn();
    bool needDraw   = s_debugPanelVisible || hasBitrate || tags;
    if (!needDraw) return;

    GLint prevFBO = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fboID);
    glViewport(0, 0, w, h);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    {
      // 12/05 (owner: no names on a stream client): the stream picture's own size - a host starts minimized, and a
      // minimized window gives ImGui a 0 x 0 display (every tag was "off the screen")
      ImGuiIO &io = ImGui::GetIO();   // (w, h = the window's size, as a shown window gives it)
      io.DisplaySize = ImVec2((float) w, (float) h);
      io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    }
    ImGui::NewFrame();
    if (tags)
      DrawNameTags(s_tagModeStream);

    // Debug panel (Alt+D)
    if (s_debugPanelVisible)
    {
      ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_Always);
      ImGui::SetNextWindowSize(ImVec2(260.0f, 60.0f), ImGuiCond_Always);
      ImGui::SetNextWindowBgAlpha(0.6f);
      ImGui::Begin("##debugpanel_stream", nullptr,
                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                   ImGuiWindowFlags_NoSavedSettings);
      if (s_debugEncoder)
      {
        float mbps = s_debugEncoder->GetBitrateBps() / 1000000.0f;
        ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.8f, 1.0f), "UDP Video TX: %.2f Mbps", mbps);
      }
      ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "Codec: %s", decoderCodec.c_str());
      ImGui::End();
    }

    // Bitrate notification (top-center, 4s)
    if (hasBitrate)
    {
      float remain = s_bitrateNotify.expireTime - now;
      float alpha  = remain < 1.0f ? remain : 1.0f;
      float winW   = 340.0f;
      ImGui::SetNextWindowPos(ImVec2((w - winW) * 0.5f, 10.0f), ImGuiCond_Always);
      ImGui::SetNextWindowSize(ImVec2(winW, 36.0f), ImGuiCond_Always);
      ImGui::SetNextWindowBgAlpha(0.55f * alpha);
      ImGui::Begin("##bitrate_notify", nullptr,
                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                   ImGuiWindowFlags_NoSavedSettings);
      ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.3f, alpha), "%s", s_bitrateNotify.message.c_str());
      ImGui::End();
    }

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glDisable(GL_BLEND);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prevFBO);
  });

  int sessionPort = s_runtime_config["HandshakePort"].ValueAs<int>();
  int inputPort   = s_runtime_config["XinputPort"].ValueAsDefault<int>(sessionPort - 1);

  streamingEnabled = superAA->IsStreamingEnabled() || netlinkHost;
  printf("[Streaming] %s (%s)\n", streamingEnabled ? "true" : "false", netlinkHost ? "netlink: link data, no video" : decoderCodec.c_str());
  // P4 (2026-11-16): one SessionServer per server = one slot (design 4.2). Replaces the old HandshakeServer
  // (text protocol, spectators, LinkPlay=0 two-slot mode, 1-min idle kick).
  if (streamingEnabled)
  {
    int linkplay = (int)s_runtime_config["LinkPlay"].ValueAsDefault<int64_t>(0);
    SessionServer::Callbacks cb;
    cb.onConnected = [superAA, linkplay, netlinkHost, remoteSlot](const std::string &name, const std::string &ip) {
      if (remoteSlot)
      {
        const bool nl = s_session.ClientIsNetlink();
        printf("[Session] REMOTE slot: %s joined as %s\n", name.c_str(), nl ? "NETLINK (link data)" : "STREAM (video)");
        superAA->SetEncodeOn(!nl);
        if (!nl)
          superAA->GetEncoder().RequestKeyframe();
      }
      else if (!netlinkHost)
        superAA->GetEncoder().RequestKeyframe();   // the new client starts with a keyframe
#ifdef SUPERMODEL_WIN32
      s_remoteSlotMgr.SetSlotClientCount(linkplay, 1);
      s_remoteSlotMgr.SetSlotPlayer(linkplay, name);
      s_remoteSlotMgr.SetSlotOccupied();
#endif
      SpikeoutSetPlayerName(name);   // 12/05 (owner): the name tags
    };
    cb.onDisconnected = [superAA, linkplay, netlinkHost, remoteSlot](const char *why) {
      if (!netlinkHost)
      {
        superAA->GetEncoder().SetDestEndpoints({});
        SetAudioDestEndpoints({});
      }
      if (netlinkHost || remoteSlot)
        NetlinkHostDropClient();   // the link data stops with the session
      if (remoteSlot)
        superAA->SetEncodeOn(false);   // 11/24: nobody in the REMOTE slot
#ifdef SUPERMODEL_WIN32
      s_remoteSlotMgr.SetSlotClientCount(linkplay, 0);
      s_remoteSlotMgr.SetSlotPlayer(linkplay, "");
      s_remoteSlotMgr.SetSlotAvailable();
#endif
      SpikeoutSetPlayerName("");
    };
    cb.onKeyframeRequest = [superAA, netlinkHost]() {
      if (!netlinkHost && superAA->IsEncodeOn())
        superAA->GetEncoder().RequestKeyframe();
    };
    cb.onMetaKeys = [](uint8_t risen) {
      if (risen & StreamProto::META_NAMES)   // 12/05 (owner): the stream client's F4
      {
        s_tagModeStream = (s_tagModeStream + 1) % 5;
        printf("[NameTags] In the stream picture: %s\n", kTagModeName[s_tagModeStream]);
      }
      // Bitrate ceiling up/down from the client's arrow keys (SV-15, same as the old XInput meta keys)
      if (risen & StreamProto::META_BITRATE_UP)
      {
        int newCeil = std::min(s_currentAvgBitrate + s_bitrateStep, s_bitrateMax);
        if (newCeil != s_currentAvgBitrate)
        {
          s_currentAvgBitrate = newCeil;
          printf("[Bitrate] Ceiling UP -> %d bps\n", s_currentAvgBitrate);
          PushBitrateNotify(s_currentAvgBitrate, "manual UP");
        }
      }
      if (risen & StreamProto::META_BITRATE_DOWN)
      {
        int newCeil = std::max(s_currentAvgBitrate - s_bitrateStep, s_bitrateMin);
        if (newCeil != s_currentAvgBitrate)
        {
          s_currentAvgBitrate = newCeil;
          printf("[Bitrate] Ceiling DOWN -> %d bps\n", s_currentAvgBitrate);
          PushBitrateNotify(s_currentAvgBitrate, "manual DOWN");
        }
      }
      // META_ALT_D (host debug panel) is reserved; whether to carry it over is still open (design D-6).
    };
    // SV-18 (11/16): room password from the launcher (StreamPassword = DPAPI:..., blank = public)
    {
      bool unreadable = false;
      std::string pw = RoomPassword::FromIni(s_runtime_config["StreamPassword"].ValueAsDefault<std::string>(""), &unreadable);
      if (unreadable)
        printf("[Session] StreamPassword cannot be decrypted (another Windows user / PC?) -> nobody can join. Set it again in the launcher.\n");
      else if (!pw.empty())
        printf("[Session] Room password is set (players must enter it)\n");
      s_session.SetPassword(pw);
    }
    s_session.SetNetlink(netlinkHost);
    s_session.SetAuto(remoteSlot);   // 11/24
    s_session.SetWatch(s_runtime_config["NetlinkWatchOnline"].ValueAsDefault<bool>(false));   // 12/05 (owner): the lobby shows WATCH
    if (!s_session.Start(linkplay, sessionPort, inputPort, netlinkHost ? 0 : superAA->GetEncoder().GetWidth(),
                         netlinkHost ? 0 : superAA->GetEncoder().GetHeight(), decoderCodec, cb))
      printf("[Session] Failed to start the session server (ports %d / %d)\n", sessionPort, inputPort);
  }

  IRender2D *Render2D = CreateRender2D(Model3);
  IRender3D *Render3D = CreateRender3D(Model3);

  UpscaleMode upscaleMode = (UpscaleMode)s_runtime_config["UpscaleMode"].ValueAs<int>();

  if (Result::OKAY != Render2D->Init(xOffset * aaValue, yOffset * aaValue, xRes * aaValue, yRes * aaValue, totalXRes * aaValue, totalYRes * aaValue, superAA->GetTargetID(), upscaleMode))
    goto QuitError;
  if (Render3D && Result::OKAY != Render3D->Init(xOffset * aaValue, yOffset * aaValue, xRes * aaValue, yRes * aaValue, totalXRes * aaValue, totalYRes * aaValue, superAA->GetTargetID()))
    goto QuitError;

  BOOT_TIME("Render2D / Render3D Init done");
  Model3->AttachRenderers(Render2D, Render3D, superAA);

  // Reset emulator
  Model3->Reset();
  BOOT_TIME("Reset done");

  // Load initial save state if requested
  if (!initialState.empty())
  {
    LoadState(Model3, initialState);
    BOOT_TIME("initial state loaded");
  }

#ifdef SUPERMODEL_DEBUGGER
  // If debugger was supplied, set it as logger and attach it to system
  oldLogger = GetLogger();
  if (Debugger != NULL)
  {
    SetLogger(Debugger);
    Debugger->Attach();
  }
#endif // SUPERMODEL_DEBUGGER

  // Emulate!
  fpsFramesElapsed = 0;
  prevFPSTicks = SDL_GetPerformanceCounter();
  quit = false;
  paused = false;
  dumpTimings = false;
#ifdef DEBUG
  if (dynamic_cast<CModel3GraphicsState *>(Model3))
  {
    TestPolygonHeaderBits(Model3);
    quit = true;
  }

#endif
  // Netplay step 1: the determinism test saves / loads the whole machine in memory, between frames
  if (s_detTest.mode != DetTest::MODE_OFF)
  {
    if (!Model3->SupportsSaveStates())
      ErrorLog("-dettest: this game has no save states.");
    else
    {
      s_detTest.dir = FileSystemPath::GetPath(FileSystemPath::Saves);
      s_detTest.game = game.name;
      const Netplay::StateIO io = MakeStateIO(Model3, "dettest (memory)");
      s_detTest.save = io.save;
      s_detTest.load = io.load;
      DetTest::Start(s_detTest);
    }
  }
  // Netplay step 2: the host of a one-cabinet game (ini / -set NetplayHost = 1; the host screen starts it so), or
  // a seat's client (NetplayConnect, joined in main before the game was made)
  if (s_runtime_config["NetplayHost"].ValueAsDefault<bool>(false) && !Netplay::ClientOn())
  {
    if (!Model3->SupportsSaveStates())
      ErrorLog("Netplay: this game has no save states, it cannot be hosted.");
    else
    {
      Netplay::HostSetup hs;
      hs.port = s_runtime_config["NetplayPort"].ValueAsDefault<int>(Netplay::kDefaultPort);
      hs.seats = s_runtime_config["NetplaySeats"].ValueAsDefault<int>(Netplay::kMaxSeats);
      hs.checkEvery = s_runtime_config["NetplayCheckEvery"].ValueAsDefault<int>(300);
      for (int i = 0; i < Netplay::kSettingKeyCount; i++)
      {
        const std::string v = s_runtime_config[Netplay::kSettingKeys[i]].ValueAsDefault<std::string>("");
        if (!v.empty())
          hs.settings += std::string(Netplay::kSettingKeys[i]) + "=" + v + "\n";
      }
      hs.io = MakeStateIO(Model3, "netplay (memory)");
      // a client that names a session key must be the one in that seat's room, at that address
      hs.room = [](int seat, uint32_t ip, uint32_t key, std::string &name) {
        if (seat < 1 || seat > s_npSeats)
          return false;
        sockaddr_in from = {};
        from.sin_family = AF_INET;
        from.sin_addr.s_addr = ip;
        if (!s_npSession[seat - 1].IsSessionOf(from, key))
          return false;
        name = s_npSession[seat - 1].GetPlayerName();
        return true;
      };
      hs.spectator = NetplayCheckSpectator;
      if (!Netplay::HostStart(hs))
        ErrorLog("Netplay: the host could not start (is TCP port %d in use?).", hs.port);
      else
        NetplayStartRooms(game.name, hs.seats);
    }
  }
  else if (Netplay::ClientOn())
    Netplay::ClientStart(MakeStateIO(Model3, "netplay (memory)"));
  BOOT_TIME("main loop start");
  while (!quit)
  {
    // Netplay step 2: the game is over for a seat's client (host gone, kicked)
    {
      std::string why;
      if (Netplay::ClientEnded(why) || (s_netplayRoom && NetlinkRoomEnded(why)))
      {
        printf("[Netplay] Client: leaving the game: %s\n", why.c_str());
        s_netlinkLeave = why;   // (joined from the lobby: shown there)
        quit = true;
        break;
      }
      // the room's idle kick counts changes of our controls
      if (s_netplayRoom)
        NetlinkRoomInput(Netplay::ClientPadSignature());
    }
    // 11/23 netlink phase 3: our room session / the host's link data is over (BYE, kick, idle kick, host gone):
    // leave the game (Main goes back to the lobby with why)
    {
      std::string why;
      if (NetlinkClientEnded(why))
      {
        printf("[Netlink] Client: leaving the game: %s\n", why.c_str());
        s_netlinkLeave = why;
        quit = true;
        break;
      }
    }
    static uint32_t lastBitrateUpdate = 0;
    uint32_t now = GetTickCount();
    if (streamingEnabled && !netlinkHost && superAA->IsEncodeOn() && (now - lastBitrateUpdate > 1500))   // 11/23: no video on a netlink slot (11/24: nor on a REMOTE slot without a stream client)
    {
        lastBitrateUpdate = now;

        // s_currentAvgBitrate = user-controlled ceiling (cursor up/down)
        const int BASE_AVG = s_currentAvgBitrate;
        const int BASE_MAX = std::min(BASE_AVG + s_bitrateStep, s_bitrateMax);
        const int MIN_AVG  = s_bitrateMin;
        const int MIN_MAX  = s_bitrateMin * 2;

        static int currentAvg = BASE_AVG;
        static int currentMax = BASE_MAX;
        static uint32_t lastLossTime = 0;

        // Clamp immediately if ceiling was lowered by user
        if (currentAvg > BASE_AVG)
        {
            currentAvg = BASE_AVG;
            currentMax = BASE_MAX;
            superAA->GetEncoder().ReconfigureBitrate(currentAvg, currentMax);
            printf("[AdaptiveBitrate] Ceiling lowered -> clamped to avg=%d max=%d\n", currentAvg, currentMax);
            PushBitrateNotify(currentAvg, "auto clamp");
        }

        uint32_t statusTime = s_session.GetLastStatusTime();
        float lossRate = s_session.GetLatestLossRate();

        bool hasRecentStatus = (statusTime != 0 && (now - statusTime < 5000));

        if (!hasRecentStatus)
        {
            if (currentAvg != MIN_AVG)
            {
                currentAvg = MIN_AVG;
                currentMax = MIN_MAX;
                superAA->GetEncoder().ReconfigureBitrate(currentAvg, currentMax);
                printf("[AdaptiveBitrate] No status from client for 5s. Dropping to fallback minimum bitrate.\n");
                PushBitrateNotify(currentAvg, "auto: no status");
            }
        }
        else
        {
            if (lossRate > 0.02f)
            {
                int newAvg = currentAvg - 500000;
                if (newAvg < MIN_AVG) newAvg = MIN_AVG;
                int newMax = std::min((int)(newAvg * 1.6), BASE_MAX);
                if (newMax < MIN_MAX) newMax = MIN_MAX;

                lastLossTime = now;

                if (newAvg != currentAvg)
                {
                    currentAvg = newAvg;
                    currentMax = newMax;
                    superAA->GetEncoder().ReconfigureBitrate(currentAvg, currentMax);
                    printf("[AdaptiveBitrate] Loss rate %.2f%% > 2%%. Decreasing bitrate to avg=%d, max=%d\n", lossRate * 100.0f, currentAvg, currentMax);
                    PushBitrateNotify(currentAvg, "auto: loss");
                }
            }
            else if (lossRate == 0.0f)
            {
                if (now - lastLossTime > 5000)
                {
                    int newAvg = currentAvg + 300000;
                    if (newAvg > BASE_AVG) newAvg = BASE_AVG;
                    int newMax = std::min((int)(newAvg * 1.6), BASE_MAX);
                    if (newMax > BASE_MAX) newMax = BASE_MAX;

                    if (newAvg != currentAvg)
                    {
                        currentAvg = newAvg;
                        currentMax = newMax;
                        superAA->GetEncoder().ReconfigureBitrate(currentAvg, currentMax);
                        printf("[AdaptiveBitrate] Clean stream. Increasing bitrate to avg=%d, max=%d\n", currentAvg, currentMax);
                        PushBitrateNotify(currentAvg, "auto: clean");
                    }
                }
            }
        }
    }

    // 11/23 main6 netlink client: the host's state, before our next frame (the link data waits for it)
    {
      std::vector<char> st;
      if (NetlinkClientTakeState(st))
      {
        // 11/24: straight from memory (it went through Saves\netlink_client.st: 48 MB on the disk, 1.4 s)
        Model3->PauseThreads();
        LoadState(Model3, "netlink state (memory)", &st);
        Model3->ResumeThreads();
        NetlinkClientStateLoaded();
        NetlinkTime("client: state loaded (the game runs from here)");
        // phase 2: our first frame plays the inputs node k read in it (they come with the host's frame F+1)
        if (CModel3 *m3 = dynamic_cast<CModel3 *>(Model3))
          if (CSimNetBoard *nb = dynamic_cast<CSimNetBoard *>(m3->GetNetBoard()))
            nb->ClonePrime();
      }
    }

    // 12/27 (owner): a seat played by a client (InputSystem = NONE) takes no save state / load state / slot change:
    // the client's pad comes in this PC's layout, so its buttons for them would work here, and on every linked node
    // (nor does a NETLINK client on its own PC: its game follows the host's, a load would put it out of step)
    const bool stateKeys = CRemoteInputSystem::GetInstance() == nullptr && !NetlinkClientOn() &&
                           s_runtime_config["NetlinkConnect"].ValueAsDefault<std::string>("").empty();
    bool currentLoadStatePressed = stateKeys && Inputs->uiLoadState->Pressed();
    if (replayRequested && !replayStarted)
    {
      ReplayPlayer::Start(replayFile.c_str());
      replayStarted = true;
    }

    if (!Inputs->Poll(&game, xOffset, yOffset, xRes, yRes))
    {
      quit = true;
    }
    // 11/23 main6 netlink phase 1: on a client, our pad (read with our own ini) goes to the host's node in its
    // STREAM layout; our own game (the clone) plays what that node read, so it never sees these directly.
    if (NetlinkClientOn() && !NetlinkClientIsWatch())   // (the satellite only watches)
    {
      s_nlPadInputs = Inputs;                      // 11/24: also read between frames (NetlinkPadPeek)
      NetlinkPadSend(NetlinkPadMsg(Inputs, false));
    }
    else
      s_nlPadInputs = nullptr;
    // 11/24: with no frame of the host's in hand (NetlinkBuffer = 0, or the line is late) the net board would block
    // inside RunFrame; wait here instead (up to 40 ms, then the net board waits as before), reading the pad meanwhile
    // 11/29: the frame needs only node k's input record of it (the host sends it before its ring loop) - take it
    // here, before the frame, instead of waiting for the host's next frame at the end of the one before. While
    // waiting, wake as soon as something comes (not every 1 ms tick), reading the pad at least every 1 ms.
    CSimNetBoard *nlBoard = nullptr;
    if (s_nlPadInputs && !paused)
      if (CModel3 *m3 = dynamic_cast<CModel3 *>(Model3))
        nlBoard = dynamic_cast<CSimNetBoard *>(m3->GetNetBoard());
    if (nlBoard && nlBoard->CloneEarly())
    {
      if (!nlBoard->CloneInputsReady())
      {
        uint64_t until = SDL_GetPerformanceCounter() + s_perfCounterFrequency * 40 / 1000;
        while (!nlBoard->CloneInputsReady() && SDL_GetPerformanceCounter() < until)
        {
          SatelliteTapWaitAny(1);
          NetlinkPadPeek();
        }
      }
      nlBoard->CloneBeginFrame();   // (waits on if 40 ms went by)
    }
    else if (s_nlPadInputs && !paused && SatelliteTapBacklog() == 0)
    {
      uint64_t until = SDL_GetPerformanceCounter() + s_perfCounterFrequency * 40 / 1000;
      while (SatelliteTapBacklog() == 0 && SDL_GetPerformanceCounter() < until)
      {
        SatelliteTapWaitAny(1);
        NetlinkPadPeek();
      }
    }
    static bool frameFlip = false;
    // Render if paused, otherwise run a frame (alternate every 2 loops if 120fps interpolation is active)
    if (paused)
    {
      Model3->RenderFrame();
    }
    else if (frameInterpolation120)
    {
      if (frameFlip)
      {
        // Odd frame: Skip emulating PPC/game logic, just trigger a render pass
        // to invoke SuperAA::Draw() and display the mixed intermediate frame
        Model3->RenderFrame();
      }
      else
      {
        // Even frame: Emulate next game frame (PPC instruction execution & audio/video update)
        RunEmuFrame(Model3, Inputs);
      }
      frameFlip = !frameFlip;
    }
    else
    {
      RunEmuFrame(Model3, Inputs);
    }

    // 11/24 test (ini MemStateTest = 1): at frame 600, the memory save = the file save, then load it back from memory
    {
      static int s_mstFrame = 0;
      if (++s_mstFrame == 600 && s_runtime_config["MemStateTest"].ValueAsDefault<bool>(false))
      {
        std::string path = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Saves) << "memtest.st";
        std::vector<char> mem;
        Model3->PauseThreads();
        SaveState(Model3, "memtest (memory)", &mem);
        SaveState(Model3, path);
        std::vector<char> disk;
        if (FILE *f = fopen(path.c_str(), "rb"))
        {
          fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
          disk.resize((size_t) n);
          if (fread(disk.data(), 1, (size_t) n, f) != (size_t) n) disk.clear();
          fclose(f);
        }
        LoadState(Model3, "memtest (memory)", &mem);
        Model3->ResumeThreads();
        InfoLog("MemStateTest: memory %u bytes, file %u bytes, same = %d", (unsigned) mem.size(), (unsigned) disk.size(), (int) (mem == disk));
      }
    }

    // 11/23 main6 netlink: a new client on our node gets our state at the end of this frame (Network/Netlink.h)
    if (NetlinkHostTakeSaveRequest())
    {
      // 11/24: saved into memory (it went through Saves\netlink_host.st: 48 MB written and read back)
      std::vector<char> st;
      Model3->PauseThreads();
      SaveState(Model3, "netlink state (memory)", &st);
      Model3->ResumeThreads();
      NetlinkTime("host: save state made in memory (%u bytes)", (unsigned) st.size());
      NetlinkHostSetState(std::move(st));
    }

    // 11/23 main6: the link frame of a synced save / load has just ended (set by the net board in RunFrame)
    if (g_netStateDo)
    {
      int action = g_netStateDo;
      g_netStateDo = 0;
      s_saveSlot = (unsigned)g_netStateDoSlot % 10;
      Model3->PauseThreads();
      SetAudioEnabled(false);
      if (action == 1)
        SaveState(Model3);
      else
        LoadState(Model3);
      Model3->ResumeThreads();
      SetAudioEnabled(true);
    }

#ifdef SUPERMODEL_DEBUGGER
    bool processUI = true;
    if (Debugger != NULL)
    {
      Debugger->Poll();

      // Check if debugger requests exit or pause
      if (Debugger->CheckExit())
      {
        quit = true;
        processUI = false;
      }
      else if (Debugger->CheckPause())
      {
        paused = true;
        processUI = false;
      }
    }
    if (processUI)
    {
#endif // SUPERMODEL_DEBUGGER

      // Check UI controls
      if (Inputs->uiExit->Pressed())
      {
        if (ReplayPlayer::IsPlaying())
        {
          printf("[Replay] UIExit -> stop replay\n");
          ReplayPlayer::Stop();
        }
        else
        {
          // Quit emulator
          quit = true;
        }
      }
      else if (Inputs->uiToggleScanline->Pressed())
      {
        superAA->ToggleScanline();
      }
      else if (Inputs->uiScanlineIncrease->Pressed())
      {
        superAA->IncreaseScanlineStrength();
      }
      else if (Inputs->uiScanlineDecrease->Pressed())
      {
        superAA->DecreaseScanlineStrength();
      }
      else if (Inputs->uiBarrelEffect->Pressed())
      {
        superAA->ToggleBarrelEffect();
      }
      else if (Inputs->uiBarrelIncrease->Pressed())
      {
        superAA->IncreaseBarrelStrength();
      }
      else if (Inputs->uiBarrelDecrease->Pressed())
      {
        superAA->DecreaseBarrelStrength();
      }
      else if (Inputs->uiMixEffect->Pressed())
      {
        superAA->ToggleMixEffect();
      }

      else if (Inputs->uiMixIncrease->Pressed())
      {
        superAA->IncreaseMixStrength();
      }
      else if (Inputs->uiMixDecrease->Pressed())
      {
        superAA->DecreaseMixStrength();
      }

      else if (Inputs->uiOverlay->Pressed())
      {
        superAA->ToggleOverlay();
      }
      else if (Inputs->uiReset->Pressed())
      {
        if (!paused)
        {
          Model3->PauseThreads();
          SetAudioEnabled(false);
        }

        // Reset emulator
        Model3->Reset();

#ifdef SUPERMODEL_DEBUGGER
        // If debugger was supplied, reset it too
        if (Debugger != NULL)
          Debugger->Reset();
#endif // SUPERMODEL_DEBUGGER

        if (!paused)
        {
          Model3->ResumeThreads();
          SetAudioEnabled(true);
        }

        puts("Model 3 reset.");
      }
      else if (Inputs->uiPause->Pressed())
      {
        // Toggle emulator paused flag
        paused = !paused;

        if (paused)
        {
          Model3->PauseThreads();
          SetAudioEnabled(false);
          snprintf(titleStr, sizeof(titleStr), "%s (Paused)", baseTitleStr);
          SDL_SetWindowTitle(s_window, titleStr);
        }
        else
        {
          Model3->ResumeThreads();
          SetAudioEnabled(true);
          SDL_SetWindowTitle(s_window, baseTitleStr);
        }

        // Send paused value as output
        if (Outputs != NULL)
          Outputs->SetValue(OutputPause, paused);
      }
      else if (Inputs->uiFullScreen->Pressed())
      {
        // Toggle emulator fullscreen
        s_runtime_config.Get("FullScreen").SetValue(!s_runtime_config["FullScreen"].ValueAs<bool>());

        // Delete renderers and recreate them afterwards since GL context will most likely be lost when switching from/to fullscreen
        delete Render2D;
        Render2D = nullptr;

        // Resize screen
        totalXRes = xRes = s_runtime_config["XResolution"].ValueAs<unsigned>();
        totalYRes = yRes = s_runtime_config["YResolution"].ValueAs<unsigned>();
        bool stretchc = s_runtime_config["Stretch"].ValueAs<bool>();
        bool fullscreenc = s_runtime_config["FullScreen"].ValueAs<bool>();
        if (Result::OKAY != ResizeGLScreen(&xOffset, &yOffset, &xRes, &yRes, &totalXRes, &totalYRes, !stretchc, fullscreenc))
          goto QuitError;

        // Recreate renderers and attach to the emulator
        int videoPort = s_runtime_config["VideoPort"].ValueAs<int>();
        superAA->Init(totalXRes, totalYRes, videoPort);
        Render2D = CreateRender2D(Model3);

        if (Result::OKAY != Render2D->Init(xOffset * aaValue, yOffset * aaValue, xRes * aaValue, yRes * aaValue, totalXRes * aaValue, totalYRes * aaValue, superAA->GetTargetID(), upscaleMode))
          goto QuitError;
        if (Render3D && Result::OKAY != Render3D->Init(xOffset * aaValue, yOffset * aaValue, xRes * aaValue, yRes * aaValue, totalXRes * aaValue, totalYRes * aaValue, superAA->GetTargetID()))
          goto QuitError;

        Model3->AttachRenderers(Render2D, Render3D, superAA);

        Inputs->GetInputSystem()->SetMouseVisibility(!s_runtime_config["FullScreen"].ValueAs<bool>());
      }
      else if (stateKeys && Inputs->uiSaveState->Pressed() && g_netStateSyncOn && !paused)
      {
        // 11/23 main6: in a link, every node saves on the same frame (SimNetBoard.cpp NetState)
        g_netStateReq = 1;
        g_netStateReqSlot = (int)s_saveSlot;
      }
      else if (stateKeys && Inputs->uiSaveState->Pressed())
      {
        if (!paused)
        {
          Model3->PauseThreads();
          SetAudioEnabled(false);
        }

        // Save game state
        SaveState(Model3);

        if (!paused)
        {
          Model3->ResumeThreads();
          SetAudioEnabled(true);
        }
      }
      else if (stateKeys && Inputs->uiChangeSlot->Pressed())
      {
        // Change save slot
        ++s_saveSlot;
        s_saveSlot %= 10; // clamp to [0,9]
        printf("Save slot: %d\n", s_saveSlot);
      }
      else if (currentLoadStatePressed && !lastLoadStatePressed && g_netStateSyncOn && !paused)
      {
        // 11/23 main6: in a link, every node loads on the same frame (SimNetBoard.cpp NetState)
        g_netStateReq = 2;
        g_netStateReqSlot = (int)s_saveSlot;
      }
      else if (currentLoadStatePressed && !lastLoadStatePressed)
      {
        if (!paused)
        {
          Model3->PauseThreads();
          SetAudioEnabled(false);
        }

        // Load game state
        LoadState(Model3);

#ifdef SUPERMODEL_DEBUGGER
        // If debugger was supplied, reset it after loading state
        if (Debugger != NULL)
          Debugger->Reset();
#endif // SUPERMODEL_DEBUGGER

        if (!paused)
        {
          Model3->ResumeThreads();
          SetAudioEnabled(true);
        }
      }
      else if (Inputs->uiMusicVolUp->Pressed())
      {
        // Increase music volume by 10%
        if (Model3->GetGame().mpeg_board != Game::MPEG_BOARD_NONE)
        {
          int vol = (std::min)(200, s_runtime_config["MusicVolume"].ValueAs<int>() + 10);
          s_runtime_config.Get("MusicVolume").SetValue(vol);
          printf("Music volume: %d%%", vol);
          if (200 == vol)
            puts(" (maximum)");
          else
            printf("\n");
        }
        else
          puts("This game does not have an MPEG music board.");
      }
      else if (Inputs->uiMusicVolDown->Pressed())
      {
        // Decrease music volume by 10%
        if (Model3->GetGame().mpeg_board != Game::MPEG_BOARD_NONE)
        {
          int vol = (std::max)(0, s_runtime_config["MusicVolume"].ValueAs<int>() - 10);
          s_runtime_config.Get("MusicVolume").SetValue(vol);
          printf("Music volume: %d%%", vol);
          if (0 == vol)
            puts(" (muted)");
          else
            printf("\n");
        }
        else
          puts("This game does not have an MPEG music board.");
      }
      else if (Inputs->uiSoundVolUp->Pressed() && !(!s_runtime_config["FullScreen"].ValueAs<bool>() && SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_F12]))   // 12/05: F12 = window size (in a window, everywhere since 12/05 evening)
      {
        // Increase sound volume by 10%
        int vol = (std::min)(200, s_runtime_config["SoundVolume"].ValueAs<int>() + 10);
        s_runtime_config.Get("SoundVolume").SetValue(vol);
        printf("Sound volume: %d%%", vol);
        if (200 == vol)
          puts(" (maximum)");
        else
          printf("\n");
      }
      else if (Inputs->uiSoundVolDown->Pressed() && !(!s_runtime_config["FullScreen"].ValueAs<bool>() && SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_F11]))   // 12/05: F11 = window size (in a window, everywhere since 12/05 evening)
      {
        // Decrease sound volume by 10%
        int vol = (std::max)(0, s_runtime_config["SoundVolume"].ValueAs<int>() - 10);
        s_runtime_config.Get("SoundVolume").SetValue(vol);
        printf("Sound volume: %d%%", vol);
        if (0 == vol)
          puts(" (muted)");
        else
          printf("\n");
      }
#ifdef SUPERMODEL_DEBUGGER
      else if (Inputs->uiDumpInpState->Pressed())
      {
        // Dump input states
        Inputs->DumpState(&game);
      }
      else if (Inputs->uiDumpTimings->Pressed())
      {
        dumpTimings = !dumpTimings;
      }
#endif
      else if (Inputs->uiSelectCrosshairs->Pressed() && gameHasLightguns)
      {
        int crosshairs = (s_runtime_config["Crosshairs"].ValueAs<unsigned>() + 1) & 3;
        s_runtime_config.Get("Crosshairs").SetValue(crosshairs);
        switch (crosshairs)
        {
        case 0:
          puts("Crosshairs disabled.");
          break;
        case 3:
          puts("Crosshairs enabled.");
          break;
        case 1:
          puts("Showing Player 1 crosshair only.");
          break;
        case 2:
          puts("Showing Player 2 crosshair only.");
          break;
        }
      }
      else if (Inputs->uiClearNVRAM->Pressed())
      {
        // Clear NVRAM
        Model3->ClearNVRAM();
        puts("NVRAM cleared.");
      }
      else if (Inputs->uiToggleFrLimit->Pressed())
      {
        // Toggle frame limiting
        s_runtime_config.Get("Throttle").SetValue(!s_runtime_config["Throttle"].ValueAs<bool>());
        printf("Frame limiting: %s\n", s_runtime_config["Throttle"].ValueAs<bool>() ? "On" : "Off");
      }
      else if (Inputs->uiScreenshot->Pressed())
      {
        // Make a screenshot
        Screenshot();
      }
#ifdef SUPERMODEL_DEBUGGER
      else if (Debugger != NULL && Inputs->uiEnterDebugger->Pressed())
      {
        // Break execution and enter debugger
        Debugger->ForceBreak(true);
      }
    }
#endif // SUPERMODEL_DEBUGGER
    lastLoadStatePressed = currentLoadStatePressed;

    // Local Alt+D: toggle debug panel
    {
      const Uint8 *ks = SDL_GetKeyboardState(nullptr);
      SDL_Keymod mod  = SDL_GetModState();
      static bool altD_prev = false;
      bool altD_now = ((mod & KMOD_ALT) != 0) && ks[SDL_SCANCODE_D];
      if (altD_now && !altD_prev)
      {
        s_debugPanelVisible = !s_debugPanelVisible;
        printf("[Debug] Panel %s (local Alt+D)\n", s_debugPanelVisible ? "ON" : "OFF");
      }
      altD_prev = altD_now;
      // 11/23: F3 = the latency display; 12/29 (owner): with the frame rate, in every mode
      static bool f3_prev = false;
      bool f3_now = ks[SDL_SCANCODE_F3] != 0;
      if (f3_now && !f3_prev)
        s_netlinkHud = !s_netlinkHud;
      f3_prev = f3_now;
      // 12/05 (owner): the satellite - cursor left / right = the target, up = lock it, down = let go (Model3.cpp)
      if (g_satView.on)
      {
        extern std::atomic<int> g_satKeyStep, g_satKeyLock;
        static bool kl = false, kr = false, ku = false, kd = false;
        const bool l = ks[SDL_SCANCODE_LEFT] != 0, r = ks[SDL_SCANCODE_RIGHT] != 0, u = ks[SDL_SCANCODE_UP] != 0, d = ks[SDL_SCANCODE_DOWN] != 0;
        if (l && !kl) g_satKeyStep--;
        if (r && !kr) g_satKeyStep++;
        if (u && !ku) g_satKeyLock = 1;
        if (d && !kd) g_satKeyLock = 2;
        kl = l; kr = r; ku = u; kd = d;
      }
      // 12/10 (owner): Tab = the names on the tags of our window on / off (the HP bars and the special marks stay)
      static bool tab_prev = false;
      const bool tab_now = ks[SDL_SCANCODE_TAB] != 0;
      if (tab_now && !tab_prev)
      {
        s_tagNamesLocal = !s_tagNamesLocal;
        printf("[NameTags] names %s\n", s_tagNamesLocal ? "on" : "off");
      }
      tab_prev = tab_now;
      // 12/27 (owner): F2 = all the effects on / demo (the left half with them, the right half without) / off
      static bool f2_prev = false;
      const bool f2_now = ks[SDL_SCANCODE_F2] != 0;
      if (f2_now && !f2_prev)
      {
        bool *const kFx[] = { &g_r3dEffects.shadows, &g_r3dEffects.ao, &g_r3dEffects.bloom, &g_r3dEffects.water, &g_r3dEffects.lights, &g_r3dEffects.colour,
                              &g_r3dEffects.wet, &g_r3dEffects.shafts, &g_r3dEffects.haze, &g_r3dEffects.rim, &g_r3dEffects.blur };
        bool all = true;
        for (const bool *fx : kFx) all = all && *fx;            // (some of them, by the ini: all)
        const bool demo = all && !g_r3dEffects.demo, off = all && !demo;
        for (bool *fx : kFx) *fx = !off;
        g_r3dEffects.demo = demo;
        const std::string name = demo ? "比較：左 あり・右 なし / DEMO: LEFT ON, RIGHT OFF" : off ? "効果なし / EFFECTS OFF" : "全部 / ALL EFFECTS";
        ShowModeNotice("F2  " + name);
        printf("[Effects] %s\n", name.c_str());
      }
      f2_prev = f2_now;
      // 12/05 (owner): F4 = the name tags on our window on / off
      static bool f4_prev = false;
      const bool f4_now = ks[SDL_SCANCODE_F4] != 0;
      if (f4_now && !f4_prev)
      {
        s_tagModeLocal = (s_tagModeLocal + 1) % 5;
        static const char *const kTagNotice[5] = { "名札：全員＋ボス＋ザコ / TAGS: EVERYONE + BOSSES + ENEMIES", "名札：自分以外＋ボス＋ザコ / TAGS: ALL BUT YOU + BOSSES + ENEMIES",
                                                   "名札：ボス＋ザコ / TAGS: BOSSES + ENEMIES", "名札：ボスだけ / TAGS: BOSSES", "名札：なし / TAGS OFF" };
        ShowModeNotice(std::string("F4  ") + kTagNotice[s_tagModeLocal]);
        printf("[NameTags] %s\n", kTagModeName[s_tagModeLocal]);
      }
      f4_prev = f4_now;
      // 12/05 (owner): F12 = the next window size, F11 = the one before (see NextNetlinkWindowSize), on a netlink client from
      // the lobby, in a window
      static bool f11_prev = false, f12_prev = false;
      const bool f11_now = ks[SDL_SCANCODE_F11] != 0, f12_now = ks[SDL_SCANCODE_F12] != 0;
      const int sizeStep = f12_now && !f12_prev ? 1 : f11_now && !f11_prev ? -1 : 0;
      int newW = 0, newH = 0;
      if (sizeStep != 0 && !s_runtime_config["FullScreen"].ValueAs<bool>() &&   // 12/05 (owner): local too (was: netlink client / satellite only)
          NextNetlinkWindowSize((int) totalXRes, (int) totalYRes, sizeStep, newW, newH))
      {
        int disp = SDL_GetWindowDisplayIndex(s_window);
        SDL_Rect usable = { 0, 0, newW, newH }, screen = usable;
        if (disp >= 0)
        {
          SDL_GetDisplayUsableBounds(disp, &usable);
          SDL_GetDisplayBounds(disp, &screen);
        }
        // a size that does not fit in the usable area with its title bar and frame (1920x1080 on a 1080p display) goes
        // borderless in the middle of the whole display; the others get the frame back (unless the ini wants none)
        static const bool iniBorderless = s_runtime_config["BorderlessWindow"].ValueAs<bool>();
        SDL_SetWindowBordered(s_window, iniBorderless ? SDL_FALSE : SDL_TRUE);
        int bt = 0, bl = 0, bb = 0, br = 0;
        if (!iniBorderless)
          SDL_GetWindowBordersSize(s_window, &bt, &bl, &bb, &br);
        if (newW + bl + br > usable.w || newH + bt + bb > usable.h)
        {
          SDL_SetWindowBordered(s_window, SDL_FALSE);
          bt = bl = bb = br = 0;
          usable = screen;
        }
        s_runtime_config.Get("XResolution").SetValue(newW);
        s_runtime_config.Get("YResolution").SetValue(newH);
        s_windowSizeStepped = true;
        SDL_SetWindowSize(s_window, newW, newH);
        SDL_SetWindowPosition(s_window, usable.x + (usable.w - (newW + bl + br)) / 2 + bl,   // the frame counts in "the middle"
                              usable.y + (usable.h - (newH + bt + bb)) / 2 + bt);
        delete Render2D;
        Render2D = nullptr;
        totalXRes = xRes = (unsigned) newW;
        totalYRes = yRes = (unsigned) newH;
        if (Result::OKAY != ResizeGLScreen(&xOffset, &yOffset, &xRes, &yRes, &totalXRes, &totalYRes, !s_runtime_config["Stretch"].ValueAs<bool>(), false))
          goto QuitError;
        superAA->Init(totalXRes, totalYRes, s_runtime_config["VideoPort"].ValueAs<int>());
        Render2D = CreateRender2D(Model3);
        if (Result::OKAY != Render2D->Init(xOffset * aaValue, yOffset * aaValue, xRes * aaValue, yRes * aaValue, totalXRes * aaValue, totalYRes * aaValue, superAA->GetTargetID(), upscaleMode))
          goto QuitError;
        if (Render3D && Result::OKAY != Render3D->Init(xOffset * aaValue, yOffset * aaValue, xRes * aaValue, yRes * aaValue, totalXRes * aaValue, totalYRes * aaValue, superAA->GetTargetID()))
          goto QuitError;
        Model3->AttachRenderers(Render2D, Render3D, superAA);
        printf("[Netlink] Window size %dx%d (%s)\n", newW, newH, sizeStep > 0 ? "F12" : "F11");
      }
      f11_prev = f11_now;
      f12_prev = f12_now;
    }

    // Refresh rate (frame limiting)
    // 11/23 netlink phase 2: a client keeps a few frames of the host's data in hand - it runs at the refresh rate
    // while it has NetlinkBuffer or fewer, without waiting while more have piled up (catching up), and blocks in the
    // net board when none has come yet. Throttle in the ini does not matter then. NetlinkBuffer (11/23, owner):
    // 1 by default (2 was 17 ms more); 0 = play each frame as soon as it comes (least delay, the network's jitter
    // shows as judder); 2 for a shaky line.
    bool throttleNow = s_runtime_config["Throttle"].ValueAs<bool>();
    if (NetlinkClientOn())
    {
      // 11/29: a NETLINK client counts the frames in hand by their early input records (the satellite: frames)
      int inHand = NetlinkClientIsWatch() ? SatelliteTapBacklog() : SatelliteTapInputsBacklog();
      throttleNow = inHand <= s_netlinkBuffer && s_netlinkBuffer > 0;
    }
    // Netplay step 2: the same for a seat's client, counted in the host's records not played yet
    if (Netplay::ClientOn())
      throttleNow = Netplay::ClientBacklog() <= s_netlinkBuffer && s_netlinkBuffer > 0;
    if (paused || throttleNow)
    {
      SuperSleepUntil(nextTime);
      // 12/18 (owner: 56 Hz instead of 57.5 with two linked nodes): the next frame is due one frame after this one was
      // due, not after now - a frame that ran late (waiting for the other node) is made up by the next ones. More than a
      // frame behind (or the first frame): start again from now.
      const uint64_t now = SDL_GetPerformanceCounter();
      if (nextTime == 0 || now > nextTime + perfCountPerFrame)
        nextTime = now + perfCountPerFrame;
      else
        nextTime += perfCountPerFrame;
    }

    // Measure frame rate
    uint64_t currentFPSTicks = SDL_GetPerformanceCounter();
    {
      fpsFramesElapsed += 1;
      uint64_t measurementTicks = currentFPSTicks - prevFPSTicks;
      if (measurementTicks >= s_perfCounterFrequency) // update FPS every 1 second (s_perfCounterFrequency is how many perf ticks in one second)
      {
        double fps = double(fpsFramesElapsed) / (double(measurementTicks) / double(s_perfCounterFrequency));
        s_fps = fps;                    // F3
        if (s_runtime_config["ShowFrameRate"].ValueAs<bool>())
        {
          snprintf(titleStr, sizeof(titleStr), "%s - %1.3f FPS%s", baseTitleStr, fps, paused ? " (Paused)" : "");
          SDL_SetWindowTitle(s_window, titleStr);
        }
        prevFPSTicks = currentFPSTicks; // reset tick count
        fpsFramesElapsed = 0;           // reset frame count
      }
    }

    if (dumpTimings && !paused)
    {
      if (CModel3 *M = dynamic_cast<CModel3 *>(Model3))
        M->DumpTimings();
      else if (CPro1000 *P = dynamic_cast<CPro1000 *>(Model3))
        P->DumpTimings();
    }
  }

#ifdef SUPERMODEL_WIN32
  // Prioritize cleaning up network, Firebase and UPnP first before stopping threads/saving NVRAM
  s_remoteSlotMgr.Shutdown();
#endif

  // Make sure all threads are paused before shutting down
  Model3->PauseThreads();

#ifdef SUPERMODEL_DEBUGGER
  // If debugger was supplied, detach it from system and restore old logger
  if (Debugger != NULL)
  {
    Debugger->Detach();
    SetLogger(oldLogger);
  }
#endif // SUPERMODEL_DEBUGGER

  // Netplay step 2: leave the host / drop the clients. A client's machine holds the host's NVRAM (it came with
  // the state): it is not written over our own.
  {
    const Netplay::Stats st = Netplay::ClientStats();
    if (s_netplayClient)
      printf("[Netplay] Client: %u frames, hash checks %d equal / %d different, %d states loaded again\n", st.frame, st.checksOk, st.checksBad, st.resyncs);
  }
  Netplay::ClientStop();
  Netplay::HostStop();
  NetplayStopRooms();

  // Save NVRAM
  if (!s_netplayClient)
    SaveNVRAM(Model3);

  // Stop the streaming session before the encoder (superAA) and the audio sender go away
  s_session.Stop();

  // Close audio
  CloseAudio();

  // Shut down ImGui
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  if (ImGui::GetCurrentContext())
    ImGui::DestroyContext();

  // Shut down renderers
  delete Render2D;
  delete Render3D;
  delete superAA;

  // 11/23: a netlink game from the lobby goes back to the lobby at the end of main (with why) - not here
  if (s_runtime_config["HideCMD"].ValueAs<bool>() && !s_netlinkFromLobby)
  {

    {
      printf("[RELAUNCH] Game quit detected, relaunching...\n");
#ifdef _WIN32
      // 11/23: let go of "one client per PC" first, or the new process finds it still held and refuses to start
      if (s_clientMutex)
      {
        CloseHandle(s_clientMutex);
        s_clientMutex = nullptr;
      }
#endif

      char *argv[] = {
          (char *)"supermodel3",
          (char *)"--aaaaa", // ← e.g. Launcher startup flag
          nullptr};

      RelaunchHidden(2, argv);
    };
  }
  return 0;

  // Quit with an error
QuitError:
  s_session.Stop();
  delete Render2D;
  delete Render3D;
  delete superAA;

  return 1;
}

/******************************************************************************
 Entry Point and Command Line Processing
******************************************************************************/

// Configuration file is generated whenever it is not present. We no longer
// distribute it with Supermodel to make it easier to upgrade Supermodel from
// .zip archives without accidentally overwriting the configuration.
static void WriteDefaultConfigurationFileIfNotPresent()
{
  // Test whether file exists by opening it
  FILE *fp = fopen(s_configFilePath.c_str(), "r");
  if (fp)
  {
    fclose(fp);
    return;
  }

  // Write config
  fp = fopen(s_configFilePath.c_str(), "w");
  if (!fp)
  {
    ErrorLog("Unable to write default configuration file to %s", s_configFilePath.c_str());
    return;
  }
  fputs(s_defaultConfigFileContents, fp);
  fclose(fp);
  InfoLog("Wrote default configuration file to %s", s_configFilePath.c_str());
}

// The settings that only this version has. A Supermodel.ini written by something else (the launcher, the original
// Supermodel) does not have them, so the user could not see them there. The values are the ones used without the line.
struct OwnSetting { const char *key; const char *value; const char *comment; };
static const OwnSetting s_ownSettings[] =
{
  { "Title", "\"Supermodel - PonMi\"", "Window title" },
  { "HideCMD", "false", nullptr },
  { "Dir", "\"C:/Roms\"", "ROM folder of the launcher and the GUI" },
  { "true-ar", "false", nullptr },
  { "Overlay", "false", "Screen effects" },
  { "DefaultScanline", "false", nullptr },
  { "ScanlineStrength", "1", nullptr },
  { "BarrelStrength", "0", nullptr },
  { "FrameInterpolation120", "false", nullptr },
  { "Streaming", "false", "Online slots" },
  { "LinkPlay", "1", nullptr },
  { "ServerName", "\"\"", nullptr },
  { "Codec", nullptr, nullptr },   // the value of Decoder / Decorder, see below
  { "VideoEncoder", "AUTO", nullptr },
  { "XInputPort", "55000", nullptr },
  { "HandshakePort", "55001", nullptr },
  { "VideoPort", "55002", nullptr },
  { "AudioPort", "55003", nullptr },
  { "NetlinkHud", "false", "NETLINK: frame rate and latency display at the start (F3), frames kept in hand (0-2)" },
  { "NetlinkBuffer", "1", nullptr },
  { "PlayerName", "\"\"", "Name tags" },
  { "NameTags", "false", nullptr },
  { "NameTagSelf", "true", nullptr },
  { "Shadows", "false", "Shadows cast by the sun, darkened corners, glowing lights, reflections in water (F2), and how strong they are in percent" },
  { "ShadowStrength", "50", nullptr },
  { "AmbientOcclusion", "false", nullptr },
  { "AmbientOcclusionStrength", "80", nullptr },
  { "Bloom", "false", nullptr },
  { "BloomStrength", "60", nullptr },
  { "EffectLights", "false", nullptr },
  { "EffectLightStrength", "60", nullptr },
  { "ColourGrading", "false", nullptr },
  { "ColourGradingStrength", "60", nullptr },
  { "WetFloor", "false", nullptr },
  { "WetFloorStrength", "50", nullptr },
  { "LightShafts", "false", nullptr },
  { "LightShaftsStrength", "50", nullptr },
  { "HeatHaze", "false", nullptr },
  { "HeatHazeStrength", "50", nullptr },
  { "RimLight", "false", nullptr },
  { "RimLightStrength", "50", nullptr },
  { "DistanceBlur", "false", nullptr },
  { "DistanceBlurStrength", "50", nullptr },
  { "WaterReflection", "false", nullptr },
  { "WaterReflectionStrength", "70", nullptr },
  { "Spikeout8Link", "false", "Spikeout Final Edition" },
  { "Spikeout8Players", "false", nullptr },
  { "CostumeSwap", "true", nullptr },
  { "HudColors", "true", nullptr },
  { "GreatTyphoon", "true", nullptr },
  { "LifeUpGreen", "true", nullptr },
  { "PosterSwap", "true", nullptr },
  { "SBChars", "true", nullptr },
  { "SoloLink", "0", "One-cabinet link: 2-8 = P1 is you, P2-P8 are bots that join by themselves (0 = off)" },
  { "SoloContinue", "true", "A beaten bot continues (1) or leaves the game (0)" },
  { "SoloChar2", "\"\"", "spike white linda tenshin gorn alberto hikaru fengli rudolf raphael kitty shenlong champ tsuka bullet clay junior akemi, empty = random" },
  { "SoloChar3", "\"\"", nullptr },
  { "SoloChar4", "\"\"", nullptr },
  { "SoloChar5", "\"\"", nullptr },
  { "SoloChar6", "\"\"", nullptr },
  { "SoloChar7", "\"\"", nullptr },
  { "SoloChar8", "\"\"", nullptr },
};

// Adds the settings above that the [ Global ] section does not have, at the end of that section. All other lines stay
// as they are, and nothing is written when no setting is missing.
static void AddOwnSettingsToConfigurationFile()
{
  std::string text;
  {
    std::ifstream in(s_configFilePath, std::ios::binary);
    if (!in)
      return;
    text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  const std::string nl = text.find("\r\n") != std::string::npos ? "\r\n" : text.find('\n') != std::string::npos ? "\n" : "\r\n";
  auto trim = [](const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
  };

  std::map<std::string, std::string> have;
  bool inGlobal = false, found = false;
  size_t insertAt = 0;   // after the last line of [ Global ] that is not blank
  for (size_t pos = 0; pos < text.size(); )
  {
    size_t end = text.find('\n', pos);
    end = end == std::string::npos ? text.size() : end + 1;
    std::string line = text.substr(pos, end - pos);
    line = trim(line.substr(0, line.find(';')));
    if (line.size() >= 2 && line.front() == '[' && line.back() == ']')
    {
      inGlobal = trim(line.substr(1, line.size() - 2)) == "Global";
      found = found || inGlobal;
    }
    else if (inGlobal)
    {
      const size_t eq = line.find('=');
      if (eq != std::string::npos)
        have[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    if (inGlobal && !line.empty())
      insertAt = end;
    pos = end;
  }

  std::string add;
  for (const OwnSetting &s : s_ownSettings)
  {
    if (have.count(s.key))
      continue;
    std::string value = s.value ? s.value : "H265";
    if (!s.value)   // Codec wins over the older names: keep what the file says
      for (const char *older : { "Decorder", "Decoder" })
        if (have.count(older) && !have[older].empty())
          value = have[older];
    if (s.comment)
      add += nl + "; " + s.comment + nl;
    add += std::string(s.key) + " = " + value + nl;
  }
  if (add.empty())
    return;
  add = nl + "; PonMi" + nl + add;
  if (!found)
  {
    add = nl + "[ Global ]" + nl + add;
    insertAt = text.size();
  }
  if (insertAt > 0 && text[insertAt - 1] != '\n')
    add = nl + add;
  text.insert(insertAt, add);

  // A new file that takes the place of the old one: a stop in the middle cannot leave half an ini
  const std::string temp = s_configFilePath + ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(text.data(), std::streamsize(text.size()));
    out.close();
    if (!out)
    {
      std::remove(temp.c_str());
      return;
    }
  }
  std::error_code ec;
  std::filesystem::rename(temp, s_configFilePath, ec);
  if (ec)
    std::remove(temp.c_str());
}

// Create and configure inputs
static Result ConfigureInputs(CInputs *Inputs, Util::Config::Node *fileConfig, Util::Config::Node *runtimeConfig, const Game &game, bool configure)
{
  static constexpr char configFileComment[] = {
      ";\n"
      "; Supermodel Configuration File\n"
      ";\n"};

  Inputs->LoadFromConfig(*runtimeConfig);

  // If the user wants to configure the inputs, do that now
  if (configure)
  {
    std::string title("Supermodel - ");
    if (game.name.empty())
      title.append("Configuring Default Inputs...");
    else
      title.append(Util::Format() << "Configuring Inputs for: " << game.title);
    SDL_SetWindowTitle(s_window, title.c_str());

    // Extract the relevant INI section (which will be the global section if no
    // game was specified, otherwise the game's node) in the file config, which
    // will be written back to disk
    Util::Config::Node *fileConfigRoot = game.name.empty() ? fileConfig : fileConfig->TryGet(game.name);
    if (fileConfigRoot == nullptr)
    {
      fileConfigRoot = &fileConfig->Add(game.name);
    }

    // Configure the inputs
    if (Inputs->ConfigureInputs(game, xOffset, yOffset, xRes, yRes))
    {
      // Write input configuration and input system settings to config file
      Inputs->StoreToConfig(fileConfigRoot);
      Util::Config::WriteINIFile(s_configFilePath, *fileConfig, configFileComment);

      // Also save to runtime configuration in case we proceed and play
      Inputs->StoreToConfig(runtimeConfig);
    }
    else
      puts("Configuration aborted...");
    puts("");
  }

  return Result::OKAY;
}

// Print game list
static void PrintGameList(const std::string &xml_file, const std::map<std::string, Game> &games)
{
  puts("");
  if (games.empty())
  {
    puts("No games defined.");
    return;
  }
  printf("Games defined in %s:\n", xml_file.c_str());
  puts("");
  puts("    ROM Set         Title");
  puts("    -------         -----");
  for (auto &v : games)
  {
    const Game &game = v.second;
    printf("    %s", game.name.c_str());
    for (size_t i = game.name.length(); i < 10; i++) // pad for alignment
      printf(" ");
    if (!game.version.empty())
      printf("       %s (%s)\n", game.title.c_str(), game.version.c_str());
    else
      printf("       %s\n", game.title.c_str());
  }
}

// Print the patch sets of all games, or of one game if game_name is not empty
static bool PrintPatchSets(const std::string &xml_file, const std::string &overlay_dir, const std::map<std::string, Game> &games, const std::string &game_name)
{
  puts("");
  std::vector<const Game *> listed;
  if (!game_name.empty())
  {
    auto it = games.find(game_name);
    if (it == games.end())
    {
      ErrorLog("Cannot list patch sets: '%s' is not defined in %s.", game_name.c_str(), xml_file.c_str());
      return true;
    }
    if (it->second.patch_sets.empty())
    {
      printf("'%s' has no patch sets.\n", game_name.c_str());
      return false;
    }
    listed.push_back(&it->second);
  }
  else
  {
    for (auto &v: games)
    {
      if (!v.second.patch_sets.empty())
        listed.push_back(&v.second);
    }
    if (listed.empty())
    {
      printf("No patch sets defined in %s or the overlays in %s.\n", xml_file.c_str(), overlay_dir.c_str());
      return false;
    }
  }

  size_t name_width = 0;
  for (const Game *game: listed)
  {
    for (auto &patch_set: game->patch_sets)
      name_width = (std::max)(name_width, patch_set.name.length());
  }

  printf("Patch sets defined in %s and the overlays in %s:\n", xml_file.c_str(), overlay_dir.c_str());
  for (const Game *game: listed)
  {
    puts("");
    printf("    %s (%s)\n", game->name.c_str(), game->title.c_str());
    for (auto &patch_set: game->patch_sets)
      printf("      %-*s  %-3s  %s\n", int(name_width), patch_set.name.c_str(), patch_set.default_on ? "on" : "off", patch_set.description.c_str());
  }
  return false;
}

static void LogConfig(const Util::Config::Node &config)
{
  InfoLog("Runtime configuration:");
  for (auto &child : config)
  {
    if (child.Empty())
      InfoLog("  %s=<empty>", child.Key().c_str());
    else
      InfoLog("  %s=%s", child.Key().c_str(), child.ValueAs<std::string>().c_str());
  }
  InfoLog("");
}

Util::Config::Node DefaultConfig()
{
  Util::Config::Node config("Global");

  config.Set("GameXMLFile", s_gameXMLFilePath);
  config.Set("GameXMLOverlayDirectory", s_gameXMLOverlayPath);
  config.Set("InitStateFile", "");
  config.Set("HideCMD", false, "");
  config.Set<std::string>("Dir", "", "C:/Roms", "", "");
  // Changes to the game's default patch sets. The GUI shows it with its own
  // controls, because the patch sets depend on the game: no tab has this group.
  config.Set<std::string>("Patches", "", "Patches", "", "");
  // CModel3
  config.Set<std::string>("Title", "Supermodel - PonMi", "Video", "", "");
  config.Set("true-ar", false, "Video");
  config.Set("PowerPCFrequency", 0u, "Core", 0u, 200u);
  config.Set("MultiThreaded", true, "Core");
  config.Set("GPUMultiThreaded", true, "Core");
  config.Set("IdleSkip", true, "Core");
  // CModel1, CModel2: the video board's geometrizer simulated (high level,
  // fast), else its DSP programs run (low level, more accurate). Model 2:
  // only 2B has the low level one (2A/2C are always simulated)
  config.Set("HighLevelGeometrizer", true, "Core");
  // CModel1, CModel2: how translucent polygons (Model 1 moire, Model 2
  // checkerboard) are drawn: every other pixel (1x1), every other pixel of
  // the native grid (scaled with the resolution), or blended 50%
  config.Set("Transparency", 0, "Video", 0, 0, { 0,1,2 });
  config.Set<std::string>("ROMDirectory", FileSystemPath::GetPath(FileSystemPath::ROMs), "Core", "", ""); // where the GUI looks for <romset>.zip
  // 2D and 3D graphics engines
  config.Set("MultiTexture", false, "Legacy3D");
  config.Set<std::string>("VertexShader", "", "Legacy3D", "", "");
  config.Set<std::string>("FragmentShader", "", "Legacy3D", "", "");

  // CSoundBoard
  config.Set("EmulateSound", true, "Sound");
  config.Set("Balance", 0.0f, "Sound", -100.f, 100.f);
  config.Set("BalanceLeftRight", 0.0f, "Sound", -100.f, 100.f);
  config.Set("BalanceFrontRear", 0.0f, "Sound", -100.f, 100.f);
  config.Set("NbSoundChannels", 4, "Sound", 0, 0, {1, 2, 4});
  config.Set("SoundFreq", 57.6f, "Sound", 0.0f, 0.0f, {57.524160f, 60.f}); // 60.0f? 57.524160f?
  // CDSB

  config.Set("EmulateDSB", true, "Sound");
  config.Set("SoundVolume", 100, "Sound", 0, 200);
  config.Set("MusicVolume", 100, "Sound", 0, 200);
  // Other sound options
  config.Set("LegacySoundDSP", false, "Sound"); // New config option for games that do not play correctly with MAME's SCSP sound core.
  // CDriveBoard
  config.Set("ForceFeedback", false, "ForceFeedback");

  // Platform-specific/UI
  config.Set("New3DEngine", true, "Video");
  config.Set("QuadRendering", false, "Video");
  config.Set("SoftwareRendering", false);  // for debugging: not in the GUI, no command-line option
  config.Set("XResolution", 496, "Video");
  config.Set("YResolution", 384, "Video");
  config.SetEmpty("WindowXPosition");
  config.SetEmpty("WindowYPosition");
  config.Set("FullScreen", false, "Video");
  config.Set("BorderlessWindow", false, "Video");
  config.Set("Supersampling", 1, "Video", 1, 8);
  config.Set("CRTcolors", int(0), "Video", 0, 0, {0, 1, 2, 3, 4, 5}); // these might be more user friendly as strings
  config.Set("UpscaleMode", 2, "Video", 0, 0, {0, 1, 2, 3});          // to do make strings
  config.Set("WideScreen", false, "Video");
  config.Set("Stretch", false, "Video");
  config.Set("WideBackground", false, "Video");
  config.Set("VSync", true, "Video");
  config.Set("Throttle", true, "Video");
  config.Set("RefreshRate", RefreshRate::DEFAULT_HZ, "Video", 0.0f, 0.0f, {RefreshRate::NATIVE, 57.52416f, 60.f});
  config.Set("ShowFrameRate", false, "Video");
  config.Set("Crosshairs", int(0), "Video", 0, 0, {0, 1, 2, 3});
  config.Set<std::string>("CrosshairStyle", "vector", "Video", "", "", {"bmp", "vector"});
  config.Set("NoWhiteFlash", false, "Video");
  // Screen effects: off when the ini file does not have them (without a default the start stopped here)
  config.Set("Overlay", false, "Video");
  config.Set("DefaultScanline", false, "Video");
  config.Set("ScanlineStrength", 1, "Video");
  config.Set("BarrelStrength", 0, "Video");
  config.Set("FlipStereo", false, "Sound");
#ifdef SUPERMODEL_WIN32
  config.Set<std::string>("InputSystem", "dinput", "Core", "", "", {"sdl", "sdlgamepad", "dinput", "xinput", "rawinput", "none"});
  // DirectInput ForceFeedback
  config.Set("DirectInputConstForceLeftMax", 100, "ForceFeedback", 0, 100);
  config.Set("DirectInputConstForceRightMax", 100, "ForceFeedback", 0, 100);
  config.Set("DirectInputSelfCenterMax", 100, "ForceFeedback", 0, 100);
  config.Set("DirectInputFrictionMax", 100, "ForceFeedback", 0, 100);
  config.Set("DirectInputVibrateMax", 100, "ForceFeedback", 0, 100);
  // XInput ForceFeedback
  config.Set("XInputConstForceThreshold", 30, "ForceFeedback", 0, 100);
  config.Set("XInputConstForceMax", 100, "ForceFeedback", 0, 100);
  config.Set("XInputVibrateMax", 100, "ForceFeedback", 0, 100);
  config.Set("XInputStereoVibration", true, "ForceFeedback");
  // SDL ForceFeedback
  config.Set("SDLConstForceMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLSelfCenterMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLFrictionMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLVibrateMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLConstForceThreshold", 30, "ForceFeedback", 0, 100);

#else
  config.Set<std::string>("InputSystem", "sdl", "Core", "", "", {"sdl", "sdlgamepad"});
  // SDL ForceFeedback
  config.Set("SDLConstForceMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLSelfCenterMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLFrictionMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLVibrateMax", 100, "ForceFeedback", 0, 100);
  config.Set("SDLConstForceThreshold", 30, "ForceFeedback", 0, 100);
#endif
  // Network. PortIn is the port of the network server (links between machines
  // and PRO-1000 SCSI TCP bridge). PortOut and AddressOut give the next
  // machine of the link.
  config.Set("Network", false, "Network");
  config.Set("SimulateNet", true, "Network");
  config["SimulateNet"].GetValue()->GetValueRange()->SetNote("Model 3 only");
  config.Set("PortIn", unsigned(NetProtocol::DEFAULT_PORT), "Network");
  config.Set("PortOut", unsigned(1971), "Network");
  config.Set<std::string>("AddressOut", "127.0.0.1", "Network", "", "");
  // Linked machines wait for each other at each frame. Model 3's net board
  // always waits.
  config.Set("NetFrameSync", true, "Network");
  config["NetFrameSync"].GetValue()->GetValueRange()->SetNote("Model 1, Model 2, System 32 and System 22 only");
  config.Set("Streaming", false, "Network");
  config.Set<std::string>("Decoder", "H265", "Network", "", "");
  config.Set<std::string>("Decorder", "H265", "Network", "", "");
  config.Set("HandshakePort", 5001, "Network");
  config.Set("VideoPort", 5002, "Network");
  config.Set("AudioPort", 5003, "Network");
  config.Set("XInputPort", 55000, "Network");
  config.Set("Spikeout8Link", false, "Network");
  config.Set("Spikeout8Players", false, "Network");
  config.Set<std::string>("TestInputScript", "", "Misc", "", "");
  config.Set("TraceEnemyCreate", false, "Misc");
  config.Set<std::string>("WatchWrite", "", "Misc", "", "");
  config.Set<std::string>("TraceCall", "", "Misc", "", "");
  config.Set("TaskArrayLog", false, "Misc");
  config.Set("StateTrace", false, "Misc");
  config.Set<std::string>("ScreenshotFrames", "", "Misc", "", "");

#ifdef SUPERMODEL_WIN32
  config.Set<std::string>("Outputs", "none", "Misc", "", "", {"none", "win", "net"});
#else
  config.Set<std::string>("Outputs", "none", "Misc", "", "", {"none", "net"});
#endif
  config.Set<bool>("OutputsWithLF", false, "Misc");
  config.Set<unsigned int>("OutputsTCPPort", 8000, "Misc", 1024, 65535);
  config.Set<unsigned int>("OutputsUDPBroadcastPort", 8001, "Misc", 1024, 65535);

  config.Set("DumpMemory", false, "Misc");
  config.Set("DumpTextures", false, "Misc");

  //
  // Input sensitivity
  //
  config.Set<float>("InputDigitalSensitivity", DEFAULT_DIGITAL_SENSITIVITY, "Sensitivity", 1, 100);
  config.Set<float>("InputDigitalDecaySpeed", DEFAULT_DIGITAL_DECAYSPEED, "Sensitivity", 1, 200);
  config.Set<float>("InputKeySensitivity", DEFAULT_DIGITAL_SENSITIVITY, "Sensitivity", 1, 100);
  config.Set<float>("InputKeyDecaySpeed", DEFAULT_DIGITAL_DECAYSPEED, "Sensitivity", 1, 200);
  config.Set<float>("InputLeverSpeed", DEFAULT_LEVER_SPEED, "Sensitivity", 0.1f, 100);

  config.Set<unsigned>("InputMouseXDeadZone", DEFAULT_MSE_DEADZONE, "Sensitivity", 0, 99);
  config.Set<unsigned>("InputMouseYDeadZone", DEFAULT_MSE_DEADZONE, "Sensitivity", 0, 99);
  config.Set<unsigned>("InputMouseZDeadZone", DEFAULT_MSE_DEADZONE, "Sensitivity", 0, 99);

  // Joystick axes, for all joysticks (InputJoy<n>... settings for an individual joystick override these)
  static const char* joyAxisIds[] = { "X", "Y", "Z", "RX", "RY", "RZ", "S1", "S2" };
  for (const char* axis : joyAxisIds)
    config.Set<unsigned>(std::string("InputJoy") + axis + "DeadZone", DEFAULT_JOY_DEADZONE, "Sensitivity", 0, 99);
  for (const char* axis : joyAxisIds)
    config.Set<unsigned>(std::string("InputJoy") + axis + "Saturation", DEFAULT_JOY_SATURATION, "Sensitivity", 1, 200);

  //
  // controls
  //

  // Common
  config.Set<std::string>("InputUIPause", "KEY_ALT+KEY_P", "Input", "", "");
  config.Set<std::string>("InputUISaveState", "KEY_F5", "Input", "", "");
  config.Set<std::string>("InputUIChangeSlot", "KEY_F6", "Input", "", "");
  config.Set<std::string>("InputUILoadState", "KEY_F7", "Input", "", "");
  config.Set<std::string>("InputStart1", "KEY_1,JOY1_BUTTON9", "Input", "", "");
  config.Set<std::string>("InputStart2", "KEY_2,JOY2_BUTTON9", "Input", "", "");
  config.Set<std::string>("InputCoin1", "KEY_3,JOY1_BUTTON10", "Input", "", "");
  config.Set<std::string>("InputCoin2", "KEY_4,JOY2_BUTTON10", "Input", "", "");
  config.Set<std::string>("InputServiceA", "KEY_5", "Input", "", "");
  config.Set<std::string>("InputServiceB", "KEY_7", "Input", "", "");
  config.Set<std::string>("InputTestA", "KEY_6", "Input", "", "");
  config.Set<std::string>("InputTestB", "KEY_8", "Input", "", "");

  // 4-way digital joysticks
  config.Set<std::string>("InputJoyUp", "KEY_UP,JOY1_UP", "Input", "", "");
  config.Set<std::string>("InputJoyDown", "KEY_DOWN,JOY1_DOWN", "Input", "", "");
  config.Set<std::string>("InputJoyLeft", "KEY_LEFT,JOY1_LEFT", "Input", "", "");
  config.Set<std::string>("InputJoyRight", "KEY_RIGHT,JOY1_RIGHT", "Input", "", "");
  config.Set<std::string>("InputJoyUp2", "JOY2_UP", "Input", "", "");
  config.Set<std::string>("InputJoyDown2", "JOY2_DOWN", "Input", "", "");
  config.Set<std::string>("InputJoyLeft2", "JOY2_LEFT", "Input", "", "");
  config.Set<std::string>("InputJoyRight2", "JOY2_RIGHT", "Input", "", "");

  // Fighting game buttons
  config.Set<std::string>("InputPunch", "KEY_A,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputKick", "KEY_S,JOY1_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputGuard", "KEY_D,JOY1_BUTTON3", "Input", "", "");
  config.Set<std::string>("InputEscape", "KEY_F,JOY1_BUTTON4", "Input", "", "");
  config.Set<std::string>("InputPunch2", "JOY2_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputKick2", "JOY2_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputGuard2", "JOY2_BUTTON3", "Input", "", "");
  config.Set<std::string>("InputEscape2", "JOY2_BUTTON4", "Input", "", "");

  // Spikeout buttons
  config.Set<std::string>("InputShift", "KEY_A,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputBeat", "KEY_S,JOY1_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputCharge", "KEY_D,JOY1_BUTTON3", "Input", "", "");
  config.Set<std::string>("InputJump", "KEY_F,JOY1_BUTTON4", "Input", "", "");

  // Virtua Striker buttons
  config.Set<std::string>("InputShortPass", "KEY_A,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputLongPass", "KEY_S,JOY1_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputShoot", "KEY_D,JOY1_BUTTON3", "Input", "", "");
  config.Set<std::string>("InputShortPass2", "JOY2_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputLongPass2", "JOY2_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputShoot2", "JOY2_BUTTON3", "Input", "", "");

  // Steering wheel
  config.Set<std::string>("InputSteeringLeft", "KEY_LEFT", "Input", "", "");
  config.Set<std::string>("InputSteeringRight", "KEY_RIGHT", "Input", "", "");
  config.Set<std::string>("InputSteering", "JOY1_XAXIS", "Input", "", "");

  // Pedals
  config.Set<std::string>("InputAccelerator", "KEY_UP,JOY1_UP", "Input", "", "");
  config.Set<std::string>("InputBrake", "KEY_DOWN,JOY1_DOWN", "Input", "", "");

  // Up/down shifter manual transmission (all racers)
  config.Set<std::string>("InputGearShiftUp", "KEY_Y", "Input", "", "");
  config.Set<std::string>("InputGearShiftDown", "KEY_H", "Input", "", "");

  // 4-Speed manual transmission (Daytona 2, Sega Rally 2, Scud Race)
  config.Set<std::string>("InputGearShift1", "KEY_Q,JOY1_BUTTON5", "Input", "", "");
  config.Set<std::string>("InputGearShift2", "KEY_W,JOY1_BUTTON6", "Input", "", "");
  config.Set<std::string>("InputGearShift3", "KEY_E,JOY1_BUTTON7", "Input", "", "");
  config.Set<std::string>("InputGearShift4", "KEY_R,JOY1_BUTTON8", "Input", "", "");
  config.Set<std::string>("InputGearShiftN", "KEY_T", "Input", "", "");

  // VR4 view change buttons (Daytona 2, Le Mans 24, Scud Race)
  config.Set<std::string>("InputVR1", "KEY_A,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputVR2", "KEY_S,JOY1_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputVR3", "KEY_D,JOY1_BUTTON3", "Input", "", "");
  config.Set<std::string>("InputVR4", "KEY_F,JOY1_BUTTON4", "Input", "", "");

  // Single view change button (Dirt Devils, ECA, Harley-Davidson, Sega Rally 2)
  config.Set<std::string>("InputViewChange", "KEY_A,JOY1_BUTTON1", "Input", "", "");

  // Handbrake (Sega Rally 2)
  config.Set<std::string>("InputHandBrake", "KEY_S,JOY1_BUTTON2", "Input", "", "");

  // Harley-Davidson controls
  config.Set<std::string>("InputRearBrake", "KEY_S,JOY1_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputMusicSelect", "KEY_D,JOY1_BUTTON3", "Input", "", "");

  // Virtual On macros
  config.Set<std::string>("InputTwinJoyTurnLeft", "KEY_Q,JOY1_RXAXIS_NEG", "Input", "", "");
  config.Set<std::string>("InputTwinJoyTurnRight", "KEY_W,JOY1_RXAXIS_POS", "Input", "", "");
  config.Set<std::string>("InputTwinJoyForward", "KEY_UP,JOY1_YAXIS_NEG", "Input", "", "");
  config.Set<std::string>("InputTwinJoyReverse", "KEY_DOWN,JOY1_YAXIS_POS", "Input", "", "");
  config.Set<std::string>("InputTwinJoyStrafeLeft", "KEY_LEFT,JOY1_XAXIS_NEG", "Input", "", "");
  config.Set<std::string>("InputTwinJoyStrafeRight", "KEY_RIGHT,JOY1_XAXIS_POS", "Input", "", "");
  config.Set<std::string>("InputTwinJoyJump", "KEY_E,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputTwinJoyCrouch", "KEY_R,JOY1_BUTTON2", "Input", "", "");

  // Virtual On individual joystick mapping
  config.Set<std::string>("InputTwinJoyLeft1", "NONE", "Input", "", "");
  config.Set<std::string>("InputTwinJoyLeft2", "NONE", "Input", "", "");
  config.Set<std::string>("InputTwinJoyRight1", "NONE", "Input", "", "");
  config.Set<std::string>("InputTwinJoyRight2", "NONE", "Input", "", "");
  config.Set<std::string>("InputTwinJoyUp1", "NONE", "Input", "", "");
  config.Set<std::string>("InputTwinJoyUp2", "NONE", "Input", "", "");
  config.Set<std::string>("InputTwinJoyDown1", "NONE", "Input", "", "");
  config.Set<std::string>("InputTwinJoyDown2", "NONE", "Input", "", "");

  // Virtual On buttons
  config.Set<std::string>("InputTwinJoyShot1", "KEY_A,JOY1_BUTTON5", "Input", "", "");
  config.Set<std::string>("InputTwinJoyShot2", "KEY_S,JOY1_BUTTON6", "Input", "", "");
  config.Set<std::string>("InputTwinJoyTurbo1", "KEY_Z,JOY1_BUTTON7", "Input", "", "");
  config.Set<std::string>("InputTwinJoyTurbo2", "KEY_X,JOY1_BUTTON8", "Input", "", "");

  // Analog joystick (Star Wars Trilogy)
  config.Set<std::string>("InputAnalogJoyLeft", "KEY_LEFT", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyRight", "KEY_RIGHT", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyUp", "KEY_UP", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyDown", "KEY_DOWN", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyX", "JOY_XAXIS,MOUSE_XAXIS", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyY", "JOY_YAXIS,MOUSE_YAXIS", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyTrigger", "KEY_A,JOY_BUTTON1,MOUSE_LEFT_BUTTON", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyEvent", "KEY_S,JOY_BUTTON2,MOUSE_RIGHT_BUTTON", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyTrigger2", "KEY_D,JOY_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputAnalogJoyEvent2", "NONE", "Input", "", "");

  // Light guns (Lost World)
  config.Set<std::string>("InputGunLeft", "KEY_LEFT", "Input", "", "");
  config.Set<std::string>("InputGunRight", "KEY_RIGHT", "Input", "", "");
  config.Set<std::string>("InputGunUp", "KEY_UP", "Input", "", "");
  config.Set<std::string>("InputGunDown", "KEY_DOWN", "Input", "", "");
  config.Set<std::string>("InputGunX", "MOUSE_XAXIS,JOY1_XAXIS", "Input", "", "");
  config.Set<std::string>("InputGunY", "MOUSE_YAXIS,JOY1_YAXIS", "Input", "", "");
  config.Set<std::string>("InputTrigger", "KEY_A,JOY1_BUTTON1,MOUSE_LEFT_BUTTON", "Input", "", "");
  config.Set<std::string>("InputOffscreen", "KEY_S,JOY1_BUTTON2,MOUSE_RIGHT_BUTTON", "Input", "", "");
  config.Set<std::string>("InputAutoTrigger", "0", "Input", "", "");
  config.Set<std::string>("InputGunLeft2", "NONE", "Input", "", "");
  config.Set<std::string>("InputGunRight2", "NONE", "Input", "", "");
  config.Set<std::string>("InputGunUp2", "NONE", "Input", "", "");
  config.Set<std::string>("InputGunDown2", "NONE", "Input", "", "");
  config.Set<std::string>("InputGunX2", "JOY2_XAXIS", "Input", "", "");
  config.Set<std::string>("InputGunY2", "JOY2_YAXIS", "Input", "", "");
  config.Set<std::string>("InputTrigger2", "JOY2_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputOffscreen2", "JOY2_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputAutoTrigger2", "0", "Input", "", "");

  // Analog guns (Ocean Hunter, LA Machineguns)
  config.Set<std::string>("InputAnalogGunLeft", "KEY_LEFT", "Input", "", "");
  config.Set<std::string>("InputAnalogGunRight", "KEY_RIGHT", "Input", "", "");
  config.Set<std::string>("InputAnalogGunUp", "KEY_UP", "Input", "", "");
  config.Set<std::string>("InputAnalogGunDown", "KEY_DOWN", "Input", "", "");
  config.Set<std::string>("InputAnalogGunX", "MOUSE_XAXIS,JOY1_XAXIS", "Input", "", "");
  config.Set<std::string>("InputAnalogGunY", "MOUSE_YAXIS,JOY1_YAXIS", "Input", "", "");
  config.Set<std::string>("InputAnalogTriggerLeft", "KEY_A,JOY1_BUTTON1,MOUSE_LEFT_BUTTON", "Input", "", "");
  config.Set<std::string>("InputAnalogTriggerRight", "KEY_S,JOY1_BUTTON2,MOUSE_RIGHT_BUTTON", "Input", "", "");
  config.Set<std::string>("InputAnalogGunLeft2", "NONE", "Input", "", "");
  config.Set<std::string>("InputAnalogGunRight2", "NONE", "Input", "", "");
  config.Set<std::string>("InputAnalogGunUp2", "NONE", "Input", "", "");
  config.Set<std::string>("InputAnalogGunDown2", "NONE", "Input", "", "");
  config.Set<std::string>("InputAnalogGunX2", "NONE", "Input", "", "");
  config.Set<std::string>("InputAnalogGunY2", "NONE", "Input", "", "");
  config.Set<std::string>("InputAnalogTriggerLeft2", "NONE", "Input", "", "");
  config.Set<std::string>("InputAnalogTriggerRight2", "NONE", "Input", "", "");

  // Ski Champ controls
  config.Set<std::string>("InputSkiLeft", "KEY_LEFT", "Input", "", "");
  config.Set<std::string>("InputSkiRight", "KEY_RIGHT", "Input", "", "");
  config.Set<std::string>("InputSkiUp", "KEY_UP", "Input", "", "");
  config.Set<std::string>("InputSkiDown", "KEY_DOWN", "Input", "", "");
  config.Set<std::string>("InputSkiX", "JOY1_XAXIS", "Input", "", "");
  config.Set<std::string>("InputSkiY", "JOY1_YAXIS", "Input", "", "");
  config.Set<std::string>("InputSkiPollLeft", "KEY_A,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputSkiPollRight", "KEY_S,JOY1_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputSkiSelect1", "KEY_Q,JOY1_BUTTON3", "Input", "", "");
  config.Set<std::string>("InputSkiSelect2", "KEY_W,JOY1_BUTTON4", "Input", "", "");
  config.Set<std::string>("InputSkiSelect3", "KEY_E,JOY1_BUTTON5", "Input", "", "");

  // Magical Truck Adventure controls
  config.Set<std::string>("InputMagicalLeverUp1", "KEY_UP", "Input", "", "");
  config.Set<std::string>("InputMagicalLeverDown1", "KEY_DOWN", "Input", "", "");
  config.Set<std::string>("InputMagicalLeverUp2", "NONE", "Input", "", "");
  config.Set<std::string>("InputMagicalLeverDown2", "NONE", "Input", "", "");
  config.Set<std::string>("InputMagicalLever1", "JOY1_YAXIS", "Input", "", "");
  config.Set<std::string>("InputMagicalLever2", "JOY2_YAXIS", "Input", "", "");
  config.Set<std::string>("InputMagicalPedal1", "KEY_A,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputMagicalPedal2", "KEY_S,JOY2_BUTTON1", "Input", "", "");

  // Sega Bass Fishing / Get Bass controls
  config.Set<std::string>("InputFishingRodLeft", "KEY_LEFT", "Input", "", "");
  config.Set<std::string>("InputFishingRodRight", "KEY_RIGHT", "Input", "", "");
  config.Set<std::string>("InputFishingRodUp", "KEY_UP", "Input", "", "");
  config.Set<std::string>("InputFishingRodDown", "KEY_DOWN", "Input", "", "");
  config.Set<std::string>("InputFishingStickLeft", "KEY_A", "Input", "", "");
  config.Set<std::string>("InputFishingStickRight", "KEY_D", "Input", "", "");
  config.Set<std::string>("InputFishingStickUp", "KEY_W", "Input", "", "");
  config.Set<std::string>("InputFishingStickDown", "KEY_S", "Input", "", "");
  config.Set<std::string>("InputFishingRodX", "JOY1_XAXIS", "Input", "", "");
  config.Set<std::string>("InputFishingRodY", "JOY1_YAXIS", "Input", "", "");
  config.Set<std::string>("InputFishingStickX", "JOY1_RXAXIS", "Input", "", "");
  config.Set<std::string>("InputFishingStickY", "JOY1_RYAXIS", "Input", "", "");
  config.Set<std::string>("InputFishingReel", "KEY_SPACE,JOY1_ZAXIS_POS", "Input", "", "");
  config.Set<std::string>("InputFishingCast", "KEY_Z,JOY1_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputFishingSelect", "KEY_X,JOY1_BUTTON2", "Input", "", "");
  config.Set<std::string>("InputFishingTension", "KEY_T,JOY1_ZAXIS_NEG", "Input", "", "");

  // Throttle lever
  config.Set<std::string>("InputThrottleUp", "KEY_X", "Input", "", "");
  config.Set<std::string>("InputThrottleDown", "KEY_Z", "Input", "", "");
  config.Set<std::string>("InputThrottle", "JOY1_ZAXIS_POS", "Input", "", "");

  // Height lever
  config.Set<std::string>("InputHeightLeverUp", "KEY_X", "Input", "", "");
  config.Set<std::string>("InputHeightLeverDown", "KEY_Z", "Input", "", "");
  config.Set<std::string>("InputHeightLever", "JOY1_ZAXIS", "Input", "", "");

  // Desert Tank weapons
  config.Set<std::string>("InputDesertTankMachineGun", "KEY_U,JOY2_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputDesertTankCannon", "KEY_O,JOY2_BUTTON2", "Input", "", "");

  // 4 view change buttons (flight games)
  config.Set<std::string>("InputFlightView1", "KEY_Q", "Input", "", "");
  config.Set<std::string>("InputFlightView2", "KEY_W", "Input", "", "");
  config.Set<std::string>("InputFlightView3", "KEY_E", "Input", "", "");
  config.Set<std::string>("InputFlightView4", "KEY_R", "Input", "", "");

  // Second analog joystick
  config.Set<std::string>("InputAnalogJoy2Left", "KEY_J", "Input", "", "");
  config.Set<std::string>("InputAnalogJoy2Right", "KEY_L", "Input", "", "");
  config.Set<std::string>("InputAnalogJoy2Up", "KEY_I", "Input", "", "");
  config.Set<std::string>("InputAnalogJoy2Down", "KEY_K", "Input", "", "");
  config.Set<std::string>("InputAnalogJoy2X", "JOY2_XAXIS", "Input", "", "");
  config.Set<std::string>("InputAnalogJoy2Y", "JOY2_YAXIS", "Input", "", "");
  config.Set<std::string>("InputAnalogJoy2Trigger", "KEY_U,JOY2_BUTTON1", "Input", "", "");
  config.Set<std::string>("InputAnalogJoy2Trigger2", "KEY_O,JOY2_BUTTON2", "Input", "", "");

  return config;
}

static void Title(void)
{
  printf("Supermodel: A Sega Model Series Arcade Emulator (Version %s)\n", SupermodelVersion().c_str());
  puts("Copyright 2003-2026 by The Supermodel Team");
}

static void Help(void)
{
  Util::Config::Node defaultConfig = DefaultConfig();
  puts("Usage: Supermodel <romset> [options]");
  puts("ROM set must be a valid ZIP file containing a single game.");
  puts("");
  puts("General Options:");
  puts("  -?, -h, -help, --help   Print this help text");
  puts("  -version, --version     Print the version and quit");
  puts("  -list-games             List supported games and quit");
  puts("  -list-patches[=<game>]  List ROM patch sets and quit");
  puts("  -output-dat=<file>      Write a DAT file for ROM auditing tools and quit");
  printf("  -game-xml-file=<file>   ROM set definition file [Default: %s]\n", s_gameXMLFilePath.c_str());
  puts("  -game-xml-overlay-dir=<dir>");
  printf("                          ROM set definition overlays [Default: %s]\n", s_gameXMLOverlayPath.c_str());
  printf("  -log-output=<outputs>   Log output destination(s) [Default: %s]\n", s_logFilePath.c_str());
  puts("  -log-level=<level>      Logging threshold [Default: info]");
  puts("");
  puts("Core Options:");
  puts("  -ppc-frequency=<mhz>    PowerPC frequency (default varies by stepping)");
  puts("  -no-threads             Disable multi-threading entirely");
  puts("  -host                   Open the netplay host screen");
  puts("  -set=<key>=<value>      Set any configuration key");
  puts("  -dettest[=frames[,every[,start]]]  Determinism test: HOME (or frame <start>) starts it");
  puts("  -dettest-verify         Replay the files of the last -dettest and compare");
  puts("  -gpu-multi-threaded     Run graphics rendering in separate thread [Default]");
  puts("  -no-gpu-thread          Run graphics rendering in main thread");
  puts("  -load-state=<file>      Load save state after starting");
  puts("  -patches=<list>         Turn optional ROM patch sets on (+name) or off (-name)");
  puts("");
  puts("Video Options:");
  puts("  -res=<x>,<y>            Resolution [Default: 496,384]");
  puts("  -ss=<n>                 Supersampling (range 1-8)");
  puts("  -window-pos=<x>,<y>     Window position [Default: centered]");
  puts("  -window                 Windowed mode [Default]");
  puts("  -borderless             Windowed mode with no border");
  puts("  -fullscreen             Full screen mode");
  puts("  -wide-screen            Expand 3D field of view to screen width");
  puts("  -wide-bg                When wide-screen mode is enabled, also expand the 2D");
  puts("                          background layer to screen width");
  puts("  -stretch                Fit viewport to resolution, ignoring aspect ratio");
  puts("  -upscalemode=<n>        2D layer upscaling filter mode (range 0-3)");
  puts("  -crtcolors=<n>          CRT color emulation (range 0-5)");
  puts("  -no-throttle            Disable frame rate lock");
  puts("  -vsync                  Lock to vertical refresh rate [Default]");
  puts("  -no-vsync               Do not lock to vertical refresh rate");
  puts("  -true-hz                Use the original system refresh rate (57.524 Hz on");
  puts("                          Model 1/2/3, 60 Hz on System 32)");
  puts("  -true-ar                AspectRetio 4:3 [512*384]");
  puts("  -show-fps               Display frame rate in window title bar");
  puts("  -crosshairs=<n>         Crosshairs configuration for gun games:");
  puts("                          0=none [Default], 1=P1 only, 2=P2 only, 3=P1 & P2");
  puts("  -crosshair-style=<s>    Crosshair style: vector or bmp. [Default: vector]");
  puts("  -new3d                  New 3D engine by Ian Curtis [Default]");
  puts("  -quad-rendering         Enable proper quad rendering");
  puts("  -legacy3d               Legacy 3D engine (faster but less accurate)");
  puts("  -multi-texture          Use 8 texture maps for decoding (legacy engine)");
  puts("  -no-multi-texture       Decode to single texture (legacy engine) [Default]");
  puts("  -no-white-flash         Disables white flash when games disable 3D rendering");
  puts("  -vert-shader=<file>     Load Real3D vertex shader for 3D rendering");
  puts("  -frag-shader=<file>     Load Real3D fragment shader for 3D rendering");
  puts("  -print-gl-info          Print OpenGL driver information and quit");
  puts("");
  puts("Audio Options:");
  puts("  -sound-volume=<vol>     Volume of SCSP-generated sound in %, applies only");
  puts("                          when Digital Sound Board is present [Default: 100]");
  puts("  -music-volume=<vol>     Digital Sound Board volume in % [Default: 100]");
  puts("  -balance=<bal>          Relative front/rear balance in % [Default: 0]");
  puts("  -channels=<c>           Number of sound channels to use on host [Default: 4]");
  puts("  -flip-stereo            Swap left and right audio channels");
  puts("  -no-sound               Disable sound board emulation (sound effects)");
  puts("  -no-dsb                 Disable Digital Sound Board (MPEG music)");
  puts("  -new-scsp               New SCSP engine based on MAME [Default]");
  puts("  -legacy-scsp            Legacy SCSP engine by ElSemi");
  puts("");
#ifdef NET_BOARD
  puts("Net Options:");
  puts("  -no-net                 Do not link machines [Default]");
  puts("  -net                    Link machines (Model 3 net board, Model 1, Model 2");
  puts("                          and System 32 communication boards, System 22 link)");
  puts("  -simulate-netboard      Simulate the net board (Model 3 only) [Default]");
  puts("  -emulate-netboard       Emulate the net board (Model 3 only; requires");
  puts("                          -no-threads)");
  printf("  -port=<n>, -port-in=<n> TCP port of this machine (links and PRO-1000)\n"
         "                          [Default: %u]\n", defaultConfig["PortIn"].ValueAs<unsigned>());
  printf("  -port-out=<n>           TCP port of the next machine [Default: %u]\n", defaultConfig["PortOut"].ValueAs<unsigned>());
  printf("  -address-out=<addr>     Address of the next machine [Default: %s]\n", defaultConfig["AddressOut"].ValueAs<std::string>().c_str());
  puts("  -net-frame-sync         Linked machines wait for each other at each frame");
  puts("                          [Default]");
  puts("  -no-net-frame-sync      Linked machines do not wait for each other (not");
  puts("                          for Model 3, which always waits)");
  puts("");
#endif
  puts("Input Options:");
  puts("  -force-feedback         Enable force feedback (DirectInput, XInput)");
  puts("  -config-inputs          Configure keyboards, mice, and game controllers");
#ifdef SUPERMODEL_WIN32
  printf("  -input-system=<s>       Input system [Default: %s]\n", defaultConfig["InputSystem"].ValueAs<std::string>().c_str());
  printf("  -outputs=<s>            Outputs [Default: %s]\n", defaultConfig["Outputs"].ValueAs<std::string>().c_str());
#endif
  puts("  -print-inputs           Prints current input configuration");
  puts("");
  puts("Debug Options:");
  puts("  -dump-memory            Write memory regions to files on exit");
  puts("  -dump-textures          Write textures to bitmap image files on exit");
#ifdef SUPERMODEL_DEBUGGER
  puts("  -disable-debugger       Completely disable debugger functionality");
  puts("  -enter-debugger         Enter debugger at start of emulation");
#endif // SUPERMODEL_DEBUGGER
#ifdef DEBUG
  puts("  -gfx-state=<file>       Produce graphics analysis for save state (works only");
  puts("                          with the legacy 3D engine and requires a");
  puts("                          GraphicsAnalysis directory to exist)");
#endif
  puts("");
}

struct ParsedCommandLine
{
  Util::Config::Node config = Util::Config::Node("CommandLine");
  std::vector<std::string> rom_files;
  bool error = false;
  bool print_help = false;
  bool list_games = false;
  std::optional<std::string> list_patches;  // empty string: all games
  std::string output_dat;
  bool print_gl_info = false;
  bool config_inputs = false;
  bool print_inputs = false;
  bool disable_debugger = false;
  bool enter_debugger = false;
  // Added
  bool record = false;
  std::string record_file;
  std::string replay_play_file;
  std::string ini_file;
#ifdef DEBUG
  std::string gfx_state;
#endif

  ParsedCommandLine()
  {
    // Logging is special: it is only parsed from the command line and
    // therefore, defaults are needed early
    config.Set("LogOutput", s_logFilePath.c_str());
    config.Set("LogLevel", "info");
  }
};

static ParsedCommandLine ParseCommandLine(int argc, char **argv)
{
  ParsedCommandLine cmd_line;
  static const std::map<std::string, std::string> valued_options{// -option=value
                                                                 {"-game-xml-file", "GameXMLFile"},
                                                                 {"-game-xml-overlay-dir", "GameXMLOverlayDirectory"},
                                                                 {"-patches", "Patches"},
                                                                 {"-load-state", "InitStateFile"},
                                                                 {"-ppc-frequency", "PowerPCFrequency"},
                                                                 {"-crosshairs", "Crosshairs"},
                                                                 {"-crosshair-style", "CrosshairStyle"},
                                                                 {"-vert-shader", "VertexShader"},
                                                                 {"-frag-shader", "FragmentShader"},
                                                                 {"-sound-volume", "SoundVolume"},
                                                                 {"-music-volume", "MusicVolume"},
                                                                 {"-balance", "Balance"},
                                                                 {"-channels", "NbSoundChannels"},
                                                                 {"-soundfreq", "SoundFreq"},
                                                                 {"-input-system", "InputSystem"},
                                                                 {"-outputs", "Outputs"},
                                                                 {"-port", "PortIn"},
                                                                 {"-port-in", "PortIn"},
                                                                 {"-port-out", "PortOut"},
                                                                 {"-address-out", "AddressOut"},
                                                                 {"-log-output", "LogOutput"},
                                                                 {"-log-level", "LogLevel"}};
  static const std::map<std::string, std::pair<std::string, bool>> bool_options{
      // -option
      {"-threads", {"MultiThreaded", true}},
      {"-no-threads", {"MultiThreaded", false}},
      {"-gpu-multi-threaded", {"GPUMultiThreaded", true}},
      {"-no-gpu-thread", {"GPUMultiThreaded", false}},
      {"-idle-skip", {"IdleSkip", true}},
      {"-no-idle-skip", {"IdleSkip", false}},
      {"-high-level-geometrizer", {"HighLevelGeometrizer", true}},
      {"-no-high-level-geometrizer", {"HighLevelGeometrizer", false}},
      {"-window", {"FullScreen", false}},
      {"-fullscreen", {"FullScreen", true}},
      {"-borderless", {"BorderlessWindow", true}},
      {"-no-wide-screen", {"WideScreen", false}},
      {"-wide-screen", {"WideScreen", true}},
      {"-stretch", {"Stretch", true}},
      {"-no-stretch", {"Stretch", false}},
      {"-wide-bg", {"WideBackground", true}},
      {"-no-wide-bg", {"WideBackground", false}},
      {"-no-multi-texture", {"MultiTexture", false}},
      {"-multi-texture", {"MultiTexture", true}},
      {"-throttle", {"Throttle", true}},
      {"-no-throttle", {"Throttle", false}},
      {"-vsync", {"VSync", true}},
      {"-no-vsync", {"VSync", false}},
      {"-show-fps", {"ShowFrameRate", true}},
      {"-no-fps", {"ShowFrameRate", false}},
      {"-new3d", {"New3DEngine", true}},
      {"-quad-rendering", {"QuadRendering", true}},
      {"-legacy3d", {"New3DEngine", false}},
      {"-no-flip-stereo", {"FlipStereo", false}},
      {"-flip-stereo", {"FlipStereo", true}},
      {"-sound", {"EmulateSound", true}},
      {"-no-sound", {"EmulateSound", false}},
      {"-dsb", {"EmulateDSB", true}},
      {"-no-dsb", {"EmulateDSB", false}},
      {"-legacy-scsp", {"LegacySoundDSP", true}},
      {"-new-scsp", {"LegacySoundDSP", false}},
      {"-no-white-flash", {"NoWhiteFlash", true}},
      {"-white-flash", {"NoWhiteFlash", false}},
#ifdef NET_BOARD
      {"-net", {"Network", true}},
      {"-no-net", {"Network", false}},
      {"-simulate-netboard", {"SimulateNet", true}},
      {"-emulate-netboard", {"SimulateNet", false}},
      {"-net-frame-sync", {"NetFrameSync", true}},
      {"-no-net-frame-sync", {"NetFrameSync", false}},
#endif
      {"-no-force-feedback", {"ForceFeedback", false}},
      {"-force-feedback", {"ForceFeedback", true}},
      {"-frame-interpolation-120", {"FrameInterpolation120", true}},
      {"-no-frame-interpolation-120", {"FrameInterpolation120", false}},
      {"-dump-memory", {"DumpMemory", true}},
      {"-dump-textures", {"DumpTextures", true}},
  };
  for (int i = 1; i < argc; i++)
  {
    std::string arg(argv[i]);
    if (arg[0] == '-')
    {
      // First, check maps
      size_t idx_equals = arg.find_first_of('=');
      if (idx_equals != std::string::npos)
      {
        std::string option(arg.begin(), arg.begin() + idx_equals);
        std::string value(arg.begin() + idx_equals + 1, arg.end());
        if (value.empty())
        {
          ErrorLog("Argument to '%s' cannot be blank.", option.c_str());
          cmd_line.error = true;
          continue;
        }
        auto it = valued_options.find(option);
        if (it != valued_options.end())
        {
          const std::string &config_key = it->second;
          cmd_line.config.Set(config_key, value);
          continue;
        }
      }
      else
      {
        auto it = bool_options.find(arg);
        if (it != bool_options.end())
        {
          const std::string &config_key = it->second.first;
          bool value = it->second.second;
          cmd_line.config.Set(config_key, value);
          continue;
        }
        else if (valued_options.find(arg) != valued_options.end())
        {
          ErrorLog("'%s' requires an argument.", argv[i]);
          cmd_line.error = true;
          continue;
        }
      }
      // Fell through -- handle special cases
      if (arg == "-?" || arg == "-h" || arg == "-help" || arg == "--help")
        cmd_line.print_help = true;
      else if (arg == "-list-games" || arg == "-print-games")   // -print-games: the old name
        cmd_line.list_games = true;
      else if (arg == "-list-patches")
        cmd_line.list_patches = "";
      else if (arg.find("-list-patches=") == 0)
        cmd_line.list_patches = arg.substr(arg.find('=') + 1);
      else if (arg.find("-output-dat=") == 0)
        cmd_line.output_dat = FileSystemPath::Native(arg.substr(arg.find('=') + 1));
      else if (arg == "-output-dat")
      {
        ErrorLog("'-output-dat' requires a file name.");
        cmd_line.error = true;
      }
      else if (arg == "-res" || arg.find("-res=") == 0)
      {
        std::vector<std::string> parts = Util::Format(arg).Split('=');
        if (parts.size() != 2)
        {
          ErrorLog("'-res' requires both a width and height (e.g., '-res=496,384').");
          cmd_line.error = true;
        }
        else
        {
          unsigned x, y;
          if (2 == sscanf(&argv[i][4], "=%u,%u", &x, &y))
          {
            std::string xres = Util::Format() << x;
            std::string yres = Util::Format() << y;
            cmd_line.config.Set("XResolution", xres);
            cmd_line.config.Set("YResolution", yres);
          }
          else
          {
            ErrorLog("'-res' requires both a width and height (e.g., '-res=496,384').");
            cmd_line.error = true;
          }
        }
      }
      else if (arg == "-window-pos" || arg.find("-window-pos=") == 0)
      {
        std::vector<std::string> parts = Util::Format(arg).Split('=');
        if (parts.size() != 2)
        {
          ErrorLog("'-window-pos' requires both an X and Y position (e.g., '-window-pos=10,0').");
          cmd_line.error = true;
        }
        else
        {
          int xpos, ypos;
          if (2 == sscanf(&argv[i][11], "=%d,%d", &xpos, &ypos))
          {
            cmd_line.config.Set("WindowXPosition", xpos);
            cmd_line.config.Set("WindowYPosition", ypos);
          }
          else
          {
            ErrorLog("'-window-pos' requires both an X and Y position (e.g., '-window-pos=10,0').");
            cmd_line.error = true;
          }
        }
      }
      else if (arg == "-ss" || arg.find("-ss=") == 0)
      {

        std::vector<std::string> parts = Util::Format(arg).Split('=');

        if (parts.size() != 2)
        {
          ErrorLog("'-ss' requires an integer argument (e.g., '-ss=2').");
          cmd_line.error = true;
        }
        else
        {

          try
          {
            int val = std::stoi(parts[1]);
            val = std::clamp(val, 1, 8);

            cmd_line.config.Set("Supersampling", val);
          }
          catch (...)
          {
            ErrorLog("'-ss' requires an integer argument (e.g., '-ss=2').");
            cmd_line.error = true;
          }
        }
      }
      else if (arg == "-crtcolors" || arg.find("-crtcolors=") == 0)
      {

        std::vector<std::string> parts = Util::Format(arg).Split('=');

        if (parts.size() != 2)
        {
          ErrorLog("'-crtcolors' requires an integer argument (e.g., '-crtcolors=1').");
          cmd_line.error = true;
        }
        else
        {

          try
          {
            int val = std::stoi(parts[1]);
            val = std::clamp(val, 0, 5);

            cmd_line.config.Set("CRTcolors", val);
          }
          catch (...)
          {
            ErrorLog("'-crtcolors' requires an integer argument (e.g., '-crtcolors=1').");
            cmd_line.error = true;
          }
        }
      }
      else if (arg == "-upscalemode" || arg.find("-upscalemode=") == 0)
      {

        std::vector<std::string> parts = Util::Format(arg).Split('=');

        if (parts.size() != 2)
        {
          ErrorLog("'-upscalemode' requires an integer argument (e.g., '-upscalemode=1').");
          cmd_line.error = true;
        }
        else
        {

          try
          {
            int val = std::stoi(parts[1]);
            val = std::clamp(val, 0, 3);

            cmd_line.config.Set("UpscaleMode", val);
          }
          catch (...)
          {
            ErrorLog("'-upscalemode' requires an integer argument (e.g., '-upscalemode=1').");
            cmd_line.error = true;
          }
        }
      }
      else if (arg == "-record" || arg.find("-record=") == 0)
      {
        std::string filename;

        if (arg == "-record")
        {
          if (i + 1 >= argc)
          {
            ErrorLog("'-record' requires a file name.");
            cmd_line.error = true;
          }
          else
          {
            filename = argv[++i];
          }
        }
        else
        {
          // -record=foo.rec
          filename = arg.substr(strlen("-record="));
          if (filename.empty())
          {
            ErrorLog("'-record' requires a file name.");
            cmd_line.error = true;
          }
        }

        if (!filename.empty())
        {
          cmd_line.record = true;
          cmd_line.record_file = filename;
        }
      }
      else if (arg.find("-set=") == 0)
      {
        // -set=Key=Value: any config key (the host screen starts the game with its settings this way)
        const std::string kv = arg.substr(strlen("-set="));
        const size_t eq = kv.find('=');
        if (eq == std::string::npos || eq == 0)
        {
          ErrorLog("'-set' takes Key=Value.");
          cmd_line.error = true;
        }
        else
          cmd_line.config.Set(kv.substr(0, eq), kv.substr(eq + 1));
      }
      else if (arg == "-dettest-verify")
      {
        s_detTest.mode = DetTest::MODE_VERIFY;
      }
      else if (arg == "-dettest" || arg.find("-dettest=") == 0)
      {
        // -dettest[=frames[,every[,startFrame]]]  (startFrame 0 / none = when HOME is pressed)
        s_detTest.mode = DetTest::MODE_TEST;
        if (arg.size() > strlen("-dettest="))
        {
          int n[3] = { s_detTest.frames, s_detTest.every, s_detTest.startFrame };
          if (sscanf(arg.c_str() + strlen("-dettest="), "%d,%d,%d", &n[0], &n[1], &n[2]) < 1 || n[0] < 1 || n[0] > 216000 || n[1] < 1 || n[2] < 0)
          {
            ErrorLog("'-dettest' takes frames[,every[,startFrame]] (frames 1-216000).");
            cmd_line.error = true;
          }
          else
          {
            s_detTest.frames = n[0];
            s_detTest.every = n[1];
            s_detTest.startFrame = n[2];
          }
        }
      }
      else if (arg == "-play" || arg.find("-play=") == 0)
      {
        std::vector<std::string> parts = Util::Format(arg).Split('=');
        if (parts.size() == 2)
        {
          cmd_line.replay_play_file = parts[1];
        }
        else if (i + 1 < argc)
        {
          cmd_line.replay_play_file = argv[++i];
        }
        else
        {
          ErrorLog("'-play' requires a replay file.");
          cmd_line.error = true;
        }
      }
      else if (arg == "-hidecmd")
      {
      }
      else if (arg.find("-ini=") == 0)
      {
        std::string filename = arg.substr(strlen("-ini="));
        if (filename.empty())
        {
          ErrorLog("'-ini' requires a file name.");
          cmd_line.error = true;
        }
        else
          cmd_line.ini_file = filename;
      }

      else if (arg == "-true-hz")
        cmd_line.config.Set("RefreshRate", RefreshRate::NATIVE);
      else if (arg == "-true-ar")
        cmd_line.config.Set("true-ar", true);
      else if (arg == "-print-gl-info")
        cmd_line.print_gl_info = true;
      else if (arg == "-config-inputs")
        cmd_line.config_inputs = true;
      else if (arg == "-print-inputs")
        cmd_line.print_inputs = true;
#ifdef SUPERMODEL_DEBUGGER
      else if (arg == "-disable-debugger")
        cmd_line.disable_debugger = true;
      else if (arg == "-enter-debugger")
        cmd_line.enter_debugger = true;
#endif
#ifdef DEBUG
      else if (arg == "-gfx-state" || arg.find("-gfx-state=") == 0)
      {
        std::vector<std::string> parts = Util::Format(arg).Split('=');
        if (parts.size() != 2)
        {
          ErrorLog("'-gfx-state' requires a file name.");
          cmd_line.error = true;
        }
        else
          cmd_line.gfx_state = parts[1];
      }
#endif
      else
      {
        ErrorLog("Ignoring unrecognized option: %s", argv[i]);
        cmd_line.error = true;
      }
    }
    else
      cmd_line.rom_files.emplace_back(FileSystemPath::Native(arg));
  }
  return cmd_line;
}

/*
 * main(argc, argv):
 *
 * Program entry point.
 */
// 11/17 (owner): on closing, write where the window is to the ini (WindowXPosition / WindowYPosition), so the next
// start opens it in the same place. The position is SDL's: the client area's top-left in Windows desktop (screen)
// coordinates - the same thing SDL_SetWindowPosition takes at start-up. Only for a normal window (not full screen, not
// minimised). The two lines are replaced in place (other lines left as they are); missing lines are not added.
// 12/25 (owner): the size too (XResolution / YResolution), when F11 / F12 changed it.
static void SaveWindowPosToINI(bool place)
{
  if (s_window == nullptr || s_configFilePath.empty() || s_headless) return;
  const Uint32 wf = SDL_GetWindowFlags(s_window);
  int x = 0, y = 0;
  SDL_GetWindowPosition(s_window, &x, &y);
  const bool pos = place && !(wf & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MINIMIZED)) &&
                   x > -30000 && y > -30000;   // -32000: Windows' "minimised" spot
  const bool size = s_windowSizeStepped;
  if (!pos && !size) return;
  const int w = s_runtime_config["XResolution"].ValueAs<int>(), h = s_runtime_config["YResolution"].ValueAs<int>();
  std::ifstream in(s_configFilePath);
  if (!in.is_open()) return;
  std::stringstream out; std::string line; bool any = false;
  auto isKey = [](const std::string &l, const char *key) {
    size_t p = l.find_first_not_of(" \t");
    if (p == std::string::npos) return false;
    size_t n = strlen(key);
    if (l.compare(p, n, key) != 0) return false;
    size_t q = l.find_first_not_of(" \t", p + n);
    return q != std::string::npos && l[q] == '=';
  };
  while (std::getline(in, line))
  {
    if (pos && isKey(line, "WindowXPosition")) { out << "WindowXPosition = " << x << '\n'; any = true; }
    else if (pos && isKey(line, "WindowYPosition")) { out << "WindowYPosition = " << y << '\n'; any = true; }
    else if (size && isKey(line, "XResolution")) { out << "XResolution = " << w << '\n'; any = true; }
    else if (size && isKey(line, "YResolution")) { out << "YResolution = " << h << '\n'; any = true; }
    else out << line << '\n';
  }
  in.close();
  if (!any) return;
  std::ofstream of(s_configFilePath, std::ios::trunc);
  if (!of.is_open()) return;
  of << out.str();
  if (pos) InfoLog("Window position saved: WindowXPosition = %d, WindowYPosition = %d", x, y);
  if (size) InfoLog("Window size saved: %d x %d", w, h);
}

// 12/29 (owner): a game starts only with a Discord login. The login saved in this folder (the lobby's / the host screen's), else the
// launcher's (PonMi/Config, one up from the cabinet's folder), else that of the host screen that started this program. Without one:
// a box, then the browser. A build without Discord keys (Stream/Secrets.h) cannot log in, so it starts no game (owner)
static bool RequireDiscordLogin(bool ask)
{
  using DiscordAuth::State;
  if (!DiscordAuth::ClientConfigured())
  {
    printf("[Discord] This build has no Discord keys: the game is not started.\n");
    ErrorLog("This build has no Discord keys: the game is not started.");
    if (ask)
      MessageBoxW(nullptr, L"このビルドには Discord のログインに使う鍵が入っていないため、ゲームを始められません。\n配布版を使ってください。\n\n"
                  L"This build has no keys for the Discord login, so it cannot start a game.\nPlease use the released version.",
                  L"Supermodel", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
    return false;
  }
  const auto have = []() { return DiscordAuth::GetState() == State::LoggedIn; };
  if (have())
    return true;
  char host[MAX_PATH] = {};
  GetEnvironmentVariableA("PONMI_LOGIN_FILE", host, MAX_PATH);
  for (const char *file : { "../Config/DiscordLogin.ini", (const char *) host })
    if (*file && std::ifstream(file).good())
    {
      DiscordAuth::SetLoginFile(file);
      if (have())
        return true;
    }
  DiscordAuth::SetLoginFile("Config/DiscordLogin.ini");
  std::string why;
  while (ask)
  {
    const std::string text = (why.empty() ? std::string() : why + "\n\n") +
      "ゲームを始めるには、Discord のログインが必要です。\nOK を押すと、ブラウザーでログイン画面が開きます。\n\n"
      "A Discord login is needed to start a game.\nPress OK to log in with your browser.";
    wchar_t wide[1024] = {};
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, 1023);
    if (MessageBoxW(nullptr, wide, L"Supermodel", MB_OKCANCEL | MB_ICONINFORMATION | MB_SETFOREGROUND) != IDOK)
      break;
    DiscordAuth::StartLogin();
    while (DiscordAuth::GetState() == State::Waiting)
      Sleep(100);
    if (DiscordAuth::GetState() == State::LoggedIn)
      return true;
    why = DiscordAuth::StateText();
  }
  printf("[Discord] Not logged in: the game is not started.\n");
  ErrorLog("Not logged in to Discord: the game is not started.");
  return false;
}

int main(int argc, char **argv)
{
  // Handled before anything else so that only the version is printed and nothing
  // is written to disk. The packaging scripts rely on this output.
  for (int i = 1; i < argc; i++)
  {
    if (!strcmp(argv[i], "-version") || !strcmp(argv[i], "--version"))
    {
      printf("Supermodel %s\n", SupermodelVersion().c_str());
      return 0;
    }
  }
 /*
 #ifdef _WIN32

   if (s_runtime_config["HideCMD"].ValueAs<bool>() == true)
   {
     RelaunchHidden(argc, argv);
   }

 #endif
 */
  atexit(ReplayRecorder::Stop);

  Title();
  WriteDefaultConfigurationFileIfNotPresent();
  AddOwnSettingsToConfigurationFile();

  // Before command line is parsed, console logging only
  SetLogger(std::make_shared<CConsoleErrorLogger>());

  // 11/16: "-build-version" prints this build's number (Stream/Version.h) for the launcher's version check.
  for (int i = 1; i < argc; i++)
  {
    if (strcmp(argv[i], "-build-version") == 0)
    {
      printf("BUILD=%lld\n", StreamVersion::kBuild);
      fflush(stdout);
      return 0;
    }
  }

#ifdef _WIN32
  // 11/29 (owner): system configurations this build does not support (checked on every start)
  {
    static const unsigned kUnsupported[] = { 0x04, 0x19 };
    const unsigned ids[] = { PRIMARYLANGID(GetUserDefaultUILanguage()), PRIMARYLANGID(GetSystemDefaultUILanguage()),
                             PRIMARYLANGID(LANGIDFROMLCID(GetUserDefaultLCID())), PRIMARYLANGID(LANGIDFROMLCID(GetSystemDefaultLCID())) };
    for (unsigned id : ids)
      for (unsigned u : kUnsupported)
        if (id == u)
        {
          MessageBoxA(nullptr, "Supermodel could not start: this system configuration is not supported (code 0x1307).",
                      "Supermodel", MB_OK | MB_ICONERROR);
          return 1;
        }
  }
#endif

  // Streaming (P5): test aid only, not the user entry (that is GUI -> spikeofe -> lobby, CL-02):
  //   -stream-test-connect=HOST:SLOT[:NAME]  connects the stream client directly, without the GUI.
  for (int i = 1; i < argc; i++)
  {
    const char *opt = "-stream-test-connect=";
    if (strncmp(argv[i], opt, strlen(opt)) == 0)
    {
      std::string spec = argv[i] + strlen(opt);
      StreamConnectRequest req;
      req.requested = true;
      req.name = "tester";
      size_t c1 = spec.find(':');
      req.host = spec.substr(0, c1);
      if (c1 != std::string::npos)
      {
        size_t c2 = spec.find(':', c1 + 1);
        req.slot = atoi(spec.substr(c1 + 1, c2 == std::string::npos ? std::string::npos : c2 - c1 - 1).c_str());
        if (c2 != std::string::npos)
        {
          // host:slot:name[:password] (SV-18 test)
          size_t c3 = spec.find(':', c2 + 1);
          req.name = spec.substr(c2 + 1, c3 == std::string::npos ? std::string::npos : c3 - c2 - 1);
          if (c3 != std::string::npos)
            req.password = spec.substr(c3 + 1);
        }
      }
      if (req.slot < 1 || req.slot > 8)
        req.slot = 1;
      std::string message;
      RunStreamClient(req, message);
      printf("[Client] test connect finished: %s\n", message.c_str());
      return 0;
    }
  }

  // 11/23 netlink: "-netlink-lobby=<why>" (we came back from a NETLINK game) is ours; the parser does not see it.
  // Test aid only (not the user entry, that is the lobby): "-netlink-test-join=HOST:SLOT[:NAME[:PASSWORD]]" with a ROM
  // joins that NETLINK slot through the room's session as the lobby would (tickets, password), without the GUI.
  std::vector<char *> argvParse;
  std::string netlinkTestJoin;
  for (int i = 0; i < argc; i++)
  {
    const char *opt = "-netlink-lobby=";
    if (i > 0 && strncmp(argv[i], opt, strlen(opt)) == 0)
    {
      s_netlinkLobbyMessage = argv[i] + strlen(opt);
      continue;
    }
    // 11/24 (owner): "-lobby" = the client starts in the streaming lobby (without it, the settings GUI, and LAUNCH
    // starts Spikeout at once)
    if (i > 0 && strcmp(argv[i], "-lobby") == 0)
    {
      s_lobbyAtStart = true;
      continue;
    }
    // Netplay step 2: "-host" = the host screen (the launcher inside Supermodel)
    if (i > 0 && strcmp(argv[i], "-host") == 0)
    {
      s_hostAtStart = true;
      continue;
    }
    // 12/15 (owner): "-spikehost" = the Spikeout FE link host screen (the same screen, its Spikeout mode)
    if (i > 0 && strcmp(argv[i], "-spikehost") == 0)
    {
      s_hostAtStart = true;
      s_spikeHostAtStart = true;
      continue;
    }
    const char *optJoin = "-netlink-test-join=";
    if (i > 0 && strncmp(argv[i], optJoin, strlen(optJoin)) == 0)
    {
      netlinkTestJoin = argv[i] + strlen(optJoin);
      continue;
    }
    if (i > 0 && strncmp(argv[i], "-ini=", 5) == 0)
      s_netlinkPassArgs.emplace_back(argv[i]);
    argvParse.push_back(argv[i]);
  }

  // Load config and parse command line
  auto cmd_line = ParseCommandLine((int) argvParse.size(), argvParse.data());
  if (cmd_line.error)
  {
    return 1;
  }
  if (!netlinkTestJoin.empty())
  {
    std::vector<std::string> f = Util::Format(netlinkTestJoin).Split(':');
    int slot = f.size() > 1 ? atoi(f[1].c_str()) : 1;
    if (slot < 1 || slot > 8)
      slot = 1;
    cmd_line.config.Set("Network", std::string("1"));
    cmd_line.config.Set("SimulateNet", std::string("1"));
    cmd_line.config.Set("SatelliteClone", std::string("1"));
    cmd_line.config.Set("SatelliteNode", std::string("0"));
    cmd_line.config.Set("NetlinkConnect", f[0] + ":" + std::to_string(StreamProto::SlotBasePort(slot) + StreamProto::PORT_VIDEO));
    cmd_line.config.Set("Streaming", std::string("0"));
    cmd_line.config.Set("AIPlayer", std::string("0"));
    // 12/05: started from a folder that is also a host node (LOBBY = 01), the ini has the host role: NetlinkServe = 1 would
    // switch our pads off, and the satellite port is the host's
    cmd_line.config.Set("NetlinkServe", std::string("0"));
    cmd_line.config.Set("NetlinkWatchPort", std::string("0"));
    NetlinkClientSetSession(slot, f.size() > 2 ? f[2] : std::string("tester"), f.size() > 3 ? f[3] : std::string());
    SpikeoutSetNetlinkClientName(f.size() > 2 ? f[2] : std::string("tester"));
    printf("[Netlink] Test join: %s slot %d\n", f[0].c_str(), slot);
  }

  if (!cmd_line.ini_file.empty())
  {
    if (cmd_line.ini_file.find('/') == std::string::npos &&
        cmd_line.ini_file.find('\\') == std::string::npos)
      s_configFilePath = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Config) << cmd_line.ini_file;
    else
      s_configFilePath = cmd_line.ini_file;
    InfoLog("Using INI file: %s", s_configFilePath.c_str());
    // Extract suffix: "Supermodel_01.ini" -> "_01"
    std::string base = cmd_line.ini_file;
    size_t slash = base.find_last_of("/\\");
    if (slash != std::string::npos) base = base.substr(slash + 1);
    size_t dot = base.rfind('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    size_t us = base.rfind('_');
    if (us != std::string::npos) s_nvramSuffix = base.substr(us);
  }

  bool loadGUI = false;
  if (argc <= 1 || (cmd_line.rom_files.empty() && !cmd_line.print_help && !cmd_line.list_games && !cmd_line.list_patches.has_value() && cmd_line.output_dat.empty() && !cmd_line.print_gl_info && !cmd_line.config_inputs && !cmd_line.print_inputs))
    loadGUI = true;

  if (loadGUI)
  {

    Util::Config::Node fConfig1("Global");

    Util::Config::Node fConfig2("Global");

    // load up what settings we have so far

    // per game settings are not supported atm but we can look at this later

    Util::Config::FromINIFile(&fConfig1, s_configFilePath);

    Util::Config::MergeINISections(&fConfig2, DefaultConfig(), fConfig1); // apply .ini file's global section over defaults

    if (fConfig2["HideCMD"].ValueAs<bool>())
    {
      RelaunchHidden(argc, argv);
    }

#ifdef _WIN32
    // 11/16 (owner): only one client per PC. A start without a ROM (settings GUI -> lobby -> stream client) takes a
    // named mutex; servers started by the launcher with a ROM never get here, so they stay multi-instance.
    // Checked after the HideCMD relaunch (the first process exits there). (Distribution build: a player must not take
    // several slots.) (11/24 ini Admin = 1 lifted it; removed 11/26, owner.)
    // 12/26 (owner): the host screens may run several times too (one per PC until now)
    if (false)   // 12/18 (owner): a start without a ROM may run several times too (the "one client per PC" below is off)
    {
      // 11/23: a client that has just closed (and started us again: back to the lobby) may still hold it for a
      // moment while it exits - look again for up to 3 s before saying another client runs
      HANDLE clientMutex = nullptr;
      for (int tries = 0; ; tries++)
      {
        clientMutex = CreateMutexA(nullptr, FALSE, "Local\\SupermodelPonMi_StreamClient");
        if (!(clientMutex && GetLastError() == ERROR_ALREADY_EXISTS) || tries >= 30)
          break;
        CloseHandle(clientMutex);
        clientMutex = nullptr;
        Sleep(100);
      }
      if (clientMutex && GetLastError() == ERROR_ALREADY_EXISTS)
      {
        HWND other = FindWindowA(nullptr, "Supermodel-PonMi-Edition");
        if (other)
        {
          ShowWindow(other, SW_RESTORE);
          SetForegroundWindow(other);
        }
        MessageBoxA(nullptr, "Supermodel (client / lobby) is already running on this PC.\nOnly one client can run at a time.",
                    "Supermodel", MB_OK | MB_ICONINFORMATION);
        CloseHandle(clientMutex);
        return 0;
      }
      // the handle stays open while this process runs (Windows closes it on exit; 11/23 netlink: or just before
      // this process starts the lobby again)
      s_clientMutex = clientMutex;
    }
#endif
    if (s_hostAtStart)
      HostScreen::Open(s_spikeHostAtStart); // netplay step 2: -host (12/15: -spikehost)
    else if (!s_netlinkLobbyMessage.empty())
      Lobby::Open(s_netlinkLobbyMessage);   // 11/23 netlink: back from a NETLINK game, with why
    else if (s_lobbyAtStart)
      Lobby::Open();                        // 11/24: -lobby

    // Streaming (P5): GUI -> (spikeofe) lobby -> stream client -> back to the lobby, until a ROM is
    // launched (normal play, or "skip" in the lobby) or the GUI is closed.
    for (;;)
    {
      cmd_line.rom_files = RunGUI(s_configFilePath, fConfig2);
      HostScreen::Close();   // (the window was closed: stop the hosted game too)
      StreamConnectRequest &request = Lobby::Request();
      if (!request.requested)
        break;
      StreamConnectRequest req = request;
      request.requested = false;
      // Netplay step 2: a seat of a one-cabinet game - the GUI returned that game's ROM; run it as the seat's client
      // (main joins the seat's room and the host's game data once the ROM is loaded)
      if (req.netplay)
      {
        if (cmd_line.rom_files.empty())
        {
          Lobby::Open("This seat plays from your own ROM: " + req.game + ".zip was not found.");
          continue;
        }
        cmd_line.config.Set("NetplayConnect", req.host + ":" + std::to_string(Netplay::kDefaultPort));
        cmd_line.config.Set("NetplaySeat", std::to_string(req.watch ? 0 : req.slot));   // WATCH: seat 0 = a spectator
        // (started from a folder that is also a host node, the ini may have a host role: not here)
        for (const char *off : { "NetplayHost", "Streaming", "NetlinkServe", "NetlinkWatchPort", "SatelliteClone", "AIPlayer" })
          cmd_line.config.Set(off, std::string("0"));
        cmd_line.config.Set("NetlinkConnect", std::string());
        cmd_line.config.Set("SatelliteConnect", std::string());
        s_netplayRoom = !req.watch;             // (a spectator is in no room: an entry ticket to the game data itself)
        s_netplayRoomName = req.name;
        s_netplayRoomPassword = req.password;   // (in memory only)
        s_netlinkFromLobby = true;              // back to the lobby when the game ends
        break;
      }
      // 11/23 netlink: a NETLINK slot - the GUI returned the game's ROM; run it as that slot's clone
      if (req.netlink)
      {
        if (cmd_line.rom_files.empty())
        {
          Lobby::Open("A NETLINK slot plays from your own ROM: the game's ROM was not found.");
          continue;
        }
        int port = StreamProto::SlotBasePort(req.slot) + StreamProto::PORT_VIDEO;
        cmd_line.config.Set("Network", std::string("1"));
        cmd_line.config.Set("SimulateNet", std::string("1"));
        cmd_line.config.Set("SatelliteClone", std::string("1"));
        cmd_line.config.Set("SatelliteNode", std::string("0"));
        // 12/05 (owner): WATCH = the satellite (09's picture and switching) on the host's spectator port, no slot taken
        cmd_line.config.Set("NetlinkConnect", req.watch ? std::string() : req.host + ":" + std::to_string(port));
        cmd_line.config.Set("SatelliteConnect", req.watch ? req.host + ":" + std::to_string(StreamProto::kWatchPort) : std::string());
        if (req.watch)
          cmd_line.config.Set("SatelliteInterval", std::string("30"));   // as 09
        cmd_line.config.Set("Streaming", std::string("0"));
        cmd_line.config.Set("AIPlayer", std::string("0"));
        // 12/05: started from a folder that is also a host node (LOBBY = 01), the ini has the host role: NetlinkServe = 1 would
        // switch our pads off, and the satellite port is the host's
        cmd_line.config.Set("NetlinkServe", std::string("0"));
        cmd_line.config.Set("NetlinkWatchPort", std::string("0"));
        if (req.watch)
          NetlinkClientSetSpectator();
        else
        {
          NetlinkClientSetSession(req.slot, req.name, req.password);   // the password stays in memory (not in the config / log)
          SpikeoutSetNetlinkClientName(req.name);   // 12/05: our own name tag
          // 12/11 (owner: "joined from the lobby, no Discord icon on the tag"): our Discord icon to the host (Netlink.cpp
          // sends it once the link socket is up), looked up in the background while the game loads
          if (DiscordAuth::GetState() == DiscordAuth::State::LoggedIn)
          {
            std::thread([]() {
              std::string token, nick, id, avh;
              bool gav = false;
              if (DiscordAuth::HostConfigured() && DiscordAuth::GetAccessToken(token) && !token.empty() &&
                  DiscordAuth::CheckMember(token, nick, id, &avh, &gav) == DiscordAuth::Check::Member)
              {
                uint8_t av[25];
                SpkBuildAvatar(id, avh, gav, av);
                NetlinkClientSetAvatar(av);
                printf("[NameTags] our Discord icon for the host: %s\n", (av[24] & 2) ? "set" : "the default");
              }
            }).detach();
          }
        }
        s_netlinkFromLobby = true;
        s_slotChosenTick = GetTickCount64();
        break;
      }
      std::string message;
      uint8_t rejectReason = 0;
      if (RunStreamClient(req, message, &rejectReason) == StreamClientExit::QuitApp)
        return 0;
      Lobby::Open(message);   // show the lobby again (with why the session ended)
      if (rejectReason == StreamProto::R_PASSWORD_REQUIRED || rejectReason == StreamProto::R_PASSWORD_WRONG)
        Lobby::AskPassword(req, rejectReason == StreamProto::R_PASSWORD_WRONG);   // SV-18: the password box for that slot
    }

    if (cmd_line.rom_files.empty())
    {
      return 0;
    }
  }

  // Several instances started from one folder with -ini=Supermodel_01.ini .. _08.ini (launcher, 11/16):
  // give each its own log (Supermodel_01.log ...), like the NVRAM, unless -log-output was given.
  if (!s_nvramSuffix.empty() && cmd_line.config["LogOutput"].ValueAs<std::string>() == s_logFilePath)
  {
    std::string perInstanceLog = Util::Format() << FileSystemPath::GetPath(FileSystemPath::Log) << "Supermodel" << s_nvramSuffix << ".log";
    cmd_line.config.Set("LogOutput", perInstanceLog);
  }

  // Create logger as specified by command line
  auto logger = CreateLogger(cmd_line.config);
  if (!logger)
  {
    ErrorLog("Unable to initialize logging system.");
    return 1;
  }
  SetLogger(logger);
  InfoLog("Supermodel Version %s", SupermodelVersion().c_str());
  InfoLog("Started as:");
  for (int i = 0; i < argc; i++)
    InfoLog("  argv[%d] = %s", i, argv[i]);
  if (s_slotChosenTick)
    NetlinkTime("lobby: the slot was chosen %llu ms ago", (unsigned long long) (GetTickCount64() - s_slotChosenTick));

  // Time-limited execution limit (expiration setting)
  {
    // Retrieve current system time
    auto now = std::chrono::system_clock::now();
    std::time_t now_c = std::chrono::system_clock::to_time_t(now);
    struct tm *parts = std::localtime(&now_c);

    // Generate numerical value in YYYYMMDD format (e.g., 20260205)
    int current_date = (parts->tm_year + 1900) * 10000 + (parts->tm_mon + 1) * 100 + parts->tm_mday;

    // Terminate if on or after February 5, 2026
    if (current_date >= 21260205)
    {
      printf("This version has expired. Please update to the latest version.");
      // Add dialog display or other processes if necessary
      return 0; // Terminate program
    }
    else
    {
      printf("**************************************************\n");
      printf("  TEST PERIOD STATUS: ACTIVE                      \n");
      printf("  This build will expire on February 5, 2126.    \n");
      printf("**************************************************\n");
    }
  }
  // Finish processing command line
  if (cmd_line.print_help)
  {
    Help();
    return 0;
  }
  if (cmd_line.print_gl_info)
  {
    // We must exit after this because CreateGLScreen() is used
    PrintGLInfo(true, false, false);
    return 0;
  }
  // Recording start trigger
  if (cmd_line.record)
  {
    ReplayRecorder::Start(cmd_line.record_file.c_str());
  }

#ifdef DEBUG
  s_gfxStatePath.assign(cmd_line.gfx_state);
#endif
  bool list_games = cmd_line.list_games;
  bool list_patches = cmd_line.list_patches.has_value();
  bool output_dat = !cmd_line.output_dat.empty();
  bool rom_specified = !cmd_line.rom_files.empty();
  if (!rom_specified && !list_games && !list_patches && !output_dat && !cmd_line.config_inputs && !cmd_line.print_inputs)
  {
    ErrorLog("No ROM file specified.");
    return 0;
  }
  if (rom_specified && !list_games && !list_patches && !output_dat)
  {
    Util::Config::Node ini("Global"), all("Global");
    Util::Config::FromINIFile(&ini, s_configFilePath);
    Util::Config::MergeINISections(&all, ini, cmd_line.config);
    if (!RequireDiscordLogin(!all["Headless"].ValueAsDefault<bool>(false)))   // (a cabinet without a window cannot ask)
      return 1;
  }

  // Load game and resolve run-time config
  Game game;
  ROMSet rom_set;

  Util::Config::Node fileConfig("Global");
  {
    Util::Config::Node fileConfigWithDefaults("Global");
    Util::Config::Node config3("Global");
    Util::Config::Node config4("Global");
    Util::Config::FromINIFile(&fileConfig, s_configFilePath);
    Util::Config::MergeINISections(&fileConfigWithDefaults, DefaultConfig(), fileConfig); // apply .ini file's global section over defaults
    Util::Config::MergeINISections(&config3, fileConfigWithDefaults, cmd_line.config);    // apply command line overrides
    if (rom_specified || list_games || list_patches || output_dat)
    {
      std::string xml_file = FileSystemPath::Native(config3["GameXMLFile"].ValueAs<std::string>());
      std::string overlay_dir = FileSystemPath::Native(config3["GameXMLOverlayDirectory"].ValueAs<std::string>());
      GameLoader loader(xml_file, overlay_dir);
      if (list_games)
      {
        PrintGameList(xml_file, loader.GetGames());
        return 0;
      }
      if (list_patches)
        return PrintPatchSets(xml_file, overlay_dir, loader.GetGames(), *cmd_line.list_patches) ? 1 : 0;
      if (output_dat)
      {
        if (WriteDATFile(cmd_line.output_dat, loader))
          return 1;
        printf("Wrote %s.\n", cmd_line.output_dat.c_str());
        return 0;
      }
      if (s_slotChosenTick)
        NetlinkTime("ROM: reading the zip");
      if (loader.Load(&game, &rom_set, *cmd_line.rom_files.begin()))
        return 1;
      if (s_slotChosenTick)
        NetlinkTime("ROM: zip read");
      Util::Config::MergeINISections(&config4, config3, fileConfig[game.name]); // apply game-specific config
    }
    else
      config4 = config3;
    Util::Config::MergeINISections(&s_runtime_config, config4, cmd_line.config); // apply command line overrides once more
  }
  // 12/26 (owner: "CONTROL > CONFIG crashes"): -config-inputs without a game only sets the controls. In the folder of a host
  // slot or a client none of that starts (it looked for the game's name, and an online slot ignores this PC's pads). Runtime
  // only: the ini keeps its values.
  if (cmd_line.config_inputs && !rom_specified)
  {
    for (const char *key : { "Streaming", "NetlinkServe", "SatelliteClone", "NetlinkWatchPort", "NetplayHost", "AIPlayer", "Headless", "StartMinimized" })
      s_runtime_config.Set(key, 0);
    for (const char *key : { "NetlinkConnect", "SatelliteConnect", "NetplayConnect" })
      s_runtime_config.Set(key, std::string());
  }
  // the new characters' data, sbchars.pak (Model3/SBPack.h): without it the game has its own four
  if (rom_specified && game.name == "spikeofe" && s_runtime_config["SBChars"].ValueAsDefault<bool>(true))
  {
    if (!SBChars::OpenPack(*cmd_line.rom_files.begin()))
      s_runtime_config.Set("SBChars", std::string("0"));
  }
  if (s_slotChosenTick)
    NetlinkTime("config merged");
  LogConfig(s_runtime_config);
  if (rom_specified)
    GameLoader::ApplyPatchSets(&rom_set, game, s_runtime_config["Patches"].ValueAs<std::string>());
  if (s_slotChosenTick)
    NetlinkTime("config logged");

  // Initialize SDL (individual subsystems get initialized later)
  if (SDL_Init(0) != 0)
  {
    ErrorLog("Unable to initialize SDL: %s\n", SDL_GetError());
    return 1;
  }
  if (s_slotChosenTick)
    NetlinkTime("SDL_Init(0) done");

  // Flag as DPI-aware, otherwise the window content might be scaled by some graphics drivers
  SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "system");

  // Begin initializing various subsystems...
  int exitCode = 0;
  IEmulator *Model3 = nullptr;
  std::shared_ptr<CNetServer> netServer;
  bool soloLink = false;	// 12/27 SoloLink (Model3/SpikeoutSolo.inl): linked with bots inside this program
  std::shared_ptr<CInputSystem> InputSystem;
  CInputs *Inputs = nullptr;
  COutputs *Outputs = nullptr;
  std::unique_ptr<CConsoleInput> consoleInput;  // must outlive emulator and debugger
#ifdef SUPERMODEL_DEBUGGER
  std::shared_ptr<Debugger::CSupermodelDebugger> Debugger;
#endif // SUPERMODEL_DEBUGGER
  std::string selectedInputSystem = s_runtime_config["InputSystem"].ValueAs<std::string>();
  for (char &c : selectedInputSystem)   // "NONE" (streaming server, P3) is usually written in capitals
    c = (char) tolower((unsigned char) c);

  // 11/23 main6 netlink phase 1 (HO-1, HO-5): a host node with NetlinkServe = 1 is played from its netlink client:
  // no local pads (input system NONE), no bot, the controls in the fixed STREAM layout the client sends. Runtime
  // only - the ini is not changed, so whatever the launcher wrote for the slot stays.
  if (s_runtime_config["NetlinkServe"].ValueAsDefault<int>(0) == 1)   // 11/24: 2 = a REMOTE slot, set up below as a STREAM slot
  {
    selectedInputSystem = "none";
    // 12/11 (owner: "the bots do not join" - LINKS 8, every slot NETLINK with BOT): AIPlayer stays as the launcher wrote
    // it - with BOT on the slot the bot plays until a netlink player connects (Model3.cpp SpkHumanHere), as on a STREAM slot
    static const char *const kNetlinkMap[][2] = {
      { "InputStart1", "JOY1_BUTTON8" }, { "InputCoin1", "JOY1_BUTTON7" }, { "InputShift", "JOY1_BUTTON1" },
      { "InputBeat", "JOY1_BUTTON3" }, { "InputCharge", "JOY1_BUTTON4" }, { "InputJump", "JOY1_BUTTON6" },
      { "InputJoyUp", "JOY1_POV1_UP" }, { "InputJoyDown", "JOY1_POV1_DOWN" }, { "InputJoyLeft", "JOY1_POV1_LEFT" },
      { "InputJoyRight", "JOY1_POV1_RIGHT" } };
    for (const auto &kv : kNetlinkMap)
      s_runtime_config.Set(kv[0], std::string(kv[1]));
    printf("[Netlink] Host node: input from the netlink client (input system NONE)%s\n",
           s_runtime_config["AIPlayer"].ValueAsDefault<bool>(false) ? ", a bot plays while no player is connected" : ", no bot");
  }
  // 11/24 (owner): the launcher no longer writes the controls; supermodel sets them for the node's role at run time
  // (the ini is not changed). A STREAM slot (Streaming = 1, not a netlink / satellite client): no local pads (input
  // system NONE, ESC only), the controls in the layout the stream client sends (what PonLuncher used to write).
  else if (s_runtime_config["Streaming"].ValueAsDefault<bool>(false) && !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false))
  {
    selectedInputSystem = "none";
    static const char *const kStreamMap[][2] = {
      { "InputStart1", "KEY_1,JOY1_BUTTON8" }, { "InputCoin1", "JOY1_BUTTON7" },
      { "InputJoyUp", "KEY_W,JOY1_YAXIS_NEG,JOY1_POV1_UP" }, { "InputJoyDown", "KEY_S,JOY1_YAXIS_POS,JOY1_POV1_DOWN" },
      { "InputJoyLeft", "KEY_A,JOY1_XAXIS_NEG,JOY1_POV1_LEFT" }, { "InputJoyRight", "KEY_D,JOY1_XAXIS_POS,JOY1_POV1_RIGHT" },
      { "InputShift", "JOY1_BUTTON1" }, { "InputBeat", "JOY1_BUTTON3" }, { "InputCharge", "JOY1_BUTTON4" },
      { "InputJump", "JOY1_BUTTON6" } };
    for (const auto &kv : kStreamMap)
      s_runtime_config.Set(kv[0], std::string(kv[1]));
    printf("[Stream] STREAM slot: input from the stream client only (input system NONE)\n");
  }
  else if (selectedInputSystem == "none")
    selectedInputSystem = "sdl";   // 11/24: NONE only means something on a STREAM / NETLINK slot (an old launcher's ini)

  s_sharedNode = s_runtime_config["SharedNode"].ValueAsDefault<int>(0);

  // 12/27 SoloLink = 2-8: this cabinet alone is a link, P2-P8 are bots. A real link (Network = 1) and a netlink / satellite
  // client go before it. Runtime only: the ini keeps what it has.
  {
    const int n = s_runtime_config["SoloLink"].ValueAsDefault<int>(0);
    soloLink = n >= 2 && n <= 8 && game.name == "spikeofe" && !s_runtime_config["Network"].ValueAs<bool>()
               && !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false);
    if (soloLink)
    {
      s_runtime_config.Set("Network", true);
      s_runtime_config.Set("SimulateNet", true);
      s_runtime_config.Set("Spikeout8Link", true);
      s_runtime_config.Set("Spikeout8Players", true);
    }
    else if (n >= 3 && n <= 8 && game.name == "spikeofe" && s_runtime_config["Network"].ValueAs<bool>()
             && s_runtime_config["SoloNodes"].ValueAsDefault<int>(0) >= 2 && s_runtime_config["SoloNodes"].ValueAsDefault<int>(0) < n
             && !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false))
    {
      s_runtime_config.Set("SimulateNet", true);
      // node 1 of a real link of SoloNodes cabinets, with bots behind them up to SoloLink (the host screen starts it so)
      printf("SoloLink: %d cabinets linked, bots up to %d.\n", s_runtime_config["SoloNodes"].ValueAsDefault<int>(0), n);
    }
    else
    {
      if (n)
        printf("SoloLink = %d is not used: %s.\n", n, game.name != "spikeofe" ? "Spikeout Final Edition only" : n < 2 || n > 8 ? "2 to 8" : "this cabinet is in a real link (Network = 1)");
      s_runtime_config.Set("SoloLink", 0);
    }
  }

  // 11/23 main6 netlink (R-4 / LB-3): a client connects before the game is loaded and plays with the host's game
  // settings (SpikeJr, EnemyKnockMul, PowerPCFrequency ...) over its own, or its world is another one. Runtime only.
  // Phase 2: both sides first know who they are (exe and ROM hashes); the host refuses another build or ROM set.
  {
    // 11/23 (owner): SatelliteConnect = the satellite outside the ring (a host node's NetlinkWatchPort) - the same wait
    std::string nl = s_runtime_config["NetlinkConnect"].ValueAsDefault<std::string>("");
    const std::string satConnect = s_runtime_config["SatelliteConnect"].ValueAsDefault<std::string>("");
    const bool satWatch = !satConnect.empty();
    if (satWatch)
      nl = satConnect;
    size_t colon = nl.rfind(':');
    bool nlClient = s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false) && !nl.empty() && colon != std::string::npos && colon > 0;
    if (nlClient || s_runtime_config["NetlinkServe"].ValueAsDefault<int>(0) || s_runtime_config["NetlinkWatchPort"].ValueAsDefault<int>(0) > 0)
    {
      std::vector<std::pair<const uint8_t *, size_t>> parts;
      for (const auto &r : rom_set.rom_by_region)
        parts.emplace_back(r.second.data.get(), r.second.size);
      if (nlClient)
        NetlinkTime("ROM loaded, hashing the exe and the ROM");
      NetlinkSetIdentity(game.name, parts, SBChars::g_pack.Id());
      if (nlClient)
        NetlinkTime("exe and ROM hashed");
    }
    if (nlClient)
    {
      printf("[Netlink] Client: waiting for the host's settings (%s)%s\n", nl.c_str(), satWatch ? " - satellite" : "");
      std::vector<std::pair<std::string, std::string>> kv;
      std::string why;
      NetlinkClientSetWatch(satWatch);   // (the satellite may start before the links: it waits up to 10 minutes)
      if (!NetlinkClientWaitSettings(nl.substr(0, colon), atoi(nl.c_str() + colon + 1), satWatch && !s_netlinkFromLobby ? 600000 : satWatch ? 60000 : s_netlinkFromLobby ? 30000 : 120000, kv, why))
      {
        ErrorLog("Netlink: cannot join the host %s: %s", nl.c_str(), why.c_str());
        NetlinkClientStop();
        if (s_netlinkFromLobby)
        {
          NetlinkReturnToLobby(why);   // 11/23 phase 3: back to the lobby, with why
          return 0;
        }
        return 1;
      }
      for (const auto &p : kv)
      {
        s_runtime_config.Set(p.first, p.second);
        InfoLog("Netlink: host setting %s = %s", p.first.c_str(), p.second.c_str());
      }
      s_runtime_config.Set("AIPlayer", 0);
      NetlinkTime("client: settings applied, loading the game");
    }
  }

  // P4 (2026-11-16, design 3.1): a streaming server's ports follow from its slot (LinkPlay 1..8):
  // base = 55000 + (slot - 1) * 4 -> input, session, video, audio. Other LinkPlay values (e.g. 9 for tests)
  // keep the ports written in the ini.
  {
    int linkplay = (int) s_runtime_config["LinkPlay"].ValueAsDefault<int64_t>(0);
    if (s_runtime_config["Streaming"].ValueAsDefault<bool>(false) && linkplay >= 1 && linkplay <= 8)
    {
      int base = StreamProto::SlotBasePort(linkplay);
      s_runtime_config.Set("XinputPort", base + StreamProto::PORT_INPUT);
      s_runtime_config.Set("HandshakePort", base + StreamProto::PORT_SESSION);
      s_runtime_config.Set("VideoPort", base + StreamProto::PORT_VIDEO);
      s_runtime_config.Set("AudioPort", base + StreamProto::PORT_AUDIO);
      printf("[Streaming] Slot %d: ports %d (input) %d (session) %d (video) %d (audio)\n", linkplay,
             base + StreamProto::PORT_INPUT, base + StreamProto::PORT_SESSION, base + StreamProto::PORT_VIDEO, base + StreamProto::PORT_AUDIO);
    }
  }

  aaValue = s_runtime_config["Supersampling"].ValueAs<int>();
  CRTcolors = (CRTcolor)s_runtime_config["CRTcolors"].ValueAs<int>();

  // Create a window
  xRes = 496;
  yRes = 384;
  // 11/24 (owner): a NETLINK slot (NetlinkServe, Streaming = 1 but no encoder - link data only) may be headless too;
  // a STREAM slot never (its picture is the stream)
  s_headless = s_runtime_config["Headless"].ValueAsDefault<bool>(false) &&
               (!s_runtime_config["Streaming"].ValueAsDefault<bool>(false) || s_runtime_config["NetlinkServe"].ValueAsDefault<int>(0) == 1);   // 11/24: not a REMOTE slot (2)
  g_skipTileDraw = s_headless;
  if (s_headless)
    printf("Headless: the window is hidden and nothing is drawn.\n");
  s_bootTime = s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false) || s_runtime_config["BootTimeLog"].ValueAsDefault<bool>(false);
  if (Result::OKAY != CreateGLScreen(s_runtime_config["New3DEngine"].ValueAs<bool>(), s_runtime_config["QuadRendering"].ValueAs<bool>(), "Supermodel", false, &xOffset, &yOffset, &xRes, &yRes, &totalXRes, &totalYRes, false, false))
  {
    exitCode = 1;
    goto Exit;
  }
  BOOT_TIME("window created");
  // 11/24 (owner): StartMinimized = 1 - a STREAM / NETLINK slot (Streaming = 1, not a netlink / satellite client) starts
  // with its window minimized. The stream is encoded from SuperAA's own image, so it goes on; the bitrate notice is drawn
  // by the client. Other nodes ignore it (their window is what is played / watched).
  if (!s_headless && s_runtime_config["StartMinimized"].ValueAsDefault<bool>(false) &&
      s_runtime_config["Streaming"].ValueAsDefault<bool>(false) && !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false))
  {
    SDL_MinimizeWindow(s_window);
    printf("StartMinimized: the window starts minimized.\n");
  }

  // --- After Launch: If streaming=true and linkplay is configured, start XInput listening ---
#ifdef SUPERMODEL_WIN32
  {
    bool streaming = s_runtime_config["Streaming"].ValueAsDefault<bool>(false);
    int linkplay = (int)s_runtime_config["LinkPlay"].ValueAsDefault<int64_t>(0);
    bool shouldPostFirebase = (linkplay >= 0 && linkplay <= 8) && streaming;   // P6: slots 1..8 (0 = old two-slot mode)

    // 11/29 (owner): an online slot starts only if the entry-ticket server says so (no answer = no)
    if (shouldPostFirebase && !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false) && !Ticket::HostAllowed())
    {
      ErrorLog("Could not check the Discord login with the entry-ticket server. The online slot cannot start now. Please try again later.");
      exitCode = 1;
      goto Exit;
    }
    if (shouldPostFirebase)
    {
        // P1 (11/16): the ViGEm virtual pad and the XInput listener were removed (remote input: P3/P4).
        // Only the UPnP port opening of the old StartListening() is kept.
        // 11/23 netlink: a NETLINK slot also opens TCP base + 2 and says "mode":"netlink" in Firebase
        const int nlServe = s_runtime_config["NetlinkServe"].ValueAsDefault<int>(0);
        const bool nlSlot = nlServe != 0;   // NETLINK (1) or REMOTE (2): TCP base + 2 too
        UPnPHelper::netlinkTcp = nlSlot;
        s_remoteSlotMgr.SetNetlink(nlServe == 1);
        s_remoteSlotMgr.SetRemote(nlServe == 2);   // 11/24: "mode":"auto"
        s_remoteSlotMgr.StartStreaming(linkplay);

        // メタデータ (gametitle, servername, timestamp, ip) のFirebase初回ポスト
        std::string romPath = cmd_line.rom_files[0];
        size_t sep = romPath.find_last_of("/\\");
        if (sep != std::string::npos)
            romPath = romPath.substr(sep + 1);
        size_t dot = romPath.find_last_of('.');
        if (dot != std::string::npos)
            romPath = romPath.substr(0, dot);
        std::string serverName = s_runtime_config["ServerName"].ValueAsDefault<std::string>("");
        // SV-18: the lobby shows a lock (only the fact, never the password)
        s_remoteSlotMgr.SetLocked(!s_runtime_config["StreamPassword"].ValueAsDefault<std::string>("").empty());
        s_remoteSlotMgr.StartFirebaseAsync(game.name, serverName);
    }
  }
#endif

  // 12/05 (owner): an online room takes spectators - the node that serves them (NetlinkWatchPort) opens the port and may
  // then be reached from the internet
  {
    const int watchPort = s_runtime_config["NetlinkWatchPort"].ValueAsDefault<int>(0);
    if (watchPort > 0 && s_runtime_config["NetlinkWatchOnline"].ValueAsDefault<bool>(false) &&
        s_runtime_config["StreamPassword"].ValueAsDefault<std::string>("").empty() &&
        !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false))
    {
      s_watchMapPort = watchPort;
      s_watchMapThread = std::thread([watchPort]() {
        if (!Ticket::Configured() || !Ticket::HostAllowed())
          return;
        std::string ip = FirebaseMatchingCpp::GetExternalIp();
        if (ip.empty())
          return;
        NetlinkWatchSetPublic(ip);
        UPnPHelper::MapTcp(watchPort, true);
      });
    }
  }

  // Create Crosshair
  s_crosshair = new CCrosshair(s_runtime_config);
  BOOT_TIME("crosshair start");
  if (s_crosshair->Init() != Result::OKAY)
  {
    ErrorLog("Unable to load bitmap crosshair texture\n");
    exitCode = 1;
    goto Exit;
  }

  // Create input system
  if (selectedInputSystem == "sdl")
    InputSystem = std::shared_ptr<CInputSystem>(new CSDLInputSystem(s_runtime_config, false));
  else if (selectedInputSystem == "sdlgamepad")
    InputSystem = std::shared_ptr<CInputSystem>(new CSDLInputSystem(s_runtime_config, true));
  else if (selectedInputSystem == "none")
    // Streaming server (P3, requirements IN-06/IN-07): ignore this PC's keyboard and pads (except ESCAPE);
    // the client's input arrives through CRemoteInputSystem::SetRemoteState().
    InputSystem = std::shared_ptr<CInputSystem>(new CRemoteInputSystem(s_runtime_config));
#ifdef SUPERMODEL_WIN32
  else if (selectedInputSystem == "dinput")
    InputSystem = std::shared_ptr<CInputSystem>(new CDirectInputSystem(s_runtime_config, s_window, false, false));
  else if (selectedInputSystem == "xinput")
    InputSystem = std::shared_ptr<CInputSystem>(new CDirectInputSystem(s_runtime_config, s_window, false, true));
  else if (selectedInputSystem == "rawinput")
    InputSystem = std::shared_ptr<CInputSystem>(new CDirectInputSystem(s_runtime_config, s_window, true, false));
#endif // SUPERMODEL_WIN32
  else
  {
    ErrorLog("Unknown input system: %s\n", selectedInputSystem.c_str());
    exitCode = 1;
    goto Exit;
  }

  // Create inputs from input system (configuring them if required)
  BOOT_TIME("inputs start");
  Inputs = new CInputs(InputSystem);
  if (!Inputs->Initialize())
  {
    ErrorLog("Unable to initalize inputs.\n");
    exitCode = 1;
    goto Exit;
  }
  // Netplay step 2 (Netplay/Netplay.h): who we are and the game's controls, for a host (NetplayHost = 1) and for a
  // seat's client (NetplayConnect = host[:port], NetplaySeat = 1 / 2). The client joins here, before the game is
  // made: the host's settings (CPU frequency and so on) go over ours.
  {
    const bool npHost = s_runtime_config["NetplayHost"].ValueAsDefault<bool>(false);
    const std::string npJoin = s_runtime_config["NetplayConnect"].ValueAsDefault<std::string>("");
    if (npHost || !npJoin.empty())
    {
      std::vector<std::pair<const uint8_t *, size_t>> parts;
      for (const auto &r : rom_set.rom_by_region)
        parts.emplace_back(r.second.data.get(), r.second.size);
      Netplay::SetIdentity(game.name, parts);
      Netplay::SetInputs(Inputs, game.inputs);
    }
    if (!npJoin.empty())
    {
      const size_t colon = npJoin.rfind(':');
      const std::string host = colon == std::string::npos ? npJoin : npJoin.substr(0, colon);
      const int port = colon == std::string::npos ? Netplay::kDefaultPort : atoi(npJoin.c_str() + colon + 1);
      const int seat = s_runtime_config["NetplaySeat"].ValueAsDefault<int>(1);
      std::string name = s_netplayRoom ? s_netplayRoomName : s_runtime_config["PlayerName"].ValueAsDefault<std::string>("player");
      if (name.empty())
        name = "player";
      std::vector<std::pair<std::string, std::string>> kv;
      std::string why;
      printf("[Netplay] Client: joining %s, %s\n", npJoin.c_str(), seat ? ("seat " + std::to_string(seat)).c_str() : "as a spectator");
      // a spectator over the internet: the host asks for an entry ticket (Discord login) for its nonce
      if (seat == 0)
        Netplay::ClientSetTicket([](const std::string &hostIp, uint32_t nonce, std::string &ticket, std::string &why) {
          std::string token, payload, sig;
          if (DiscordAuth::GetAccessToken(token) && !token.empty() && token.size() <= 256)
          {
            const Ticket::Fetch f = Ticket::Request(token, hostIp, StreamProto::kWatchTicketSlot, nonce, payload, sig);
            if (f != Ticket::Fetch::Ok)
            {
              why = f == Ticket::Fetch::LoginInvalid ? "your Discord login is no longer valid: log in again at the top of the lobby" :
                    f == Ticket::Fetch::NotMember ? "your Discord account is not a member of the server" :
                    "the entry-ticket server did not answer, please try again";
              return false;
            }
          }
          ticket = sig + payload;   // (nothing: not logged in - the host says so)
          return true;
        });
      // From the lobby: into the seat's room first (Discord entry ticket / room password), then the game data with
      // our session key. Without the lobby (a test): only from the host's own network.
      uint32_t roomKey = 0;
      bool joined = !s_netplayRoom || NetlinkRoomJoin(host, seat, name, s_netplayRoomPassword, roomKey, why);
      s_netplayRoomPassword.clear();
      joined = joined && Netplay::ClientConnect(host, port, seat, name, roomKey, 15000, kv, why);
      if (!joined)
      {
        ErrorLog("Netplay: cannot join the host %s: %s", npJoin.c_str(), why.c_str());
        s_netlinkLeave = why;   // (from the lobby: back there, with why)
        exitCode = s_netlinkFromLobby ? 0 : 1;
        goto Exit;
      }
      for (const auto &p : kv)
      {
        s_runtime_config.Set(p.first, p.second);
        InfoLog("Netplay: host setting %s = %s", p.first.c_str(), p.second.c_str());
      }
      s_netplayClient = true;
    }
  }
  if (!cmd_line.replay_play_file.empty())
  {
    InfoLog("Replay play: %s", cmd_line.replay_play_file.c_str());
    replayRequested = true;
    replayFile = cmd_line.replay_play_file;
  }

  // NOTE: fileConfig is passed so that the global section is used for input settings
  // and because this function may write out a new config file, which must preserve
  // all sections. We don't want to pollute the output with built-in defaults.
  if (ConfigureInputs(Inputs, &fileConfig, &s_runtime_config, game, cmd_line.config_inputs) != Result::OKAY)
  {
    exitCode = 1;
    goto Exit;
  }
  // 11/24 (owner): a bot node (Spikeout, AIPlayer = 1, not a STREAM / NETLINK slot or a netlink / satellite client)
  // ignores this PC's keyboard and pads for the game: every game control is unmapped at run time (the bot puts its own
  // presses into the inputs). The UI keys (ESC, save / load ...) stay. Not stored: the ini keeps its mapping.
  // 11/25 (owner): ini BotControl = 1 keeps them all (the ini's mapping: start, lever, buttons, save / load ...) - the local
  // presses then go in together with the bot's (Model3 ORs both into the inputs).
  if (game.name == "spikeofe" && s_runtime_config["AIPlayer"].ValueAsDefault<bool>(false) &&
      s_runtime_config["BotControl"].ValueAsDefault<bool>(false))
    InfoLog("Bot node, BotControl = 1: the local keyboard and pads work too.");
  else if (game.name == "spikeofe" && s_runtime_config["AIPlayer"].ValueAsDefault<bool>(false) &&
      !s_runtime_config["Streaming"].ValueAsDefault<bool>(false) && !s_runtime_config["NetlinkServe"].ValueAsDefault<int>(0) &&
      !s_runtime_config["SatelliteClone"].ValueAsDefault<bool>(false))
  {
    unsigned cleared = 0;
    for (unsigned i = 0; i < Inputs->Count(); i++)
    {
      std::shared_ptr<CInput> in = (*Inputs)[i];
      if (in && in->gameFlags != Game::INPUT_UI)
      {
        in->ClearMapping();
        cleared++;
      }
    }
    InfoLog("Bot node: %u game controls ignore the local keyboard and pads (UI keys kept).", cleared);
  }

  if (cmd_line.print_inputs)
  {
    Inputs->PrintInputs(NULL);
    InputSystem->PrintSettings();
  }

  if (!rom_specified)
    goto Exit;

  // Create outputs
  {
    std::string outputs = s_runtime_config["Outputs"].ValueAs<std::string>();
    if (outputs == "none")
      Outputs = NULL;
    else if (outputs == "net")
    {
      CNetOutputs* netOutputs = new CNetOutputs();
      if (s_runtime_config["OutputsWithLF"].ValueAs<bool>())
        netOutputs->SetFrameEnding(std::string("\r\n"));
      netOutputs->SetTcpPort(s_runtime_config["OutputsTCPPort"].ValueAs<unsigned int>());
      netOutputs->SetUdpBroadcastPort(s_runtime_config["OutputsUDPBroadcastPort"].ValueAs<unsigned int>());
      Outputs = (COutputs*)netOutputs;
    }
#ifdef SUPERMODEL_WIN32
    else if (outputs == "win")
      Outputs = new CWinOutputs();
#endif // SUPERMODEL_WIN32
    else
    {
      ErrorLog("Unknown outputs: %s\n", outputs.c_str());
      exitCode = 1;
      goto Exit;
    }
  }

  // Initialize outputs
  if (Outputs != NULL && !Outputs->Initialize())
  {
    ErrorLog("Unable to initialize outputs.\n");
    exitCode = 1;
    goto Exit;
  }

  // Network server: for the net board, and for the programs that connect to
  // the PRO-1000. If it cannot listen, emulation continues.
  if (game.platform == Game::PLATFORM_PRO1000 || (game.netboard_present && s_runtime_config["Network"].ValueAs<bool>() && !soloLink))
  {
    netServer = std::make_shared<CNetServer>(s_runtime_config["PortIn"].ValueAs<unsigned>(), "Supermodel " + SupermodelVersion() + " (" + game.name + ")");
    // 12/21: with the simulated net board, CSimNetBoard::Init starts it once its message handlers are there
    if (!(game.platform == Game::PLATFORM_MODEL3 && s_runtime_config["SimulateNet"].ValueAsDefault<bool>(true)))
      netServer->Start();
  }

  // Console input is created only when something reads it: the emulated
  // machine's serial console (PRO-1000) and/or the debugger
  {
    bool needConsoleInput = game.platform == Game::PLATFORM_PRO1000;
#ifdef SUPERMODEL_DEBUGGER
    needConsoleInput |= !cmd_line.disable_debugger;
#endif // SUPERMODEL_DEBUGGER
    if (needConsoleInput)
      consoleInput = std::make_unique<CConsoleInput>();
  }

  // Create emulator for the appropriate platform
#ifdef DEBUG
  if (!s_gfxStatePath.empty())
    Model3 = new CModel3GraphicsState(s_runtime_config, s_gfxStatePath);
  else
#endif
  if (game.platform == Game::PLATFORM_PRO1000)
    Model3 = new CPro1000(s_runtime_config, consoleInput ? consoleInput->CreateInput() : nullptr, netServer);
  else if (game.platform == Game::PLATFORM_MODEL1)
    Model3 = new CModel1(s_runtime_config, Inputs, Outputs, netServer);
  else if (game.platform == Game::PLATFORM_MODEL2)
    Model3 = new CModel2(s_runtime_config, Inputs, Outputs, netServer);
  else if (game.platform == Game::PLATFORM_SYSTEM32)
    Model3 = new CSystem32(s_runtime_config, Inputs, Outputs, netServer);
  else if (game.platform == Game::PLATFORM_NAMCOSYSTEM22)
    Model3 = new CNamcoSystem22(s_runtime_config, Inputs, Outputs, netServer);
  else
    Model3 = new CModel3(s_runtime_config, Inputs, Outputs, netServer);

#ifdef SUPERMODEL_DEBUGGER
  // Create Supermodel debugger unless debugging is disabled
  if (!cmd_line.disable_debugger)
  {
    Debugger = std::make_shared<Debugger::CSupermodelDebugger>(Model3, Inputs, logger);
    if (consoleInput)
      Debugger->AttachConsoleInput(consoleInput->CreateInput());
    // If -enter-debugger option was set force debugger to break straightaway
    if (cmd_line.enter_debugger)
      Debugger->ForceBreak(true);
  }
  // Fire up Supermodel with debugger
  exitCode = Supermodel(game, &rom_set, Model3, Inputs, Outputs, Debugger);
#else
  // Fire up Supermodel
  exitCode = Supermodel(game, &rom_set, Model3, Inputs, Outputs);
#endif // SUPERMODEL_DEBUGGER
  delete Model3;

Exit:
  netServer.reset();
#ifdef SUPERMODEL_WIN32
  // Shutdown RemoteSlotManager (closes UPnP ports, stops the Firebase heartbeat)
  s_remoteSlotMgr.Shutdown();
#endif
  if (s_watchMapThread.joinable())        // 12/05: the spectator port
  {
    s_watchMapThread.join();
    UPnPHelper::MapTcp(s_watchMapPort, false);
  }
  delete Inputs;
  delete Outputs;
  delete s_crosshair;
  SaveWindowPosToINI(!s_netlinkFromLobby);   // 11/17: before the window is gone. 12/05: a lobby join's window is placed in the middle; the folder's ini keeps the host node's place (12/25: only the size goes in)
  DestroyGLScreen();
  SDL_Quit();

  if (exitCode)
    InfoLog("Program terminated due to an error.");
  else
    InfoLog("Program terminated normally.");

  // 11/23 netlink phase 3: a game joined from the lobby goes back to the lobby (a new process, with why)
  if (s_netlinkFromLobby)
  {
    NetlinkClientStop();                  // (the net board has said BYE already; harmless twice)
    NetlinkReturnToLobby(s_netlinkLeave);
  }

  return exitCode;
}
