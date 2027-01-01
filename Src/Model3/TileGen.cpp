/**
 ** Supermodel
 ** A Sega Model 3 Arcade Emulator.
 ** Copyright 2011-2012 Bart Trzynadlowski, Nik Henson 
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
 * TileGen.cpp
 * 
 * Implementation of the CTileGen class: 2D tile generator. Palette decoding 
 * and synchronization with the renderer (which may run in a separate thread)
 * are performed here as well. For a description of the tile generator
 * hardware, please refer to the 2D rendering engine source code.
 *
 * Palettes
 * --------
 *
 * Multiple copies of the 32K-color palette data are maintained. The first is
 * the raw data as written to the VRAM. Two copies are computed, one for layers
 * A/A' and the other for layers B/B'. These pairs of layers have independent 
 * color offset registers associated with them. The renderer uses these 
 * "computed" palettes.
 *
 * The computed palettes are updated whenever the real palette is modified, a
 * single color entry at a time. If the color register is modified, the entire
 * palette has to be recomputed accordingly.
 *
 * The read-only copy of the palette, which is generated for the renderer, only
 * stores the two computed palettes.
 *
 * TO-DO List:
 * -----------
 * - For consistency, the registers should probably be byte reversed (this is a
 *   little endian device), forcing the Model3 Read32/Write32 handlers to
 *   manually reverse the data. This keeps with the convention for VRAM.
 *   Need to finish ripping out code that no longer does anything. Removed a lot but there's still more.
 */

#include "SBTeam.h"
#include "SBTeamSig.h"
#include <vector>
#include "Model3/SBPack.h"
#include "DevEnv.h"
#include "TileGen.h"
#include "SBLetters.h"
#include "Graphics/AllyList.h"

#include <cstring>
#include <algorithm>
#include "Supermodel.h"

// Offsets of memory regions within TileGen memory pool
#define OFFSET_VRAM         0x000000	// VRAM and palette data
#define MEM_POOL_SIZE_RW    (0x120000)

#define MEMORY_POOL_SIZE	(MEM_POOL_SIZE_RW)


/******************************************************************************
 Save States
******************************************************************************/

void CTileGen::SaveState(CBlockFile *SaveState)
{
	SaveState->NewBlock("Tile Generator", __FILE__);
	SaveState->Write(m_vram, 0x120000); // Don't write out palette, read-only snapshots or dirty page arrays, just VRAM
	SaveState->Write(m_regs, sizeof(m_regs));
}

void CTileGen::LoadState(CBlockFile *SaveState)
{
	if (Result::OKAY != SaveState->FindBlock("Tile Generator"))
	{
		ErrorLog("Unable to load tile generator state. Save state file is corrupt.");
		return;
	}
	
	// Load memory one word at a time
	for (int i = 0; i < 0x120000; i += 4)
	{
		UINT32 data;
		SaveState->Read(&data, sizeof(data));
		WriteRAM32(i, data);
	}	
	SaveState->Read(m_regs, sizeof(m_regs));
	m_busFree = 0;
	m_busWritesDone = 0;

	m_colourOffsetRegs[0].Update(m_regs[0x40 / 4]);
	RecomputePalettes(0);	// layer 0 & 1
	m_colourOffsetRegs[1].Update(m_regs[0x44 / 4]);
	RecomputePalettes(1);	// layer 2 & 3

	// clear surfaces
	for (auto& s : m_drawSurface) {
		s->Clear();
	}

	// draw buffers
	for (int i = 0; i < 384; i++) {
		DrawLine(i);
	}

	SyncSnapshots();
}


/******************************************************************************
 Rendering
******************************************************************************/

void CTileGen::BeginVBlank(void)
{
/*
	printf("08: %X\n", regs[0x08/4]);
	printf("0C: %X\n", regs[0x0C/4]);
	printf("20: %X\n", regs[0x20/4]);
	printf("40: %X\n", regs[0x40/4]);
	printf("44: %X\n", regs[0x44/4]);
	printf("60: %08X\n", regs[0x60/4]);
	printf("64: %08X\n", regs[0x64/4]);
	printf("68: %08X\n", regs[0x68/4]);
	printf("6C: %08X\n", regs[0x6C/4]);
	printf("\n");
*/
#ifdef PONMI_DEV
	// 12/20 dev: a file tiledump.req in the working folder -> the tile RAM (VRAM 1 MB, palette 128 KB) and the registers
	// to tiledump_N.bin (the request file is removed)
	{
		static int s_n = 0, s_k = 0;
		if ((++s_k % 30) == 0)
		{
			FILE *rq = fopen("tiledump.req", "rb");
			if (rq)
			{
				fclose(rq);
				remove("tiledump.req");
				char nm[64];
				snprintf(nm, sizeof(nm), "tiledump_%d.bin", s_n++);
				FILE *fp = fopen(nm, "wb");
				if (fp)
				{
					fwrite(m_vramP, 1, 0x120000, fp);
					fwrite(m_regs, 4, 64, fp);
					fclose(fp);
					printf("tiledump: %s\n", nm);
				}
			}
		}
	}
#endif

// clear surfaces
	for (auto& s : m_drawSurface) {
		s->Clear();
	}
}

void CTileGen::EndVBlank(void)
{
}

UINT32 CTileGen::SyncSnapshots(void)
{

	// swap buffers
	for (int i = 0; i < 2; i++) {
		std::swap(m_drawSurface[i], m_drawSurfaceRO[i]);
	}

	Render2D->AttachDrawBuffers(m_drawSurfaceRO[0], m_drawSurfaceRO[1]);
	SyncPictures();
	
	return UINT32(0);
}

void CTileGen::BeginFrame(void)
{
	Render2D->BeginFrame();
}

void CTileGen::PreRenderFrame(void)
{
  Render2D->PreRenderFrame();
}

void CTileGen::RenderFrameBottom(void)
{
  Render2D->RenderFrameBottom();
}

// 2027-01-02: what the renderer needs to know of the 2D memory, read while the main board stands still (SyncSnapshots); it ran in
// RenderFrameTop, where the main board is already at the next frame with GPUMultiThreaded.
void CTileGen::SyncPictures(void)
{
  Render2D->CommitPictures();
  Render2D->SetTitleOffset(m_colourOffsetRegs[1].r / 255.0f, m_colourOffsetRegs[1].g / 255.0f, m_colourOffsetRegs[1].b / 255.0f);
  // 12/01 (owner): the gate before a game (layer 0, modes 07 08 / 07 09): it starts with the yellow SPIKEOUT FINAL EDITION
  // between the red plates, then the plates slide out. Column x 10 of layer 0: all drawn = the whole gate (starting on a red plate at line 0); else
  // the plates end where it turns see-through. Over once no plate is left at the top and the bottom.
  {
    bool on = false, full = false; int top = 0, bot = 384;
    if (m_gateMode && IsEnabled(0) && Above3D(0))   // 12/01 (owner, 2nd): stretched, title_gate.png is no longer used
    {
      auto opaque = [&](int y) { return LayerPixel(0, 10, y) >= 0x1000000; };
      while (top < 384 && opaque(top)) top++;
      full = top >= 384;                       // the whole column drawn = the whole gate (its yellow also flashes in from dark)
      if (!full)
        while (bot > top && opaque(bot - 1)) bot--;
      if (m_gateCanStart && top > 0)           // 12/01 (owner): from the closing (the plates coming in) - a red plate at line 0
      {
        const UINT32 m = LayerPixel(0, 10, 0);   // (line 0: 139,24,16)
        if ((m & 0xFF) > 60 && ((m >> 8) & 0xFF) < 60)
          m_gateLatch = true;
      }
      if (m_gateLatch && (full || top > 0 || bot < 384))
        on = true;
      else
        m_gateLatch = false;
    }
    else
      m_gateLatch = false;
    const bool gate = on;
    if (!on && m_a88 && IsEnabled(3) && Above3D(3))   // 12/01 (owner): the face over the clouds (stage 7 area 88) - stretched as the gate
    {
      on = true; full = true; top = 384; bot = 384;
    }
    // 12/01 (owner, plan 2): any top 2D (above the 3D) that fills the screen to its left and right edges = a whole-screen
    // picture -> stretched too. Columns x 1 and 494, every 8th line, any layer above the 3D: 95% drawn on both sides.
    // (The HUD leaves the edges see-through. A layer left out for our title picture is not counted.)
    if (!on)
    {
      int n[2] = { 0, 0 }, total = 0;
      for (int y = 0; y < 384; y += 8, total++)
        for (int side = 0; side < 2; side++)
        {
          const int x = side ? 494 : 1;
          for (int L = 0; L < 4; L++)
            if (IsEnabled(L) && Above3D(L) && !(L == 2 && m_titleSkipL2) && LayerPixel(L, x, y) >= 0x1000000)
            {
              n[side]++;
              break;
            }
        }
      if (n[0] * 100 >= total * 95 && n[1] * 100 >= total * 95)
      {
        on = true; full = true; top = 384; bot = 384;
      }
    }
    Render2D->SetGate(on, top, bot, full, gate);
    Render2D->SetGateOffset(m_colourOffsetRegs[0].r / 255.0f, m_colourOffsetRegs[0].g / 255.0f, m_colourOffsetRegs[0].b / 255.0f);
  }
}

void CTileGen::RenderFrameTop(void)
{
  Render2D->RenderFrameTop();
}

void CTileGen::LoadPictures(void)
{
  Render2D->LoadPictures();
}

void CTileGen::SatOverlay(bool inGame, const std::string &title, const std::string &ticker, const SatHud *hud)
{
	Render2D->RenderSatelliteOverlay(m_vramP, m_pal[0], inGame, title, ticker, hud);
}

void CTileGen::EnemyOverlay(const EnemyHud *hud, int x0)
{
	Render2D->RenderEnemyOverlay(m_vramP, m_pal[0], hud, x0);
}

void CTileGen::EndFrame(void)
{
	Render2D->EndFrame();
}

/******************************************************************************
 Tile and Palette RAM Bus Timing
******************************************************************************/

