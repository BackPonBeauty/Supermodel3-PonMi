/**
 ** Supermodel
 ** A Sega Model 3 Arcade Emulator.
 ** Copyright 2011-2020 Bart Trzynadlowski, Nik Henson, Ian Curtis,
 **                     Harry Tuttle, and Spindizzi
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

#include "TCPSend.h"
#include "OSD/Logger.h"
#include <ws2tcpip.h>

#if defined(_DEBUG)
#include <stdio.h>
#define DPRINTF DebugLog
#else
#define DPRINTF(a, ...)
#endif

TCPSend::TCPSend(std::string &ip, int port) : m_ip(ip),
											  m_port(port),
											  m_socket(nullptr)
{
	SDLNet_Init();
}

TCPSend::~TCPSend()
{
	if (m_socket)
	{
		SDLNet_TCP_Close(m_socket);
		m_socket = nullptr;
	}

	SDLNet_Quit(); // unload lib (winsock dll for windows)
}

bool TCPSend::Send(const void *data, int length)
{
	// If we failed bail out
	if (!Connected())
	{
		DPRINTF("Not connected\n");
		return false;
	}

	DPRINTF("Sending %i bytes\n", length);

	int sent = SDLNet_TCP_Send(m_socket, &length, sizeof(int)); // pack the length at the start of transmission.

	if (!length)
		return true; // 0 sized packet will blow our connex

	sent = SDLNet_TCP_Send(m_socket, data, length);

	if (sent < length)
	{
		SDLNet_TCP_Close(m_socket);
		m_socket = nullptr;
	}

	return true;
}

bool TCPSend::Connected()
{
	return m_socket != 0;
}

// 11/29: TCP_NODELAY on the real socket. SDL_net keeps it private in
// struct _TCPsocket { int ready; SOCKET channel; ... } (SDL2_net 2.x), so
// *(SOCKET *)sock read 'ready' + padding, not the socket. Mirror the head of
// the struct, check it really is a stream socket, then set the option.
namespace {
	struct SdlTcpHead
	{
		int ready;
#ifdef _WIN32
		SOCKET channel;
#else
		int channel;
#endif
	};

	bool SetNoDelay(TCPsocket s)
	{
		if (!s)
			return false;
		auto ch = reinterpret_cast<SdlTcpHead *>(s)->channel;
		int type = 0;
#ifdef _WIN32
		int len = sizeof(type);
		if (getsockopt(ch, SOL_SOCKET, SO_TYPE, (char *)&type, &len) != 0 || type != SOCK_STREAM)
			return false;
		int one = 1;
		return setsockopt(ch, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one)) == 0;
#else
		socklen_t len = sizeof(type);
		if (getsockopt(ch, SOL_SOCKET, SO_TYPE, &type, &len) != 0 || type != SOCK_STREAM)
			return false;
		int one = 1;
		return setsockopt(ch, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)) == 0;
#endif
	}
}

bool TCPSend::Connect()
{
	IPaddress ip;
	int result = SDLNet_ResolveHost(&ip, m_ip.c_str(), m_port);

	if (result == 0)
	{
		m_socket = SDLNet_TCP_Open(&ip);

		if (m_socket)
		{
			bool ok = SetNoDelay(m_socket);
			printf("TCPSend: TCP_NODELAY %s\n", ok ? "on" : "FAILED");
			fflush(stdout);
		}
	}
	return Connected();
}
