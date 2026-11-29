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

#include "TCPReceive.h"
#include "OSD/Logger.h"
#include "OSD/Thread.h"

#if defined(_DEBUG)
#include <cstdio>
#define DPRINTF DebugLog
#else
#define DPRINTF(a, ...)
#endif

#include <ws2tcpip.h> 

TCPReceive::TCPReceive(int port) :
	m_listenSocket(nullptr),
	m_receiveSocket(nullptr),
	m_socketSet(nullptr)
{
	SDLNet_Init();

	m_socketSet = SDLNet_AllocSocketSet(1);

	IPaddress ip;
	int result = SDLNet_ResolveHost(&ip, nullptr, port);

	if (result == 0) {
		m_listenSocket = SDLNet_TCP_Open(&ip);
		if (m_listenSocket) {
			m_running = true;
			m_listenThread = std::thread(&TCPReceive::ListenFunc, this);
		}
	}
}

TCPReceive::~TCPReceive()
{
	m_running = false;

	if (m_listenThread.joinable()) {
		m_listenThread.join();
	}

	if (m_listenSocket) {
		SDLNet_TCP_Close(m_listenSocket);
		m_listenSocket = nullptr;
	}

	if (m_receiveSocket) {
		SDLNet_TCP_Close(m_receiveSocket);
		m_receiveSocket = nullptr;
	}

	if (m_socketSet) {
		SDLNet_FreeSocketSet(m_socketSet);
		m_socketSet = nullptr;
	}

	SDLNet_Quit();
}

bool TCPReceive::CheckDataAvailable(int timeoutMS)
{
	if (!m_receiveSocket) {
		return false;
	}

	return SDLNet_CheckSockets(m_socketSet, timeoutMS) > 0;
}

std::vector<char>& TCPReceive::Receive()
{
	if (!m_receiveSocket) {
		DPRINTF("Can't receive because no socket.\n");
		m_recBuffer.clear();
		return m_recBuffer;
	}

	int size = 0;
	int result = SDLNet_TCP_Recv(m_receiveSocket, &size, sizeof(int));
	DPRINTF("Received %i bytes\n", result);
	if (result <= 0) {
		SDLNet_TCP_Close(m_receiveSocket);
		m_receiveSocket = nullptr;
	}

	// reserve our space
	m_recBuffer.resize(size);

	while (size) {

		result = SDLNet_TCP_Recv(m_receiveSocket, m_recBuffer.data() + (m_recBuffer.size() - size), size);
		DPRINTF("Received %i bytes\n", result);
		if (result <= 0) {
			SDLNet_TCP_Close(m_receiveSocket);
			m_receiveSocket = nullptr;
			break;
		}

		size -= result;
	}

	return m_recBuffer;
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

void TCPReceive::ListenFunc()
{
    while (m_running)
    {

        if (m_receiveSocket)
        {
            CThread::Sleep(100); 
            continue;
        }

        TCPsocket socket = SDLNet_TCP_Accept(m_listenSocket);

        if (socket)
        {
            bool ok = SetNoDelay(socket);
            printf("TCPReceive: TCP_NODELAY %s\n", ok ? "on" : "FAILED");
            fflush(stdout);

            m_receiveSocket = socket;
            SDLNet_AddSocket(m_socketSet, (SDLNet_GenericSocket)socket);
            DPRINTF("Accepted connection: Optimized with TCP_NODELAY\n");
        }
        else
        {
            CThread::Sleep(16);
        }
    }
}

bool TCPReceive::Connected()
{
	return (m_receiveSocket != 0);
}