/*
 * Timing values
 * -------------
 *
 * Everything is measured in VRAM clocks and stored in 1/16 PowerPC cycles, so that it works out exactly (or very
 * nearly) for any PowerPC clock.
 *
 *   1 VRAM clock = 1 / 32 MHz = 31.25 ns
 *   1 pixel      = 2 VRAM clocks (16 MHz pixel clock) = 62.5 ns
 *   1 line       = 656 pixels (512 generated, of which 496 are visible, plus 144 with no fetching) = 41 us
 *
 * The values, and what they are in PowerPC cycles at 100 MHz (Step 1.5) for reference:
 *
 *   Write busy time    2.5 pixels =  5 VRAM clocks = 156 ns  (~16 PowerPC cycles)
 *     How long a posted write keeps the tile generator busy. Back-to-back stores (e.g. clearing the name tables)
 *     go at this rate. Measured: Scud Race Plus's Test menu clears 8,311 words at the start of vertical blanking
 *     and still shows its top lines of text on real hardware, which needs about 3.2 pixels or less per write.
 *
 *   Write complete     6.3 pixels = 12.6 VRAM clocks = 394 ns  (~39 PowerPC cycles)
 *     How long until a write has actually landed in tile RAM or palette RAM. A read over the bus has to wait for
 *     this, so loops that copy from CROM (every upload in Scud Race) are limited to one write per 6.3 pixels,
 *     about 104 writes per line during vertical blanking. Measured: the corrupted frames on Scud Race Plus's car
 *     select and "decided like this" screens match real hardware at this rate.
 *
 *   Fetch slot         16 pixels = 32 VRAM clocks = 1 us  (~100 PowerPC cycles)
 *     During the 512 generated pixels of an active line the tile generator uses tile RAM to fetch tiles and only
 *     leaves one 4-clock slot per tile pair (16 pixels) for the PowerPC: 32 slots per line. With ~23 more writes
 *     in the 144 pixels without fetching, copies from CROM average ~55 tile RAM writes per active line. Palette
 *     RAM is not affected by the fetch.
 */
void CTileGen::SetCPUClock(unsigned hz)
{
	m_busClock = (hz + 1000000) / 2000000;			// one VRAM clock in 1/16 PowerPC cycles: 16 * hz / 32 MHz
	if (m_busClock == 0)
		m_busClock = 1;
	m_busIssue = 5 * m_busClock;					// write busy time: 2.5 pixels = 5 VRAM clocks
	m_busComplete = (63 * m_busClock + 2) / 5;		// write complete: 6.3 pixels = 12.6 VRAM clocks
}

void CTileGen::BeginBusLine(UINT64 cpuCycle)
{
	m_busLineStart = cpuCycle * 16;
	m_busFetching = true;
}

void CTileGen::BeginBusBlanking(void)
{
	m_busFetching = false;
}

int CTileGen::BusAccessCycles(UINT64 cpuCycle, bool write, bool tileRAM)
{
	const UINT64 clk = m_busClock;
	const UINT64 now = cpuCycle * 16;
	UINT64 start = std::max(now, m_busFree);	// after the previous access

	bool fetchSlot = false;
	if (tileRAM && m_busFetching)
	{
		// Each active line the tile generator fetches 32 tile pairs (512 pixels, of which 496 are visible) at 32
		// clocks each, and the PowerPC gets the last 4 clocks of each pair. The rest of the line (144 pixels) is
		// free.
		const UINT64 pair = 32 * clk;							// one tile pair: 16 pixels = 32 VRAM clocks
		const UINT64 fetchEnd = m_busLineStart + 32 * pair;		// 32 tile pairs: 512 pixels
		if (start < fetchEnd)
		{
			const UINT64 firstSlot = m_busLineStart + 28 * clk;	// the PowerPC slot is the last 4 clocks of each pair
			UINT64 slot = start <= firstSlot ? firstSlot : firstSlot + ((start - firstSlot + pair - 1) / pair) * pair;
			start = std::min(slot, fetchEnd);
			fetchSlot = start < fetchEnd;
		}
	}

	// Writes are posted: the chip is only busy briefly (or for the 4-clock fetch slot), but the write completes
	// later. Over an active line, copies from CROM average ~55 tile RAM writes: 32 slots during the fetch plus ~23
	// in the remaining 144 pixels.
	m_busFree = start + (fetchSlot ? 4 * clk : m_busIssue);
	const UINT64 complete = start + m_busComplete;
	m_busWritesDone = std::max(m_busWritesDone, complete);

	// A write only waits until the chip takes it. A read waits for its data and for earlier writes to complete.
	const UINT64 waitUntil = write ? start : std::max(complete, m_busWritesDone);
	return waitUntil > now ? (int)((waitUntil - now + 15) / 16) : 0;
}

int CTileGen::BusReadCycles(UINT64 cpuCycle)
{
	// A read over the bus cannot overtake posted tile generator writes, so it waits for the last one to complete
	const UINT64 now = cpuCycle * 16;
	return m_busWritesDone > now ? (int)((m_busWritesDone - now + 15) / 16) : 0;
}


/******************************************************************************
 Emulation Functions
******************************************************************************/

UINT32 CTileGen::ReadRAM32(unsigned addr) const
{
	return *(UINT32 *) &m_vram[addr];
}

void CTileGen::WriteRAM32(unsigned addr, UINT32 data)
{
	*(UINT32 *) &m_vram[addr] = data;

	if (addr >= 0x100000) {

		addr -= 0x100000;
		unsigned color = addr / 4;	// color index

		// Both palettes will be modified simultaneously
		WritePalette(0, color, data);
		WritePalette(1, color, data);
	}
}

//TODO: 8- and 16-bit handlers have not been thoroughly tested
uint8_t CTileGen::ReadRAM8(unsigned addr) const
{
  return m_vram[addr];
}

void CTileGen::WriteRAM8(unsigned addr, uint8_t data)
{
  uint32_t tmp = ReadRAM32(addr & ~3);
  uint32_t shift = (addr & 3) * 8;
  uint32_t mask = 0xff << shift;
  tmp &= ~mask;
  tmp |= uint32_t(data) << shift;
  WriteRAM32(addr & ~3, tmp);
}

// Star Wars Trilogy uses this
uint16_t CTileGen::ReadRAM16(unsigned addr) const
{
  return *((uint16_t *) &m_vram[addr]);
}

void CTileGen::WriteRAM16(unsigned addr, uint16_t data)
{
  uint32_t tmp = ReadRAM32(addr & ~1);
  uint32_t shift = (addr & 1) * 16;
  uint32_t mask = 0xffff << shift;
  tmp &= ~mask;
  tmp |= uint32_t(data) << shift;
  WriteRAM32(addr & ~1, tmp);
}

UINT32 CTileGen::ReadRegister(unsigned reg) const
{
  reg &= 0xFF;
  return m_regs[reg/4];
}

void CTileGen::WriteRegister(unsigned reg, UINT32 data)
{
	reg &= 0xFF;

	switch (reg)
	{
	case 0x00:
	case 0x08:
	case 0x0C:
		//end of frame
	case 0x20:
	case 0x60:
	case 0x64:
	case 0x68:
	case 0x6C:
		break;
	case 0x40:	// layer A/A' color offset
		if (m_regs[reg / 4] != data) {
			m_colourOffsetRegs[0].Update(data);
			RecomputePalettes(0);
		}
		break;
	case 0x44:	// layer B/B' color offset
		if (m_regs[reg / 4] != data) {
			m_colourOffsetRegs[1].Update(data);
			RecomputePalettes(1);
		}
		break;
	case 0x10:	// IRQ acknowledge
		IRQ->Deassert(data&0xFF);
		// MAME believes only lower 4 bits should be cleared
		//IRQ->Deassert(data & 0x0F);
		break;
	default:
		DebugLog("Tile Generator reg %02X = %08X\n", reg, data);
		//printf("%02X = %08X\n", reg, data);
		break;
	}

	// Modify register
	m_regs[reg/4] = data;
}

void CTileGen::Reset(void)
{
	unsigned memSize = (m_gpuMultiThreaded ? MEMORY_POOL_SIZE : MEM_POOL_SIZE_RW);
	memset(memoryPool, 0, memSize);
	memset(m_regs, 0, sizeof(m_regs));
	m_busFree = 0;
	m_busWritesDone = 0;
	m_busFetching = false;

	DebugLog("Tile Generator reset\n");
}


/******************************************************************************
 Configuration, Initialization, and Shutdown
******************************************************************************/

void CTileGen::AttachRenderer(CRender2D *Render2DPtr)
{
	Render2D = Render2DPtr;

	Render2D->AttachVRAM(m_vram);
	Render2D->AttachRegisters(m_regs);

	DebugLog("Tile Generator attached a Render2D object\n");
}

Result CTileGen::Init(IIRQController *IRQObjectPtr)
{
	unsigned memSize   = (m_gpuMultiThreaded ? MEMORY_POOL_SIZE : MEM_POOL_SIZE_RW);
	float	 memSizeMB = (float)memSize/(float)0x100000;
	
	// Allocate all memory for all TileGen RAM regions
	memoryPool = new(std::nothrow) UINT8[memSize];
	if (NULL == memoryPool)
		return ErrorLog("Insufficient memory for tile generator object (needs %1.1f MB).", memSizeMB);
	
	// Set up main pointers
	m_vram	= (UINT8 *) &memoryPool[OFFSET_VRAM];
	m_vramP	= (UINT32*)m_vram;
	m_palP	= m_vramP + 0x40000;

	// Hook up the IRQ controller
	IRQ = IRQObjectPtr;
	
	DebugLog("Initialized Tile Generator (allocated %1.1f MB and connected to IRQ controller)\n", memSizeMB);
	return Result::OKAY;
}

CTileGen::CTileGen(const Util::Config::Node& config)
	: //m_config(config),
	m_gpuMultiThreaded(config["GPUMultiThreaded"].ValueAs<bool>()),
	IRQ(nullptr),
	Render2D(nullptr),
	memoryPool(nullptr),
	m_vram(nullptr),
	m_vramP(nullptr),
	m_palP(nullptr),
	m_pal{nullptr},
	m_regs{}
{
	for (auto& s : m_drawSurface) {
		s = std::make_shared<TileGenBuffer>();
	}

	for (auto& s : m_drawSurfaceRO) {
		s = std::make_shared<TileGenBuffer>();
	}

	for (auto& p : m_pal) {
		p = new UINT32[0x8000];
		memset(p, 0, 0x8000 * sizeof(UINT32));
	}

	DebugLog("Built Tile Generator\n");
}

CTileGen::~CTileGen(void)
{
	// Dump tile generator RAM
#if 0
	FILE *fp;
	fp = fopen("tileram", "wb");
	if (NULL != fp)
	{
		fwrite(memoryPool, sizeof(UINT8), 0x120000, fp);
		fclose(fp);
		printf("dumped %s\n", "tileram");
	}
	else
		printf("unable to dump %s\n", "tileram");
#endif
		
	IRQ = nullptr;
	delete [] memoryPool;
	memoryPool = nullptr;

	m_vram	= nullptr;	// all allocated in mem pool
	m_vramP	= nullptr;
	m_palP	= nullptr;

	for (auto& p : m_pal) {
		delete[] p;
		p = nullptr;
	}
	
	DebugLog("Destroyed Tile Generator\n");
}

bool CTileGen::IsEnabled(int layerNumber) const
{
	return (m_regs[0x60 / 4 + layerNumber] & 0x80000000) > 0;
}

bool CTileGen::Above3D(int layerNumber) const
{
	return (m_regs[0x20 / 4] >> (8 + layerNumber)) & 0x1;
}

bool CTileGen::Is4Bit(int layerNumber) const
{
	return (m_regs[0x20 / 4] & (1 << (12 + layerNumber))) != 0;
}

int CTileGen::GetYScroll(int layerNumber) const
{
	return (m_regs[0x60 / 4 + layerNumber] >> 16) & 0x1FF;
}

int CTileGen::GetXScroll(int layerNumber) const
{
	return m_regs[0x60 / 4 + layerNumber] & 0x3FF;
}

bool CTileGen::LineScrollMode(int layerNumber) const
{
	return (m_regs[0x60 / 4 + layerNumber] & 0x8000) != 0;
}

int CTileGen::GetLineScroll(int layerNumber, int yCoord) const
{
	int index = ((0xF6000 + (layerNumber * 0x400)) / 4) + (yCoord / 2);
	int shift = (1 - (yCoord % 2)) * 16;

	return (m_vramP[index] >> shift) & 0xFFFFu;
}

int CTileGen::GetTilePairNumber(int xCoord, int yCoord, int xScroll, int yScroll) const
{
	int xIndex = ((xCoord + xScroll) / 16) & 0x1F;
	int yIndex = ((yCoord + yScroll) / 8) & 0x3F;

	return (yIndex * 32) + xIndex;
}

int CTileGen::GetTileData(int layerNum, int tilePairNumber) const
{
	int addressBase = (0xF8000 + (layerNum * 0x2000)) / 4;
	return m_vramP[addressBase + tilePairNumber];
}

int CTileGen::GetVFine(int yCoord, int yScroll) const
{
	return (yCoord + yScroll) & 7;
}

int CTileGen::GetHFine(int xCoord, int xScroll) const
{
	return (xCoord + xScroll) & 15;
}

int CTileGen::GetLineMask(int layerNumber, int yCoord) const
{
	auto shift = (layerNumber < 2) ? 16u : 0u;
	int index = (0xF7000 / 4) + yCoord;

	return ((m_vramP[index] >> shift) & 0xFFFFu);
}

int CTileGen::GetPixelMask(int lineMask, int xCoord) const
{
	int maskTest = 1 << (15 - (xCoord / 32));

	return (lineMask & maskTest) != 0;		// zero means alt layer
}

UINT32 CTileGen::GetColour32(int layer, UINT32 data) const
{
	int a = (((data >> 15) +1) & 1) * 255;
	int b = ((((data >> 10) & 0x1F) * 255) / 31) & a;
	int g = ((((data >> 5 ) & 0x1F) * 255) / 31) & a;
	int r = (((data & 0x1F)         * 255) / 31) & a;

	auto rr = m_colourOffsetRegs[layer].r + r;
	auto gg = m_colourOffsetRegs[layer].g + g;
	auto bb = m_colourOffsetRegs[layer].b + b;

	//std::clamp is embarassingly slow in debug mode .. 

	if (rr > 255)		rr = 255;
	else if (rr < 0)	rr = 0;

	if (gg > 255)		gg = 255;
	else if (gg < 0)	gg = 0;

	if (bb > 255)		bb = 255;
	else if (bb < 0)	bb = 0;

	return (a << 24) | (bb << 16) | (gg << 8) | rr;
}

void CTileGen::Draw4BitTilePair(int tileData, int hStart, int hEnd, int vFine, UINT32* const lineBuffer, const UINT32* const pal, int& x) const
{
	// Tile pattern offset: each tile occupies 32 bytes when using 4-bit pixels (offset of tile pattern within VRAM)
	int patternOffset[2];

	patternOffset[0] = (((tileData >> 16) & 0x3FFF) << 1) | ((tileData >> 31) & 1);
	patternOffset[0] *= 32;
	patternOffset[0] /= 4;

	patternOffset[1] = ((tileData & 0x3FFF) << 1) | ((tileData >> 15) & 1);
	patternOffset[1] *= 32;
	patternOffset[1] /= 4;

	// Upper color bits; the lower 4 bits come from the tile pattern
	int paletteIndex[] = { (tileData >> 16) & 0x7FF0, tileData & 0x7FF0 };

	uint32_t patterns[] = { m_vramP[patternOffset[0] + vFine], m_vramP[patternOffset[1] + vFine] };

	for (int i = hStart; i < hEnd; i++, x++) {
		auto pattern = patterns[i / 8];		// first 8 pixels use pattern 1, next 8 pattern 2
		auto p = (pattern >> ((7 - (i % 8)) * 4)) & 0xFu;
		auto colour32 = pal[paletteIndex[i / 8] | p];

		if (colour32 >= 0x1000000) {		// if not transparent write pixel colour
			lineBuffer[x] = colour32;
		}
	}
}

/*
    the code above looks hard to understand but unrolled looks something like this
	each line decodes 1 pixel (8 pixels make 1 tile)

	pattern = vram[tileOffset + tileLine];
	*colour16++ = pal[ paletteIndex | ((pattern >> 28) & 0xF) ];
	*colour16++ = pal[ paletteIndex | ((pattern >> 24) & 0xF) ];
	*colour16++ = pal[ paletteIndex | ((pattern >> 20) & 0xF) ];
	*colour16++ = pal[ paletteIndex | ((pattern >> 16) & 0xF) ];
	*colour16++ = pal[ paletteIndex | ((pattern >> 12) & 0xF) ];
	*colour16++ = pal[ paletteIndex | ((pattern >> 8)  & 0xF) ];
	*colour16++ = pal[ paletteIndex | ((pattern >> 4)  & 0xF) ];
	*colour16++ = pal[ paletteIndex | ((pattern >> 0)  & 0xF) ];
*/

// 12/20 (owner: the HUD's name and face of the Spikers Battle characters): the player's face is 4 x 5 8-bit tiles on
// layer 0 (32 x 40), 0x3300 + body x 4 + row x 0x10 + column (body 0 Spike, 1 White, 2 Linda, 3 Tenshin), and the name
// 2 rows of letter tiles (kName: 7 wide, Tenshin 9; White's shares tiles with the others' names). While g_sbHudChar >= 0
// (the own player is a Spikers Battle character on that body) they are drawn from partover/hud_face_N.rgba (32 x 40) and
// hud_name_N.rgba (56 x 16, Tenshin 72 x 16) (raw RGBA; alpha 0 = clear).
extern bool g_sbChars;
extern volatile int g_sbHudChar;
extern volatile int g_sbHudNameBase, g_sbHudFaceBase;	// 12/21: the pictures' places now (0x3500 / 0x3300 above in stage 1)
static const UINT16 kName[4][2][9] = {
		{ { 0x3501, 0x3502, 0x3503, 0x3504, 0x3505, 0x3506, 0x3507 }, { 0x3508, 0x3509, 0x350A, 0x350B, 0x350C, 0x350D, 0x350E } },
		{ { 0x350F, 0x352F, 0x3530, 0x3531, 0x3532, 0x3533, 0x3507 }, { 0x3534, 0x3535, 0x350A, 0x3536, 0x3537, 0x3538, 0x350E } },
		{ { 0x350F, 0x3510, 0x3511, 0x3512, 0x3513, 0x3514, 0x3515 }, { 0x3516, 0x3517, 0x3518, 0x3519, 0x351A, 0x351B, 0x351C } },
		{ { 0x351D, 0x351E, 0x351F, 0x3520, 0x3521, 0x3522, 0x3523, 0x3524, 0x3525 },
		  { 0x3526, 0x3527, 0x3528, 0x3529, 0x352A, 0x352B, 0x352C, 0x352D, 0x352E } } };
// 12/21: the team list's names (Model3.cpp SBListName): 0x3E00 + body x 0x40 + row x 9 + column
int SBHudNameTile(int body, int tile)
{
	for (int r = 0; r < 2; r++)
		for (int c = 0; c < (body == 3 ? 9 : 7); c++)
			if (kName[body][r][c] == tile) return r * 9 + c;
	return -1;
}
volatile bool g_sbListOn = false;	// 12/22: the own cabinet is in a game (Model3.cpp); the list's and gauge's tiles stand in layer 0 then only - other screens have pictures of their own under these numbers (GAME SELECT)
static bool s_listLayer = false;
extern volatile int g_sbListChr[8];	// 12/29 (Model3.cpp)
static const UINT32 *SBHudRow(int tile, int vFine)
{
	// 12/22 (owner: the link list bottom right, the new four too): the list's own tile numbers - 0x3E00 + n x 0x40 (n 0-3: name
	// row x 9 + column, face 0x20 + k) and 0x3F40 + (n - 4) x 0x30 (n 4-7: name 0..0x11, face 0x12 + k); 0x3F00-0x3F3F the game's letters
	// 12/22 (12 characters): 0x3E00 + n x 0x26, name 0..0x11, face 0x12..0x25; 0x3FC8-0x3FFF the game's letters
	const bool list = s_listLayer && tile >= 0x3E00 && tile < 0x3FC8;
	const int lo = !list ? 0 : (tile - 0x3E00) % 0x26, lf = 0x12;
	const int n = !list ? (int) g_sbHudChar : (tile - 0x3E00) / 0x26 < 8 ? (int) g_sbListChr[(tile - 0x3E00) / 0x26] : -1;	// 12/22 (owner: the new four's names on the HUD): 4-7 = the third set (partover/hud_*_4..7), body n & 3
	if (n < 0 || n > 15 || !g_sbListOn)	// (the own HUD too: in a game only, GAME SELECT had bits of it at the top)
		return nullptr;
	const int bd = n & 3, nw = bd == 3 ? 9 : 7;
	const int fb = g_sbHudFaceBase + bd * 4, let = tile - g_sbHudNameBase;
	const bool face = tile >= fb && tile <= fb + 0x43 && ((tile - fb) & 0xF) <= 3;
	int nr = -1, nc = -1;
	// 12/22: 0x3E00 + n x 0x40 + 0x20 + row x 4 + column = the face (the gauge top right, Model3.cpp SBPanelName)
	const bool lface = list && lo >= lf;
	if (lface) { const int k = lo - lf; if (k >= 20) return nullptr; }
	else if (list) { nr = lo / 9; nc = lo % 9; if (nr > 1 || nc >= nw) return nullptr; }
	else if (!face && let >= 0x01 && let <= 0x38)
		for (int r = 0; r < 2 && nr < 0; r++)
			for (int c = 0; c < nw; c++)
				if (kName[bd][r][c] == 0x3500 + let) { nr = r; nc = c; break; }
	if (!face && !lface && nr < 0)
		return nullptr;
	static UINT32 s_face[16][32 * 40], s_name[16][72 * 16];
	static int s_state[16] = {}; static bool s_noFace = false;	// Junior has the game's own face
	if (s_state[n] == 0)
	{
		char fn[64];
		bool ok = true;
		snprintf(fn, sizeof(fn), "partover/hud_face_%d.rgba", n);
		if (Pak::Stream *f = SBFile(fn)) { ok &= fread(s_face[n], 4, 32 * 40, f) == 32 * 40; fclose(f); } else if (n == 12) s_noFace = true; else ok = false;
		snprintf(fn, sizeof(fn), "partover/hud_name_%d.rgba", n);
		if (Pak::Stream *f = SBFile(fn)) { ok &= fread(s_name[n], 4, nw * 8 * 16, f) == (size_t) (nw * 8 * 16); fclose(f); }
		else if (n == 12 || n == 15)	// 12/29: Junior, Akemi: ours
			for (int y = 0; y < 16; y++) for (int x = 0; x < nw * 8; x++)
			{
				const float d = SBChars::LetterDistance(n == 15 ? "AKEMI" : "JUNIOR", (x + 0.5f - 6.5f) / 7.0f, (y + 0.5f - 4.5f) / 7.0f) * 7.0f;
				s_name[n][y * nw * 8 + x] = d < 0.85f ? 0xFFF0E8F8u : d < 1.9f ? 0xFF000000u : 0;
			}
		else ok = false;
		s_state[n] = ok ? 1 : -1;
		printf("SB HUD %d: %s (tile %04X)\n", n, ok ? "loaded" : "missing", tile);
	}
	if (s_state[n] < 0 || (n == 12 && s_noFace && (face || lface)))
		return nullptr;
	if (lface)
	{
		const int k = lo - lf;
		return &s_face[n][((k >> 2) * 8 + vFine) * 32 + (k & 3) * 8];
	}
	if (face)
	{
		const int r = (tile - fb) >> 4, c = (tile - fb) & 0xF;
		return &s_face[n][(r * 8 + vFine) * 32 + c * 8];
	}
	return &s_name[n][(nr * 8 + vFine) * (nw * 8) + nc * 8];
}
// 12/21 (owner: the faces and the names of the first character select too): layer 3 of that screen, by place. The four faces are 15 x 17
// tiles (columns 3 / 18, rows 8 / 25: Spike, Linda / Tenshin, White) in three versions told by the first tile: grey, in colour (selected)
// and negative (the flash at the pick). The name is 25 x 4 tiles; between two names the game shows its tiles in disorder, ours follow them.
// partover/sel_face_N.rgba (120 x 136), sel_name_N.a8 (200 x 32, 255 = black)
extern volatile int g_sbSelect;
static const UINT16 s_selNames[4][100] = {	// the settled name (25 x 4 tiles, columns 36-60, rows 37-40 of layer 3): Spike, White, Linda, Tenshin
	{ 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x7C81, 0x7C82, 0x7C83, 0x7C84, 0x7C85, 0x7C83, 0x7C86, 0x7C87, 0x7C88, 0x7C89, 0x7C80, 0x7C8A, 0x7C8B, 0x7C83, 0x7C8C, 0x7C8D, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x7C8E, 0x7C8F, 0x7C90, 0x7C91, 0x7C92, 0x7C93, 0x7C94, 0x7C95, 0x7C96, 0x7C97, 0x7C98, 0x7C99, 0x7C9A, 0x7C9B, 0x7C9C, 0x7C9D, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x7C9E, 0x7C9F, 0x7CA0, 0x7CA1, 0x7CA2, 0x7CA3, 0x7CA4, 0x7CA5, 0x7CA6, 0x7CA7, 0x7CA8, 0x7CA9, 0x7CAA, 0x7CAB, 0x7CAC, 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x7CAD, 0x7CAE, 0x7CAF, 0x7CB0, 0x7CB1, 0x7C80, 0x7CB2, 0x7CB3, 0x7CB4, 0x7CB5, 0x7CB6, 0x7CB7, 0x7CB8, 0x7CB9, 0x7CBA, 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98 },
	{ 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x7CBB, 0x7CBC, 0x7CBD, 0x7CBE, 0x7CBF, 0x7CC0, 0x7CC1, 0x7CC2, 0x7CC3, 0x7CC4, 0x7CC5, 0x7CC5, 0x7CC6, 0x7CC7, 0x7CC5, 0x7CC8, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x7CC9, 0x7CCA, 0x7CCB, 0x7CCC, 0x7CCD, 0x7CCE, 0x7CCF, 0x7CD0, 0x7CD1, 0x7CD2, 0x7CD3, 0x7CD4, 0x7CD5, 0x7CD6, 0x7CD7, 0x7CD8, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x7C80, 0x7CD9, 0x7CDA, 0x7CDB, 0x7CDC, 0x7CDD, 0x7CDE, 0x7CDF, 0x7CE0, 0x7CE1, 0x7CE2, 0x7CE3, 0x7CE4, 0x7CE5, 0x7CE6, 0x7CE7, 0x7CE8, 0x7CE9, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x7C80, 0x7CEA, 0x7CEB, 0x7CEC, 0x7CED, 0x7CEE, 0x7CEF, 0x7CF0, 0x7CF1, 0x7CF2, 0x7CF3, 0x7CF4, 0x7CF5, 0x7CF6, 0x7CF7, 0x7CF8, 0x7CF9, 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98 },
	{ 0x7C80, 0x7C80, 0x7C80, 0x7C80, 0x48CE, 0x48CF, 0x7C80, 0x48D0, 0x48D1, 0x48D2, 0x7C80, 0x48D3, 0x48D4, 0x48D5, 0x48D6, 0x48D7, 0x48D8, 0x48D9, 0x48DA, 0x48DB, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x7C80, 0x48DC, 0x48DD, 0x7C80, 0x7CE3, 0x48DE, 0x48DF, 0x48E0, 0x48E1, 0x48E2, 0x48E3, 0x48E4, 0x48E5, 0x48E6, 0x48E7, 0x48E8, 0x48E9, 0x48EA, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x48EB, 0x48EC, 0x48ED, 0x7C80, 0x48EE, 0x48EF, 0x48F0, 0x48F1, 0x48F2, 0x48F3, 0x48F4, 0x48F5, 0x48F6, 0x48F7, 0x48F8, 0x48F9, 0x48FA, 0x48FB, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98, 0x7C80, 0x7C80, 0x48FC, 0x48FD, 0x48FE, 0x48FF, 0x0900, 0x0901, 0x0902, 0x0903, 0x0904, 0x0905, 0x0906, 0x0907, 0x0908, 0x0909, 0x090A, 0x7C80, 0x090B, 0x090C, 0x7C80, 0x7C80, 0x7C80, 0x6C98, 0x6C98 },
	{ 0x7CFA, 0x7CFB, 0x7CFC, 0x7CFC, 0x7CFD, 0x7CFC, 0x7CFE, 0x7CFF, 0x4880, 0x7C80, 0x4881, 0x4882, 0x7CFC, 0x4883, 0x4884, 0x7C80, 0x4885, 0x4886, 0x4887, 0x4888, 0x4889, 0x488A, 0x488B, 0x6C98, 0x6C98, 0x488C, 0x488D, 0x488E, 0x488F, 0x4890, 0x4891, 0x4892, 0x4893, 0x4894, 0x4895, 0x4896, 0x4897, 0x4898, 0x4899, 0x489A, 0x489B, 0x489C, 0x489D, 0x489E, 0x489F, 0x48A0, 0x48A1, 0x48A2, 0x6C98, 0x6C98, 0x7C80, 0x48A3, 0x48A4, 0x48A5, 0x48A6, 0x48A7, 0x48A8, 0x48A9, 0x48AA, 0x48AB, 0x48AC, 0x48AD, 0x48AE, 0x48AF, 0x48B0, 0x48B1, 0x48B2, 0x48B3, 0x48B4, 0x48B5, 0x48B6, 0x48B7, 0x48B8, 0x6C98, 0x6C98, 0x7C80, 0x48B9, 0x48BA, 0x48BB, 0x48BC, 0x48BD, 0x48BE, 0x48BF, 0x48C0, 0x48C1, 0x48C2, 0x48C3, 0x48C4, 0x48C5, 0x48C6, 0x48C7, 0x48C8, 0x48C9, 0x48CA, 0x48CB, 0x48CC, 0x48CD, 0x7C80, 0x6C98, 0x6C98 },
};
static UINT32 s_selFace[4][120 * 136]; static UINT8 s_selName[4][200 * 32];
static bool SBSelReady()
{
	static int s_state = 0;
	if (s_state == 0)
	{
		s_state = 1;
		for (int n = 0; n < 4; n++)
		{
			char fn[64]; snprintf(fn, sizeof(fn), "partover/sel_face_%d.rgba", n);
			Pak::Stream *f = SBFile(fn);
			if (!f || fread(s_selFace[n], 4, 120 * 136, f) != 120 * 136) s_state = -1;
			if (f) fclose(f);
			snprintf(fn, sizeof(fn), "partover/sel_name_%d.a8", n);
			f = SBFile(fn);
			if (!f || fread(s_selName[n], 1, 200 * 32, f) != 200 * 32) s_state = -1;
			if (f) fclose(f);
		}
	}
	return s_state > 0;
}
static void SBSelRow(const UINT32 *vram, int y, int offR, int offG, int offB, UINT32 *line)
{
	auto tile = [&](int c, int r) { const UINT32 w = vram[(0xF8000 + 3 * 0x2000) / 4 + r * 32 + c / 2]; return (int) ((c & 1) ? (w & 0xFFFF) : (w >> 16)); };
	auto put = [&](int r, int g, int b) { return 0xFF000000u | ((UINT32) std::clamp(b + offB, 0, 255) << 16) | ((UINT32) std::clamp(g + offG, 0, 255) << 8) | (UINT32) std::clamp(r + offR, 0, 255); };
	if (y >= 64 && y < 336)
	{
		static const int kBody[4] = { 0, 2, 3, 1 };
		const int cy = (y - 64) / 136, v = (y - 64) % 136;
		for (int cx = 0; cx < 2; cx++)
		{
			const int t = tile(3 + cx * 15, 8 + cy * 17), a = t & ~0x000D;
			const int st = a == 0x2D00 ? 0 : a == 0x7880 ? 1 : a == 0x0700 ? 2 : -1;
			if (st < 0) continue;
			const UINT32 *src = &s_selFace[kBody[cy * 2 + cx]][v * 120];
			for (int x = 0; x < 120; x++)
			{
				int r = src[x] & 0xFF, g = (src[x] >> 8) & 0xFF, b = (src[x] >> 16) & 0xFF;
				if (st == 0) r = g = b = (r * 77 + g * 150 + b * 29) >> 8;
				else if (st == 2) { r = 255 - r; g = 255 - g; b = 255 - b; }
				line[24 + cx * 120 + x] = put(r, g, b);
			}
		}
	}
	if (y >= 296 && y < 328)
	{
		int who = -1;
		for (int n = 0; n < 4 && who < 0; n++)
		{
			int k = 0;
			while (k < 100 && tile(36 + k % 25, 37 + k / 25) == s_selNames[n][k]) k++;
			if (k == 100) who = n;
		}
		const int row = (y - 296) / 8, v = (y - 296) % 8;
		for (int c = 0; c < 25; c++)
		{
			int n = who, k = row * 25 + c;
			if (who < 0)
			{
				const int t = tile(36 + c, 37 + row);
				if (t == 0x7C80) continue;	// empty
				for (int m = 0; m < 4 && n < 0; m++)
					for (int j = 0; j < 100; j++)
						if (s_selNames[m][j] == t) { n = m; k = j; break; }
				if (n < 0) continue;
			}
			const UINT8 *src = &s_selName[n][((k / 25) * 8 + v) * 200 + (k % 25) * 8];
			for (int x = 0; x < 8; x++) line[288 + c * 8 + x] = put(255 - src[x], 255 - src[x], 255 - src[x]);
		}
	}
}
// 12/21: the continue's select (Model3.cpp SBContSelect): the 4 faces (80 x 80 at columns 8 / 20 / 32 / 44, row g_sbContFace of layer 0)
// from partover/hud_big_N.rgba, by place - the game's own faces share tiles
// 12/22 (owner: the new characters on the screens after joining too): THE NEW TEAM (layer 2: the own character's figure on the left, up to
// 3 faces of 14 x 13 tiles on the right; every cabinet of that game shows it) and GAME SELECT (layer 0: 3 x 3 tile faces of who plays).
// Both are found by their tiles. partover/team_body_N.rgb (296 x 384), team_face_N.rgb (112 x 104), team_small_N.rgb (24 x 24), N = body
SBTeamInfo g_sbTeam = {};
static std::vector<UINT8> s_teamPic[5][16]; static bool s_teamOk = false;	// 12/22: N 4-7 = the third set (body + 4; spkrbtl_work/team_gen2.py)
static const UINT8 *SBTeamPic(int k, int body, int sb) { const int n = body + (sb > 1 ? (sb - 1) * 4 : 0); return body >= 0 && body < 4 && sb && !s_teamPic[k][n].empty() ? s_teamPic[k][n].data() : nullptr; }
static bool SBTeamReady()
{
	static int s = 0;
	if (s == 0)
	{
		static const char *nm[5] = { "body", "face", "small", "big", "mid" }; static const size_t sz[5] = { 296 * 384 * 3, 112 * 104 * 3, 24 * 24 * 3, 208 * 264 * 3, 128 * 160 * 3 };
		s = 1;
		for (int k = 0; k < 5; k++) for (int n = 0; n < 16; n++)
		{
			char fn[64]; snprintf(fn, sizeof(fn), "partover/team_%s_%d.rgb", nm[k], n); s_teamPic[k][n].resize(sz[k]);
			Pak::Stream *f = SBFile(fn); if (!f || fread(s_teamPic[k][n].data(), 1, sz[k], f) != sz[k]) { if (n < 4) s = -1; else s_teamPic[k][n].clear(); } if (f) fclose(f);
		}
	}
	return s > 0;
}
// mask: the line's window mask (GetLineMask). 12/26 (owner: a face in the sky): after a player joined, the game leaves these tiles in
// layer 2 and only turns the mask to the sky's layer 3, so the pictures must keep to it as the tiles do
static void SBTeamRow(const UINT8 *src, int x, int w, int offR, int offG, int offB, int mask, UINT32 *line)
{
	for (int i = 0; i < w; i++, src += 3)
		if (x + i >= 0 && x + i < 496 && (mask & (1 << (15 - (x + i) / 32)))) line[x + i] = 0xFF000000u | ((UINT32) std::clamp(src[2] + offB, 0, 255) << 16) | ((UINT32) std::clamp(src[1] + offG, 0, 255) << 8) | (UINT32) std::clamp(src[0] + offR, 0, 255);
}
void CTileGen::TeamScan(void)
{
	const bool was = m_team.on; const int wasN = m_team.n, wasOwn = m_team.own, wasBody[3] = { m_team.body[0], m_team.body[1], m_team.body[2] }; m_team.on = false; m_team.n = 0; m_team.gn = 0;
	s_teamOk = SBTeamReady();
	auto tile = [&](int l, int c, int r) { const UINT32 w = m_vramP[(0xF8000 + l * 0x2000) / 4 + r * 32 + c / 2]; return (int) ((c & 1) ? (w & 0xFFFF) : (w >> 16)); };
	if (IsEnabled(2) && !Is4Bit(2) && GetXScroll(2) == 0 && GetYScroll(2) == 0)
	{
		const int W = tile(2, 40, 0); bool ok = true;	// white columns left and right of the faces
		for (int r = 0; r < 46 && ok; r++) ok = tile(2, 40, r) == W && tile(2, 41, r) == W && tile(2, 56, r) == W && tile(2, 57, r) == W;
		for (int r = 0, a = -1; r < 47 && ok; r++)
		{
			bool any = false; if (r < 46) for (int c = 42; c < 56 && !any; c++) any = tile(2, c, r) != W;
			if (any && a < 0) a = r;
			if (!any && a >= 0) { if (r - a >= 8 && r - a <= 14 && m_team.n < 3) m_team.row[m_team.n++] = a; else ok = false; a = -1; }
		}
		m_team.on = ok && m_team.n > 0; m_team.big = m_team.mid = false;
		if (!m_team.on)	// three players: two middle-sized faces at columns 40-55, rows 2-21 and 24-43
		{
			const int V = tile(2, 58, 40); bool mid = true; int full = 0;
			for (int r = 0; r < 46 && mid; r++) mid = tile(2, 56, r) == V && tile(2, 57, r) == V && tile(2, 60, r) == V && tile(2, 61, r) == V;
			for (int c = 40; c < 56 && mid; c++) { mid = tile(2, c, 0) == V && tile(2, c, 1) == V && tile(2, c, 22) == V && tile(2, c, 23) == V && tile(2, c, 45) == V; for (int r = 4; r < 20; r++) full += (tile(2, c, r) != V) + (tile(2, c, r + 22) != V); }
			if (mid && full > 16 * 16 * 2 * 8 / 10) { m_team.on = m_team.mid = true; m_team.n = 2; m_team.row[0] = 2; m_team.row[1] = 24; }
		}
		if (!m_team.on)	// two players: one large face at columns 36-61, rows 4-36
		{
			const int V = tile(2, 45, 40); bool big = true; int full = 0; m_team.n = 0;
			for (int c = 42; c < 62 && big; c++) { for (int r = 0; r < 3 && big; r++) big = tile(2, c, r) == V; for (int r = 38; r < 46 && big; r++) big = tile(2, c, r) == V; }
			for (int c = 42; c < 60 && big; c++) for (int r = 8; r < 34; r++) full += tile(2, c, r) != V;
			if (big && full > 18 * 26 * 8 / 10) { m_team.on = m_team.big = true; m_team.n = 1; m_team.row[0] = 4; }
		}
		if (m_team.on)
		{
			// who is in a picture is told by the picture itself (the players' records are not settled yet while this screen loads)
			auto who = [&](int x0, int y0, int w, int h, const unsigned char (*sig)[48])
			{
				int s[48] = {}, n[16] = {};
				for (int y = 0; y < h; y += 2) for (int x = 0; x < w; x += 2)
				{
					const int t = tile(2, (x0 + x) >> 3, (y0 + y) >> 3), px = (x0 + x) & 7, f = y * 4 / h * 4 + x * 4 / w;
					const UINT32 c = m_vramP[0x100000 / 4 + ((t & 0x7F00) | ((m_vramP[((t & 0x3FFF) * 64) / 4 + ((y0 + y) & 7) * 2 + px / 4] >> ((3 - (px & 3)) * 8)) & 0xFF))];
					if (c & 0x8000) continue;
					n[f]++; s[f * 3] += (c & 31) << 3; s[f * 3 + 1] += ((c >> 5) & 31) << 3; s[f * 3 + 2] += ((c >> 10) & 31) << 3;
				}
				int best = -1, bd = 48 * 26;	// a mean of 26 off per colour at most (the right one: 0-14, another one: 42 and more)
				for (int b = 0; b < 4; b++) { int d = 0; for (int i = 0; i < 48; i++) d += abs(s[i] / std::max(1, n[i / 3]) - sig[b][i]); if (d < bd) { bd = d; best = b; } }
				return best;
			};
			m_team.own = who(0, 0, 208, 384, kTeamBodySig);
			for (int i = 0; i < m_team.n; i++) m_team.body[i] = m_team.big ? who(288, 32, 208, 264, kTeamBigSig) : m_team.mid ? who(320, m_team.row[i] * 8, 128, 160, kTeamBigSig) : who(336, m_team.row[i] * 8, 112, 104, kTeamFaceSig);
			if (was && wasN == m_team.n)	// 12/28: (its pictures go a moment before the screen does)
			{
				if (m_team.own < 0) m_team.own = wasOwn;
				for (int i = 0; i < m_team.n; i++) if (m_team.body[i] < 0) m_team.body[i] = wasBody[i];
			}
			// whose picture: the game's player with this character; what is left: who is coming (their character is not known yet), then anyone
			UINT8 used = 0; int got[3] = { -1, -1, -1 };
			for (int pass = 0; pass < 3; pass++) for (int i = 0; i < m_team.n; i++) for (int k = 0; k < g_sbTeam.n && got[i] < 0; k++)
				if (!(used & (1 << k)) && (pass == 0 ? !g_sbTeam.join[k] && g_sbTeam.body[k] == m_team.body[i] : pass == 1 ? g_sbTeam.join[k] : true)) { got[i] = k; used |= (UINT8) (1 << k); }
			if (!was || wasN != m_team.n || g_sbTeam.n >= m_team.n)	// (while the link starts anew the others drop out for a moment: who was found stays)
				for (int i = 0; i < m_team.n; i++) m_team.sb[i] = got[i] >= 0 ? g_sbTeam.sb[got[i]] : 0;
		}
		static int s_said = 0; int say = m_team.on ? 1 + (m_team.own + 1) * 2 + g_sbTeam.ownSB : 0; for (int i = 0; i < m_team.n && say; i++) say = say * 10 + (m_team.body[i] + 1) * 2 + m_team.sb[i];
		if (m_team.on && say != s_said)
		{
			printf("SB team screen: %d faces at %d %d %d, own body %d sb %d, others", m_team.n, m_team.row[0], m_team.row[1], m_team.row[2], m_team.own, g_sbTeam.ownSB);
			for (int i = 0; i < m_team.n; i++) printf(" %d/%d", m_team.body[i], m_team.sb[i]); printf("\n"); fflush(stdout);
			if (DevEnv("PONMI_VDUMP")) if (FILE *f = fopen("team.bin", "wb")) { fwrite(m_vram, 1, 0x120000, f); fwrite(m_regs, 4, 64, f); fclose(f); }
		}
		s_said = say;
	}
	if (g_sbTeam.gameSelect && IsEnabled(0) && !Is4Bit(0))
		for (int r = 0; r < 46; r++) for (int c = 0; c < 60; c++)
		{
			const int t = tile(0, c, r), k = t & 0x7F, body = k == 0 ? 0 : k == 3 ? 2 : k == 0x12 ? 3 : k == 0x15 ? 1 : -1;	// one sheet of 6 x 6 tiles: Spike Linda / Tenshin White
			if (body < 0 || m_team.gn >= 32) continue;
			bool ok = true; for (int v = 0; v < 3 && ok; v++) for (int u = 0; u < 3 && ok; u++) ok = tile(0, c + u, r + v) == t + v * 6 + u;
			if (ok) { auto &g = m_team.g[m_team.gn++]; g.x = c; g.y = r; g.body = body; }
		}
	// which player a small face is: the box's faces in reading order = that game's players by cabinet; the n-th box = the n-th game with these characters
	bool used[32] = {}; int box = 0; UINT8 taken = 0;
	for (int i = 0; i < m_team.gn; i++)
	{
		if (used[i]) continue;
		int m[8], n = 0;
		for (int j = i; j < m_team.gn && n < 8; j++) if (!used[j] && abs(m_team.g[j].x - m_team.g[i].x) < 7 && m_team.g[j].y - m_team.g[i].y < 6) { m[n++] = j; used[j] = true; }
		// the game with these characters (the faces do not stand in the order of the cabinets)
		int g = -1, got[8];
		for (int q = 0; q < g_sbTeam.ng && g < 0; q++)
		{
			if ((taken & (1 << q)) || g_sbTeam.gn[q] < n) continue;
			UINT8 u = 0; bool all = true;
			for (int f = 0; f < n; f++) { got[f] = -1; for (int k = 0; k < g_sbTeam.gn[q] && got[f] < 0; k++) if (!(u & (1 << k)) && g_sbTeam.gbody[q][k] == m_team.g[m[f]].body) { got[f] = k; u |= (UINT8) (1 << k); } all = all && got[f] >= 0; }
			if (all) g = q;
		}
		if (g >= 0) taken |= (UINT8) (1 << g);
		{ static int s_say = -1; int say = g + 1; for (int q = 0; q < n; q++) say = say * 10 + m_team.g[m[q]].body * 2 + (g >= 0 ? g_sbTeam.gsb[g][got[q]] : 0); if (say != s_say) { s_say = say; printf("SB game select: box %d at %d %d, %d faces, game %d of %d, key %d\n", box, m_team.g[i].x, m_team.g[i].y, n, g, g_sbTeam.ng, say); fflush(stdout); } }
		for (int q = 0; q < n; q++) if (g < 0 || !g_sbTeam.gsb[g][got[q]]) m_team.g[m[q]].body = -1; else m_team.g[m[q]].body += (g_sbTeam.gsb[g][got[q]] - 1) * 4;	// 12/22: 4-7 set 2, 8-11 set 3
		box++;
	}
}
extern volatile int g_sbContFace; extern volatile int g_cont8Row, g_cont8Cell; extern volatile bool g_cont8Done;
static void SBContRow(int row, int x0, int x1, int scrollX, int ty, UINT32 *line)
{
	static UINT32 s_big[4][80 * 80]; static int s_state = 0;
	if (s_state == 0)
	{
		s_state = 1;
		for (int n = 0; n < 4; n++)
		{
			char fn[64]; snprintf(fn, sizeof(fn), "partover/hud_big_%d.rgba", n);
			Pak::Stream *f = SBFile(fn);
			if (!f || fread(s_big[n], 4, 80 * 80, f) != 80 * 80) s_state = -1;
			if (f) fclose(f);
		}
	}
	const int v = ty - row * 8;
	if (s_state < 0 || v < 0 || v >= 80) return;
	for (int x = x0; x < x1 && x < 496; x++)
	{
		const int u = ((x + scrollX) & 511) - 64;
		if (u >= 0 && u < 4 * 96 && u % 96 < 80) line[x] = s_big[u / 96][v * 80 + u % 96];
	}
}

void CTileGen::Draw8BitTilePair(int tileData, int hStart, int hEnd, int vFine, UINT32* const lineBuffer, const UINT32* const pal, int& x) const
{
	const int tn[2] = { (tileData >> 16) & 0x3FFF, tileData & 0x3FFF };
	if (g_sbHudChar >= 0 || tn[0] >= 0x3E00 || tn[1] >= 0x3E00)
	{
		const UINT32 *rep[2] = { SBHudRow(tn[0], vFine), SBHudRow(tn[1], vFine) };
		// 0x3F00 + n: the game's own letter tile n (at the own name's place)
		if (s_listLayer && tn[0] >= 0x3FC8 && tn[0] < 0x4000) tileData = (int) (((UINT32) tileData & 0xC000FFFFu) | ((UINT32) (tn[0] - 0x3FC7 + g_sbHudNameBase) << 16));
		if (s_listLayer && tn[1] >= 0x3FC8 && tn[1] < 0x4000) tileData = (tileData & ~0x3FFF) | (tn[1] - 0x3FC7 + g_sbHudNameBase);
		if (rep[0] || rep[1])
		{
			int x2 = x;
			const int paletteIndex[2] = { (tileData >> 16) & 0x7F00, tileData & 0x7F00 };
			const int po[2] = { ((tileData >> 16) & 0x3FFF) * 16, (tileData & 0x3FFF) * 16 };
			for (int i = hStart; i < hEnd; i++, x2++)
			{
				const int h = i / 8;
				UINT32 c;
				if (rep[h])
				{
					c = rep[h][i % 8];
					if (c < 0x1000000) continue;
				}
				else
				{
					const uint32_t pattern = m_vramP[po[h] + vFine * 2 + (i % 8) / 4];
					c = pal[paletteIndex[h] | ((pattern >> ((3 - (i % 4)) * 8)) & 0xFFu)];
					if (c < 0x1000000) continue;
				}
				lineBuffer[x2] = c;
			}
			x = x2;
			return;
		}
	}
	// Tile pattern offset: each tile occupies 64 bytes when using 8-bit pixels
	int patternOffset[2];

	patternOffset[0] = (tileData >> 16) & 0x3FFF;
	patternOffset[0] *= 64;
	patternOffset[0] /= 4;

	patternOffset[1] = tileData & 0x3FFF;
	patternOffset[1] *= 64;
	patternOffset[1] /= 4;

	// Upper color bits
	int paletteIndex[2] = { (tileData >> 16) & 0x7F00, tileData & 0x7F00 };

	uint32_t patterns[] = { m_vramP[patternOffset[0] + (vFine * 2)], m_vramP[patternOffset[0] + (vFine * 2) + 1],
							m_vramP[patternOffset[1] + (vFine * 2)], m_vramP[patternOffset[1] + (vFine * 2) + 1]};

	for (int i = hStart; i < hEnd; i++, x++) {
		auto pattern = patterns[i / 4];		// each pattern contains 4 pixels
		auto p = (pattern >> ((3 - (i % 4)) * 8)) & 0xFFu;
		auto colour32 = pal[paletteIndex[i / 8] | p];

		if (colour32 >= 0x1000000) {		// if not transparent write pixel colour
			lineBuffer[x] = colour32;
		}
	}
}

void CTileGen::WritePalette(int layer, int address, UINT32 data)
{
	m_pal[layer][address] = GetColour32(layer, data);
}

void CTileGen::RecomputePalettes(int layer)
{
	for (int i = 0; i < 32768; i++) {
		WritePalette(layer, i, m_palP[i]);
	}
}

// 12/29 (owner): the HUD at half the size. Its parts on layer 0 are found by the order of their tiles; DrawLine then draws them
// into a picture of their own (m_miniPx) for Render2D and leaves them out of the layer. The parts: the others' bars (8 x 2
// tiles, the name's 9 x 2 left of each, which Render2D writes itself), the gold frame round the map (20 x 20 tiles, at
// 42,28), our own face / name / score / bar / specials, TIME, the bars of those we hit and K.O.
void CTileGen::MiniScan(void)
{
	memset(m_miniSkip, 0, sizeof(m_miniSkip)); memset(m_miniTake, 0, sizeof(m_miniTake));
	m_miniN = m_miniParts = 0;
	if (!g_allyList.on || !IsEnabled(0) || !Above3D(0) || Is4Bit(0) || GetXScroll(0) != 0 || GetYScroll(0) != 0) return;
	auto tile = [&](int c, int r) { return (int) ((m_vramP[(0xF8000 + r * 128 + (c & ~1) * 2) / 4] >> (c & 1 ? 0 : 16)) & 0x3FFF); };
	auto take = [&](int part, int c, int r, int w, int h)
	{
		m_miniParts |= part;
		for (int y = r; y < r + h; y++) { const UINT64 m = ((1ull << w) - 1) << c; m_miniTake[y] |= m; m_miniSkip[y] |= m; }
	};
	auto barEnd = [&](int c, int r) { const int b = tile(c, r) - 13; return b > 0 && !(b & 0x7F) && tile(c, r + 1) == b + 27; };	// a bar's 14 x 2 tiles: the right end is always the last one
	// the others, in the list's order: the right column down, then the left one
	for (int c : { 52, 33 })
		for (int r = 26; r < 47 && m_miniN < 8; r++)
		{
			bool ok = barEnd(c + 7, r); const int b = tile(c + 7, r) - 13;
			for (int k = 0; k < 7 && ok; k++) { const int t = tile(c + k, r) - b; const int u = tile(c + k, r + 1) - b; ok = t >= 0 && t < 0x40 && u >= 14 && u < 0x40; }	// (little HP: the red tiles come after the bar's 28)
			if (!ok) continue;
			take(MINI_LIST, c, r, 8, 2);
			for (int k = 1; k <= 9; k++) { m_miniSkip[r] |= 1ull << (c - k); m_miniSkip[r + 1] |= 1ull << (c - k); }
			m_miniAt[m_miniN][0] = c * 8; m_miniAt[m_miniN++][1] = r * 8; r++;
		}
	const int f = tile(42, 28); bool fr = f && !(f & 0x7F) && tile(42, 29) == f + 20;
	for (int k = 1; k < 20 && fr; k++) fr = tile(42 + k, 28) == f + k;
	if (fr)
	{
		take(MINI_FRAME, 42, 28, 20, 2); take(MINI_FRAME, 42, 47, 20, 1); take(MINI_FRAME, 42, 30, 1, 17); take(MINI_FRAME, 60, 30, 2, 17);
		for (int r = 30; r < 47; r++) if (!(m_miniSkip[r] & (1ull << 43))) take(MINI_FRAME, 43, r, 1, 1);
		for (int c = 44; c < 60; c++) if (!(m_miniSkip[46] & (1ull << c))) take(MINI_FRAME, c, 46, 1, 1);	// 12/30 (owner: a black line below the big map)
	}
	if (barEnd(27, 3))
	{
		// face, name, score and bar; below them only the tiles of SPECIAL ATTACK and its marks: the big texts (CHARGE, ENERGY BONUS
		// at the end of an area) come down to here too and stay as they are
		take(MINI_SELF, 1, 1, 27, 4); take(MINI_SELF, 1, 5, 4, 2); take(MINI_PLAY, 44, 1, 18, 1);
		const int l = tile(6, 6), base = l && !(l & 0x7F) && tile(6, 7) == l + 15 ? l : tile(7, 8) & ~0x7F;
		for (int k = 0; k < 14 && base; k++) { if (tile(6 + k, 6) == base + k) take(MINI_SELF, 6 + k, 6, 1, 1); if (tile(6 + k, 7) == base + 15 + k) take(MINI_SELF, 6 + k, 7, 1, 1); }
		for (int r = 0; r < 3 && base; r++)
			for (int c = 7; c < 28; c++) { const int t = tile(c, 8 + r) - base - 0x26 - 15 * r; if (t >= 0 && t < 6) take(MINI_SELF, c, 8 + r, 1, 1); }
	}
	{
		const int t = tile(28, 2); bool ok = (t & 0x7F) == 0x4A;
		for (int k = 1; k < 6 && ok; k++) ok = tile(28 + k, 2) == t + k;
		if (ok) take(MINI_TIME, 28, 2, 6, 5);
	}
	for (int r = 3; r <= 13; r += 5)
		if (barEnd(56, r)) { take(MINI_ENEMY, 34, r, 23, 2); take(MINI_ENEMY, 57, r - 1, 4, 4); take(MINI_ENEMY, 36, r + 3, 26, 1); }
	{ const int b = tile(2, 46); if (b && !(b & 0x7F) && tile(3, 39) == b + 0x37 && tile(4, 39) == b + 0x38) take(MINI_KO, 1, 39, 12, 8); }
	if (m_miniParts) m_miniPx.assign(496 * 384, 0);
}

void CTileGen::DrawLine(int line)
{
	if (line == 0) m_aiRows = 0;
	if (line == 0) MiniScan();
	for (int i = 2; i-- > 0;) {

		const int primaryIndex	= i * 2;
		const int altIndex		= (i * 2) + 1;

		bool hasLayer[2] = { IsEnabled(primaryIndex) && !(primaryIndex == 2 && m_titleSkipL2), IsEnabled(altIndex) };
		if (!hasLayer[0] && !hasLayer[1]) {
			continue;	// both disabled let's try next pair
		}

		UINT32* drawLayers[2] = { m_drawSurface[Above3D(primaryIndex)]->GetLine(line),
								  m_drawSurface[Above3D(altIndex)]->GetLine(line) };

		int lineMask	= GetLineMask(primaryIndex, line);
		int scrollX[2]	= { LineScrollMode(primaryIndex) ? GetLineScroll(primaryIndex,line) : GetXScroll(primaryIndex),
							LineScrollMode(altIndex) ? GetLineScroll(altIndex,line) : GetXScroll(altIndex) };
		int scrollY[2]	= { GetYScroll(primaryIndex),GetYScroll(altIndex) };
		
		for (int x = 0; x < 496; ) {

			int layer = (GetPixelMask(lineMask, x) + 1) & 1;	// 1 means primary layer, so we flip so it's zero
			bool maskSwitch = GetPixelMask(lineMask, x) != GetPixelMask(lineMask, x + 15);

			if (hasLayer[layer]) {

				const auto index = primaryIndex + layer;

				// tiles are loaded in pairs, since the RAM is 32-bit and each name table entry is 16-bit
				// if the mask will change before we can draw all 16 pixels of the next tile pair, we reuse the previous tile pair
				int tilePairNumber	= GetTilePairNumber(maskSwitch ? (x - 16) : x, line, scrollX[layer], scrollY[layer]);
				int	hStart			= GetHFine(x, scrollX[layer]);
				int hEnd			= maskSwitch ? 16 - (x & 15) : 16;
				int vFine			= GetVFine(line, scrollY[layer]);
				int tileData		= GetTileData(index, tilePairNumber);

				if (Is4Bit(index)) {
					Draw4BitTilePair(tileData, hStart, hEnd, vFine, drawLayers[layer], m_pal[index / 2], x);
				}
				else {
					const int x0 = x; UINT32 under[40]; const int cont8 = index == 0 ? ((int) (line + scrollY[layer]) & 511) - (g_cont8Row - 1) * 8 : -1;	// 12/22: the continue's 4 faces and the frame are left out
					const bool skip8 = g_cont8Row >= 0 && cont8 >= 0 && cont8 < 96; if (skip8) memcpy(under, drawLayers[layer] + x0, std::min(32, 496 - x0) * 4);
					const UINT64 mini = index == 0 ? m_miniSkip[(line >> 3) & 63] : 0;	// (no scroll then)
					if (mini)
					{
						memcpy(under, drawLayers[layer] + x0, std::min(32, 496 - x0) * 4);
						for (int q = x0; q < 496 && q < x0 + 16; q++) if (mini & (1ull << (q >> 3))) drawLayers[layer][q] = 0;
					}
					s_listLayer = index == 0 && g_sbListOn;
					Draw8BitTilePair(tileData, hStart, hEnd, vFine, drawLayers[layer], m_pal[index / 2], x);
					if (skip8) for (int q = x0; q < x && q < 496 && q < x0 + 32; q++) { const int u = (q + scrollX[layer]) & 511; if (u >= 56 && u < 448) drawLayers[layer][q] = under[q - x0]; }
					if (mini)
						for (int q = x0; q < 496 && q < x0 + 16; q++)
							if (mini & (1ull << (q >> 3)))
							{
								if ((m_miniTake[line >> 3] & (1ull << (q >> 3))) && drawLayers[layer][q] >= 0x1000000) m_miniPx[line * 496 + q] = drawLayers[layer][q] | 0xFF000000u;
								drawLayers[layer][q] = under[q - x0];
							}
					if (index == 0 && g_sbContFace >= 0) SBContRow(g_sbContFace, x0, x, scrollX[layer], (line + scrollY[layer]) & 511, drawLayers[layer]);
				}
			}
			else {
				int	hFine = GetHFine(x, 0);
				x += 32 - hFine;
			}
		}
		if (i == 1 && m_team.on && hasLayer[0] && s_teamOk)
		{
			const int oR = m_colourOffsetRegs[1].r, oG = m_colourOffsetRegs[1].g, oB = m_colourOffsetRegs[1].b;
			// 12/22 (owner: THE NEW TEAM for the third set too): SBTeamPic picks the set's picture (sb 1 = 0-3, 2 = 4-7)
			if (const UINT8 *pic = line < 384 && m_team.own >= 0 ? SBTeamPic(0, m_team.own, g_sbTeam.ownSB) : nullptr) SBTeamRow(&pic[line * 296 * 3], 0, 296, oR, oG, oB, lineMask, drawLayers[0]);
			if (const UINT8 *pic = m_team.big && line >= 32 && line < 296 ? SBTeamPic(3, m_team.body[0], m_team.sb[0]) : nullptr) SBTeamRow(&pic[(line - 32) * 208 * 3], 288, 208, oR, oG, oB, lineMask, drawLayers[0]);
			for (int q = 0; q < m_team.n && m_team.mid; q++)
			{ const int v = line - m_team.row[q] * 8; if (const UINT8 *pic = v >= 0 && v < 160 ? SBTeamPic(4, m_team.body[q], m_team.sb[q]) : nullptr) SBTeamRow(&pic[v * 128 * 3], 320, 128, oR, oG, oB, lineMask, drawLayers[0]); }
			for (int q = 0; q < m_team.n && !m_team.big && !m_team.mid; q++)
			{ const int v = line - m_team.row[q] * 8; if (const UINT8 *pic = v >= 0 && v < 104 ? SBTeamPic(1, m_team.body[q], m_team.sb[q]) : nullptr) SBTeamRow(&pic[v * 112 * 3], 336, 112, oR, oG, oB, lineMask, drawLayers[0]); }
		}
		if (i == 1 && hasLayer[0])	// open for the AI pictures; a pixel less on each side that is not the screen's edge
			for (int q = 0; q < m_aiHoles; q++)
			{
				const auto &a = m_aiHole[q];
				if (line < a.y || line >= a.y + a.h) continue;
				bool shown = true; for (int c = a.x / 32; c <= (a.x + a.w - 1) / 32; c++) shown = shown && (lineMask & (1 << (15 - c)));
				if (!shown) continue;
				m_aiRows++;
				if (line < a.y + (a.y > 0) || line >= a.y + a.h - (a.y + a.h < 384)) continue;
				for (int x = a.x + (a.x > 0); x < a.x + a.w - (a.x + a.w < 496); x++) drawLayers[0][x] = 0x00FFFFFF;
			}
		if (i == 0 && m_team.gn && hasLayer[0] && s_teamOk)
			for (int q = 0; q < m_team.gn; q++)
			{ const int v = line - m_team.g[q].y * 8; if (v >= 0 && v < 24 && m_team.g[q].body >= 0 && !s_teamPic[2][m_team.g[q].body].empty()) SBTeamRow(&s_teamPic[2][m_team.g[q].body][v * 24 * 3], m_team.g[q].x * 8, 24, m_colourOffsetRegs[0].r, m_colourOffsetRegs[0].g, m_colourOffsetRegs[0].b, lineMask, drawLayers[0]); }
		if (i == 1 && m_sbSel && hasLayer[1]) SBSelRow(m_vramP, line, m_colourOffsetRegs[1].r, m_colourOffsetRegs[1].g, m_colourOffsetRegs[1].b, drawLayers[1]);

	}
	if (line == 383)
	{
		Render2D->SetMini(m_miniParts, m_miniPx.data(), m_miniAt, m_miniN, m_colourOffsetRegs[0].r / 255.0f, m_colourOffsetRegs[0].g / 255.0f, m_colourOffsetRegs[0].b / 255.0f);
		int want = 0; for (int q = 0; q < m_aiHoles; q++) want += m_aiHole[q].h;
		Render2D->SetAiTeamShown(m_aiHoles && m_aiRows == want);
	}
}

// 12/01 (owner): the TEAM SPIKEOUT PRESENTS screen (mode 03 03, layer 2 on and above the 3D) -> Config\title_white.png
// across the window. Set at the start of a frame; layer 2 is then left out of the lines (layer 0's text stays on top).
void CTileGen::SetTitle(int idx)
{
	if (!(IsEnabled(2) && Above3D(2)) || !Render2D->TitleAvailable(idx))
		idx = -1;
	m_titleSkipL2 = idx >= 0;
	Render2D->SetTitle(idx);
}

UINT32 CTileGen::LayerPixel(int layer, int x, int y) const
{
	const int sx = GetXScroll(layer), sy = GetYScroll(layer);
	const int tileData = GetTileData(layer, GetTilePairNumber(x, y, sx, sy));
	const int h = GetHFine(x, sx), v = GetVFine(y, sy);
	const int half = (h < 8) ? (tileData >> 16) : tileData;
	const UINT32 *pal = m_pal[layer / 2];
	int idx;
	if (Is4Bit(layer))
	{
		const int pat = (((tileData >> (h < 8 ? 16 : 0)) & 0x3FFF) << 1) | ((h < 8 ? (tileData >> 31) : (tileData >> 15)) & 1);
		const UINT32 row = m_vramP[(pat * 32) / 4 + v];
		idx = (half & 0x7FF0) | ((row >> ((7 - (h & 7)) * 4)) & 0xF);
	}
	else
	{
		const UINT32 row = m_vramP[((half & 0x3FFF) * 64) / 4 + v * 2 + ((h & 7) / 4)];
		idx = (half & 0x7F00) | ((row >> ((3 - (h & 3)) * 8)) & 0xFF);
	}
	return pal[idx & 0x7FFF];
}

void CTileGen::SetSkyScroll(bool on, float loops, float lagLoops, float lagLines)
{
	Render2D->SetSkyScroll(on, loops, lagLoops, lagLines);
}

extern int SB12Cell(int set, int body);
extern bool g_sbChars; extern unsigned g_ppcTraceFrame; extern volatile int g_sel8Cell; volatile int g_selBody = -1;	// g_selBody: where the game's own cursor is
volatile bool g_sel8Have = false, g_sel8On = false;	// our select is on the screen
volatile bool g_sel8Loaded = false;	// 12/30 (owner: loaded a state from before the pick, just after picking, and the lever did nothing): a state was loaded, what was seen of the select before it no longer counts
volatile int g_sel8Picked = 0;	// 12/28: frames the game has shown our face's negative on this select (= the pick is made)
// the game's countdown, from its two digits (2 x 3 tiles each)
template <class T> static int Sel8Time(T tile)
{
	const int ta = tile(50, 10), tb = tile(52, 10), a = ta & 0x7F, b = tb & 0x7F;	// (0x5C80 when joining a running game)
	return (ta & ~0x7F) == (tb & ~0x7F) && tile(51, 10) == ta + 1 && a < 60 && a % 6 == 0 && b < 60 && b % 6 == 0 ? a / 6 * 10 + b / 6 : -1;
}
void CTileGen::SetCharSel(bool on)
{
#ifdef PONMI_DEV
	{	// 12/21 dev: PONMI_SELDUMP - the 2D memory of the character select, every 12 frames
		static int s_on = -1, s_k = 0; if (s_on < 0) s_on = DevEnv("PONMI_SELDUMP") ? 1 : 0;
		if (s_on && on && (++s_k % 12) == 0 && s_k < 1200)
		{
			char nm[64]; snprintf(nm, sizeof(nm), "sel_%03d.bin", s_k / 12);
			if (FILE *f = fopen(nm, "wb")) { fwrite(m_vram, 1, 0x120000, f); fwrite(m_regs, 4, 64, f); fclose(f); }
		}
	}
#endif
	{	// 12/22 (owner): all 8 at once, as Spikers Battle's select. The game's own cursor is read from its 4 faces (layer 3): coloured = there, negative = picked
		const bool aiTeam = Render2D->AiTeamAvailable(); if (g_sbChars || aiTeam) TeamScan(); else { m_team.on = false; m_team.gn = 0; }
		// 12/28 (owner: the pictures when linking too): THE NEW TEAM's figure and faces from the AI pictures
		CRender2D::AiPic ap[8]; m_aiHoles = 0;
		if (m_team.on && Above3D(2) && Render2D->AiTeamAvailable())
		{
			auto add = [&](int set, int body, bool whole, int x, int y, int w, int h)
			{
				if (body < 0 || body > 3 || set < 0 || set > 4) return;
				if (SB12Cell(set, body) >= 16 && Render2D->AiTeamCols() < 9) return;	// 12/29: no picture of that one there
				for (int r = y; r < y + h; r++) { const int m = GetLineMask(2, r); for (int c = x / 32; c <= (x + w - 1) / 32; c++) if (!(m & (1 << (15 - c)))) return; }	// (the layer is turned off there)
				ap[m_aiHoles] = { SB12Cell(set, body), whole, (float) x, (float) y, (float) w, (float) h };
				m_aiHole[m_aiHoles++] = { x, y, w, h };
			};
			add(g_sbTeam.ownSB, m_team.own, true, 0, 0, 208, 384);
			if (m_aiHoles) { ap[m_aiHoles] = { -1, false, 206.0f, 0.0f, 82.0f, 384.0f }; m_aiHole[m_aiHoles++] = { 205, 0, 83, 384 }; }	// the "&": the game's figures reach behind it
			for (int i = 0; i < m_team.n; i++)
				if (m_team.big) add(m_team.sb[i], m_team.body[i], false, 288, 32, 208, 264);
				else if (m_team.mid) add(m_team.sb[i], m_team.body[i], false, 320, m_team.row[i] * 8, 128, 160);
				else add(m_team.sb[i], m_team.body[i], false, 336, m_team.row[i] * 8, 112, 104);
		}
		Render2D->SetAiTeam(ap, m_aiHoles, m_colourOffsetRegs[1].r / 255.0f, m_colourOffsetRegs[1].g / 255.0f, m_colourOffsetRegs[1].b / 255.0f);
		static CRender2D::Sel8 s_keep; if (g_sel8Loaded) { g_sel8Loaded = false; s_keep = CRender2D::Sel8(); g_sel8Picked = 0; } CRender2D::Sel8 s; g_selBody = -1;
		if (on && m_sel8Hold) { s = s_keep; s.frame = g_ppcTraceFrame; }	// the gate closes over it
		else if (on && g_sbChars && Render2D->Sel8Available())
		{
			static const int kBody[4] = { 0, 2, 3, 1 };	// Spike, Linda / Tenshin, White
			auto tile = [&](int c, int r) { const UINT32 w = m_vramP[(0xF8000 + 3 * 0x2000) / 4 + r * 32 + c / 2]; return (int) ((c & 1) ? (w & 0xFFFF) : (w >> 16)); };
			// the pictures' place in the memory differs when joining a running game (grey 2D00 / 4E80, coloured 7880 / 5680 ...): the chosen face is
			// the one whose picture is not the other three's; any other than the coloured one it began with = the negative of the pick
			int a[4]; bool ok = true;
			for (int k = 0; k < 4; k++) { const int t = tile(3 + (k & 1) * 15, 8 + (k >> 1) * 17); a[k] = t & ~0x000D; ok = ok && (t & 0x000F) == ((k == 1 || k == 2) ? 0x0D : 0); }
			for (int k = 0; k < 4 && ok; k++)
				if (a[(k + 1) & 3] == a[(k + 2) & 3] && a[(k + 2) & 3] == a[(k + 3) & 3] && a[k] != a[(k + 1) & 3])
				{
					static int s_col = 0; if (!s_keep.on || !s_keep.faces) s_col = a[k];
					s.faces = true; g_selBody = kBody[k]; s.flash = a[k] != s_col;
				}
			static int s_last = -1; if (!s_keep.on) s_last = -1; if (g_sel8Cell >= 0) s_last = g_sel8Cell; else if (g_selBody >= 0 && g_sbSelect >= 0) s_last = SB12Cell(g_sbSelect, g_selBody);	// 12/22: 6 x 2
			s.on = true; s.cell = s_last; s.frame = g_ppcTraceFrame; s.time = Sel8Time(tile);
			s.off[0] = m_colourOffsetRegs[1].r / 255.0f; s.off[1] = m_colourOffsetRegs[1].g / 255.0f; s.off[2] = m_colourOffsetRegs[1].b / 255.0f;
		}
		if (s.on && !s.faces && s_keep.on && s_keep.faces) { s = s_keep; s.frame = g_ppcTraceFrame; }	// the game takes its faces away a little before the gate
		if (!s.on) g_sel8Picked = 0; else if (s.faces && s.flash) g_sel8Picked = g_sel8Picked + 1;
		g_sel8On = s.on; s_keep = s; g_sel8Have = g_sbChars && Render2D->Sel8Available();
		if (!s.on && g_cont8Row >= 0)
		{
			static int s_t = 0; s_t = g_cont8Done ? s_t + 1 : 0;
			s.cont = true; s.cell = g_cont8Cell; s.frame = g_ppcTraceFrame; s.faces = !g_cont8Done; s.flash = g_cont8Done && (s_t & 4); s.contY = (((g_cont8Row + 5) * 8 - GetYScroll(0)) & 511) * 1.25f;
			s.off[0] = m_colourOffsetRegs[0].r / 255.0f; s.off[1] = m_colourOffsetRegs[0].g / 255.0f; s.off[2] = m_colourOffsetRegs[0].b / 255.0f;
		}
		Render2D->SetSel8(s);
		// 12/28 (owner: the own face on the HUD from the AI pictures): the game's face is 4 x 5 tiles at 1,2 of layer 0, B + body x 4 + row x 0x10 + column
		int cell = -1;
		if (IsEnabled(0) && Above3D(0) && (g_sbListOn || !g_sbChars) && Render2D->AiFacesAvailable())
		{
			auto t0 = [&](int c, int r) { const UINT32 w = m_vramP[0xF8000 / 4 + r * 32 + c / 2]; return (int) (((c & 1) ? w : (w >> 16)) & 0x3FFF); };
			const int b = t0(1, 2), body = (b & 0x7F) >> 2; bool ok = b >= 0x80 && !(b & 3) && body < 4;
			for (int r = 0; r < 5 && ok; r++) for (int c = 0; c < 4 && ok; c++) ok = t0(1 + c, 2 + r) == b + r * 0x10 + c;
			if (ok) cell = g_sbHudChar >= 0 ? SB12Cell(g_sbHudChar / 4 + 1, body) : SB12Cell(0, body);
		}
		Render2D->SetAiHud(cell, m_colourOffsetRegs[0].r / 255.0f, m_colourOffsetRegs[0].g / 255.0f, m_colourOffsetRegs[0].b / 255.0f);
		m_sbSel = !s.on && on && g_sbSelect == 1 && SBSelReady();
	}
	Render2D->SetCharSelSB(m_sbSel);
	Render2D->SetCharSel(on && Render2D->TitleAvailable(2));
}
