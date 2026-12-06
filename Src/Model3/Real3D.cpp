/**
 ** Supermodel
 ** A Sega Model 3 Arcade Emulator.
 ** Copyright 2011 Bart Trzynadlowski, Nik Henson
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
 * Real3D.cpp
 *
 * The Model 3's Real3D-based graphics hardware. Based on the Real3D Pro-1000
 * family of image generators.
 *
 * PCI IDs
 * -------
 * It appears that accessing the PCI configuration space returns the PCI ID
 * of Mercury (0x16C311DB) on Step 1.x and the DMA device (0x178611DB) on
 * Step 2.x, while accessing the Step 2.x DMA device register returns the
 * PCI ID of Mercury. Step 2.x games by AM3 expect this behavior.
 *
 * To-Do List
 * ----------
 * - For consistency, the status registers should probably be byte reversed (this is a
 *   little endian device), forcing the Model3 Read32/Write32 handlers to
 *   manually reverse the data. This keeps with the convention for VRAM.
 * 
 * Info
 * ----
 * Games can start to write data for the next frame when the ping_pong bit flips, which is often at 66% of the frame time.
 * Basically the CPU can queue up new data for the next frame whilst the current frame is being generated.
 * Any writes that happen here are written to a temporary buffer which lives at the start of the low culling memory.
 * The sizes of these buffers are configured by the configurations registers which are written upon boot.
 * At the start of vblank any buffered data is written and synced to the correct memory locations.
 */

#include <set>
#include <map>
#include "Real3D.h"

#include "Supermodel.h"
#include "JTAG.h"
#include "CPU/PowerPC/ppc.h"
#include "Util/BMPFile.h"
#include "Util/BitCast.h"
#include <cstring>
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>
#include "Graphics/stb_image.h"   // 11/30 poster.png (the implementation is in SuperAA.cpp)
#include "EmbeddedPoster.h"        // 11/30 (owner): the poster built into the exe
#include "EmbeddedMiyabi.h"        // 11/30 (owner): the billboard picture built into the exe

// 11/30 (owner): textures swapped for our own pictures, matched by content (FNV-1a of the level-0 texels), so it works
// wherever the game puts them; each mipmap level is made from the picture too (nearest). ini PosterSwap = 0 turns all off.
//   0: the red FIREHORSE poster, 64 x 64 4444 -> Config\poster.png (or the built-in one), drawn opaque
//   1: the "IS THIS REALLY VANDALISM?" billboard, 128 x 128 1555 (page 0 x 896 y 0 in the area 4 save) -> Config\miyabi.png
bool g_posterSwap = false;
struct TexSwap
{
  uint32_t hash; unsigned size; bool is1555; const char *file; const unsigned char *emb; size_t embLen;
  std::vector<uint8_t> rgb; int w = 0, h = 0; bool tried = false;
};
static TexSwap s_swaps[] = {
  { 0xBCA7504Fu, 64, false, "poster.png", kEmbeddedPoster, sizeof(kEmbeddedPoster) },
  { 0x79F6E024u, 128, true, "miyabi.png", kEmbeddedMiyabi, sizeof(kEmbeddedMiyabi) },
};
static const int kSwapCount = (int) (sizeof(s_swaps) / sizeof(s_swaps[0]));
static bool PosterLoad(int i)
{
  TexSwap &t = s_swaps[i];
  if (!t.tried)
  {
    t.tried = true;
    for (const std::string path : { std::string("Config/") + t.file, std::string("../Config/") + t.file })
    {
      int w = 0, h = 0, n = 0;
      stbi_set_flip_vertically_on_load(false);   // (SuperAA turns flipping on for its GL textures)
      unsigned char *px = stbi_load(path.c_str(), &w, &h, &n, 3);
      if (!px) continue;
      t.rgb.assign(px, px + (size_t) w * h * 3);
      t.w = w; t.h = h;
      stbi_image_free(px);
      InfoLog("PosterSwap: %s loaded (%dx%d).", path.c_str(), w, h);
      break;
    }
    if (t.rgb.empty())
    {
      stbi_set_flip_vertically_on_load(false);
      int w = 0, h = 0, n = 0;
      unsigned char *px = stbi_load_from_memory(t.emb, (int) t.embLen, &w, &h, &n, 3);
      if (px)
      {
        t.rgb.assign(px, px + (size_t) w * h * 3);
        t.w = w; t.h = h;
        stbi_image_free(px);
        InfoLog("PosterSwap: the built-in %s (%dx%d).", t.file, w, h);
      }
    }
  }
  return !t.rgb.empty();
}
static uint32_t PosterHash(const uint16_t *tex, unsigned x0, unsigned y0, unsigned size)
{
  uint32_t v = 2166136261u;
  for (unsigned y = 0; y < size; y++)
    for (unsigned x = 0; x < size; x++)
      v = (v ^ tex[(y0 + y) * 2048 + x0 + x]) * 16777619u;
  return v;
}
static int PosterMatch(const uint16_t *tex, unsigned x0, unsigned y0, unsigned w, unsigned h)   // -1 = none
{
  for (int i = 0; i < kSwapCount; i++)
    if (w == s_swaps[i].size && h == s_swaps[i].size && x0 + w <= 2048 && PosterHash(tex, x0, y0, w) == s_swaps[i].hash && PosterLoad(i)) return i;
  return -1;
}
void PosterScanAll(uint16_t *tex);
struct PosterSub { int i; unsigned x, y; };      // 12/02: a swapped texture found inside a bigger upload (offset from its level 0)
static std::vector<PosterSub> s_posterSubs; static unsigned s_posterSubX = 0, s_posterSubY = 0;
static void PosterWrite(int i, uint16_t *tex, unsigned x0, unsigned y0, unsigned w, unsigned h)
{
  const TexSwap &t = s_swaps[i];
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++)
    {
      const unsigned sx = (x * t.w + t.w / (2 * w)) / w, sy = (y * t.h + t.h / (2 * h)) / h;   // nearest, centred
      const uint8_t *p = &t.rgb[((size_t) (sy < (unsigned) t.h ? sy : t.h - 1) * t.w + (sx < (unsigned) t.w ? sx : t.w - 1)) * 3];
      tex[(y0 + y) * 2048 + x0 + x] = t.is1555
        ? (uint16_t) (((p[0] >> 3) << 10) | ((p[1] >> 3) << 5) | (p[2] >> 3))                       // 1555, opaque (top bit clear)
        : (uint16_t) (((p[0] >> 4) << 12) | ((p[1] >> 4) << 8) | ((p[2] >> 4) << 4) | 0xF);        // 4444, opaque
    }
}

// Macros that divide memory regions into pages and mark them as dirty when they are written to
#define PAGE_WIDTH 12
#define PAGE_SIZE (1<<PAGE_WIDTH)
#define DIRTY_SIZE(arraySize) (1+((arraySize)-1)/(8*PAGE_SIZE))
#define MARK_DIRTY(dirtyArray, addr) dirtyArray[(addr)>>(PAGE_WIDTH+3)] |= 1<<(((addr)>>PAGE_WIDTH)&7)

// Offsets of memory regions within Real3D memory pool
#define OFFSET_8C           0x0000000 // 4 MB, culling RAM low (at 0x8C000000)
#define OFFSET_8E           0x0400000 // 1 MB, culling RAM high (at 0x8E000000)
#define OFFSET_98           0x0500000 // 4 MB, polygon RAM (at 0x98000000)
#define OFFSET_TEXRAM       0x0900000 // 8 MB, texture RAM
#define OFFSET_TEXFIFO      0x1100000 // 1 MB, texture FIFO
#define MEM_POOL_SIZE_RW    (0x400000+0x100000+0x400000+0x800000+0x100000)
#define OFFSET_8C_RO        0x1200000 // 4 MB, culling RAM low (at 0x8C000000)  [read-only snapshot]
#define OFFSET_8E_RO        0x1600000 // 1 MB, culling RAM high (at 0x8E000000) [read-only snapshot]
#define OFFSET_98_RO        0x1700000 // 4 MB, polygon RAM (at 0x98000000)      [read-only snapshot]
#define OFFSET_TEXRAM_RO    0x1B00000 // 8 MB, texture RAM                      [read-only snapshot]
#define MEM_POOL_SIZE_RO    (0x400000+0x100000+0x400000+0x800000)
#define OFFSET_8C_DIRTY     0x2300000
#define OFFSET_8E_DIRTY     (OFFSET_8C_DIRTY+DIRTY_SIZE(0x400000))
#define OFFSET_98_DIRTY     (OFFSET_8E_DIRTY+DIRTY_SIZE(0x100000))
#define OFFSET_TEXRAM_DIRTY (OFFSET_98_DIRTY+DIRTY_SIZE(0x400000))
#define MEM_POOL_SIZE_DIRTY (DIRTY_SIZE(MEM_POOL_SIZE_RO))
#define MEMORY_POOL_SIZE  (MEM_POOL_SIZE_RW+MEM_POOL_SIZE_RO+MEM_POOL_SIZE_DIRTY)


/******************************************************************************
 Save States
******************************************************************************/

extern bool g_texGhost;   // defined below (Spikeout ghost texture pages)

// 11/23: the ghost memory is two 2048x2048 sheets: [0] level 0 (the costumes sit in its mipmap quadrant), [1] the
// reduced levels (levels 1.. at their usual mipmap places). In one sheet a costume's level-1 data landed on another
// costume's level 0, and a state load (which sends whole sheets to the renderer) showed the overwritten data far off.
static const size_t kGhostTexels = 2048 * 2048;
static const size_t kGhostBytes = 2 * kGhostTexels * sizeof(uint16_t);

void CReal3D::SaveState(CBlockFile *SaveState)
{
  SaveState->NewBlock("Real3D", __FILE__);

  SaveState->Write(memoryPool, MEM_POOL_SIZE_RW); // Don't write out read-only snapshots or dirty page arrays
  SaveState->Write(&fifoIdx, sizeof(fifoIdx));
  SaveState->Write(m_vromTextureFIFO, sizeof(m_vromTextureFIFO));

  SaveState->Write(&dmaSrc, sizeof(dmaSrc));
  SaveState->Write(&dmaDest, sizeof(dmaDest));
  SaveState->Write(&dmaLength, sizeof(dmaLength));
  SaveState->Write(&dmaData, sizeof(dmaData));
  SaveState->Write(&dmaUnknownReg, sizeof(dmaUnknownReg));
  SaveState->Write(&dmaStatus, sizeof(dmaStatus));
  SaveState->Write(&dmaConfig, sizeof(dmaConfig));

  // These used to be occupied by JTAG state
  SaveState->Write(m_internalRenderConfig, sizeof(m_internalRenderConfig));
  SaveState->Write(commandPortWritten);
  SaveState->Write(&m_pingPong, sizeof(m_pingPong));
  SaveState->Write(&m_modeword, sizeof(m_modeword));
  SaveState->Write(&m_vromTextureFIFOIdx, sizeof(m_vromTextureFIFOIdx));
  SaveState->Write(&m_configRegisters, sizeof(m_configRegisters));

  uint32_t polyUpdateBlockOffset = -1;
  uint32_t highCullUpdateBlockOffset = -1;

  // calculate block offsets in 32bit words
  if (m_polyUpdateBlock) {
      auto pStartAddr = cullingRAMLo + m_configRegisters.pingPongMemSize;
      polyUpdateBlockOffset = (uint32_t)((uint32_t*)m_polyUpdateBlock - pStartAddr);
  }
  if (m_highRamUpdateBlock) {
      auto pStartAddr = cullingRAMLo;
      highCullUpdateBlockOffset = (uint32_t)((uint32_t*)m_highRamUpdateBlock - pStartAddr);
  }

  SaveState->Write(&polyUpdateBlockOffset, sizeof(polyUpdateBlockOffset));
  SaveState->Write(&highCullUpdateBlockOffset, sizeof(highCullUpdateBlockOffset));

  // 11/14 Spikeout 8 players: the ghost texture pages (costumes of slots 4-7 etc., outside texture RAM) as a block of
  // their own, so states without it still load.
  if (g_texGhost && ghostRAM)
  {
    SaveState->NewBlock("Real3D Ghost", __FILE__);
    SaveState->Write(ghostRAM, 2048 * 2048 * sizeof(uint16_t));
    SaveState->NewBlock("Real3D Ghost Mip", __FILE__);   // 11/23: the reduced levels (own block: older exes skip it)
    SaveState->Write(ghostRAM + kGhostTexels, 2048 * 2048 * sizeof(uint16_t));
  }
}

void CReal3D::LoadState(CBlockFile *SaveState)
{
  if (Result::OKAY != SaveState->FindBlock("Real3D"))
  {
    ErrorLog("Unable to load Real3D GPU state. Save state file is corrupt.");
    return;
  }

  SaveState->Read(memoryPool, MEM_POOL_SIZE_RW);

  // 11/30 (owner): a saved state has the game's poster in it - swap it (level 0, wherever it is)
  if (g_posterSwap)
    PosterScanAll(textureRAM);   // 11/30 (owner): level 0 and its mipmaps

  // If multi-threaded, update read-only snapshots too
  if (m_gpuMultiThreaded)
    UpdateSnapshots(true);
  Render3D->UploadTextures(0, 0, 0, 2048, 2048);
  SaveState->Read(&fifoIdx, sizeof(fifoIdx));
  SaveState->Read(&m_vromTextureFIFO, sizeof(m_vromTextureFIFO));

  SaveState->Read(&dmaSrc, sizeof(dmaSrc));
  SaveState->Read(&dmaDest, sizeof(dmaDest));
  SaveState->Read(&dmaLength, sizeof(dmaLength));
  SaveState->Read(&dmaData, sizeof(dmaData));
  SaveState->Read(&dmaUnknownReg, sizeof(dmaUnknownReg));
  SaveState->Read(&dmaStatus, sizeof(dmaStatus));
  SaveState->Read(&dmaConfig, sizeof(dmaConfig));

  SaveState->Read(m_internalRenderConfig, sizeof(m_internalRenderConfig));
  SaveState->Read(&commandPortWritten);
  SaveState->Read(&m_pingPong, sizeof(m_pingPong));
  SaveState->Read(&m_modeword, sizeof(m_modeword));
  Render3D->SetSunClamp((m_modeword[static_cast<int>(CASIC::Name::Mars)] & 0x40000) == 0);
  Render3D->SetBlockCulling((m_modeword[static_cast<int>(CASIC::Name::Mercury)] & 4) == 4);
  SaveState->Read(&m_vromTextureFIFOIdx, sizeof(m_vromTextureFIFOIdx));
  SaveState->Read(&m_configRegisters, sizeof(m_configRegisters));

  uint32_t polyUpdateBlockOffset = 0;
  uint32_t highCullUpdateBlockOffset = 0;
  SaveState->Read(&polyUpdateBlockOffset, sizeof(polyUpdateBlockOffset));
  SaveState->Read(&highCullUpdateBlockOffset, sizeof(highCullUpdateBlockOffset));

  // use -1 to indicate null pointer
  if (polyUpdateBlockOffset == (uint32_t)-1) { m_polyUpdateBlock = nullptr;}
  else                                       { m_polyUpdateBlock = (UpdateBlock*)(cullingRAMLo + m_configRegisters.pingPongMemSize + polyUpdateBlockOffset); }

  if (highCullUpdateBlockOffset == (uint32_t)-1) { m_highRamUpdateBlock = nullptr; }
  else                                           { m_highRamUpdateBlock = (UpdateBlock*)(cullingRAMLo + highCullUpdateBlockOffset); }

  // 11/14 ghost texture pages: from the state if it has them, else cleared (stale costumes of the old session would
  // show otherwise); then the whole sheet (all 4 banks) is sent to the renderer again.
  if (g_texGhost && ghostRAM)
  {
    if (Result::OKAY == SaveState->FindBlock("Real3D Ghost"))
      SaveState->Read(ghostRAM, 2048 * 2048 * sizeof(uint16_t));
    else
      memset(ghostRAM, 0, 2048 * 2048 * sizeof(uint16_t));
    // 11/23: the reduced levels; a state from before has them mixed into the one sheet - take that (as it was)
    if (Result::OKAY == SaveState->FindBlock("Real3D Ghost Mip"))
      SaveState->Read(ghostRAM + kGhostTexels, 2048 * 2048 * sizeof(uint16_t));
    else
      memcpy(ghostRAM + kGhostTexels, ghostRAM, 2048 * 2048 * sizeof(uint16_t));
    if (ghostRAMRO) memcpy(ghostRAMRO, ghostRAM, kGhostBytes);
    ghostDirty = false;
    Render3D->UploadTextures(0, 0, 0, 2048, 2048);
  }

}


/******************************************************************************
 Rendering
******************************************************************************/


void CReal3D::BeginVBlank()
{
    // need to grab a copy at the start of the frame so we can see if it's flipped
    m_pingPongCopy = m_pingPong;

    // sync any update buffers
    SyncBufferedMem(m_highRamUpdateBlock, cullingRAMLo, cullingRAMHi, cullingRAMHiDirty);
    SyncBufferedMem(m_polyUpdateBlock, cullingRAMLo + m_configRegisters.pingPongMemSize, polyRAM, polyRAMDirty);

    // update write pointers
    m_polyUpdateBlock = nullptr;
    m_highRamUpdateBlock = nullptr;

    // update any textures if they were written after the ping_pong time.
    if (commandPortWritten) {
        FlushTextures();
    }

    // check to see if a complete frame was written after the ping_pong time
    if (m_tilegenDrawFrame && commandPortWritten) {
        DrawFrame();
    }
}

void CReal3D::EndVBlank(void)
{
  error = false;  // clear error (just needs to be done once per frame)
}

void CReal3D::FlipPingPongBit(void)
{
    m_pingPong = !m_pingPong;

    // this is the last time writes can happen for this frame, any writes after are buffered for the next frame
    // so we reset drawing flags here
    m_tilegenDrawFrame = false;
    commandPortWritten = false;
}

uint32_t CReal3D::SyncSnapshots(void)
{
  if (!m_gpuMultiThreaded)
    return 0;

  // Update read-only queue
  queuedUploadTexturesRO = queuedUploadTextures;
  queuedUploadTextures.clear();

  Render3D->SetBlockCulling(m_blockCullingRO);

  // Update read-only snapshots
  return UpdateSnapshots(false);
}

uint32_t CReal3D::UpdateSnapshot(bool copyWhole, uint8_t *src, uint8_t *dst, unsigned size, uint8_t *dirty)
{
  unsigned dirtySize = DIRTY_SIZE(size);
  if (copyWhole)
  {
    // If updating whole region, then just copy all data in one go
    memcpy(dst, src, size);
    memset(dirty, 0, dirtySize);
    return size;
  }
  else
  {
    // Otherwise, loop through dirty pages array to find out what needs to be updated and copy only those parts
    uint32_t copied = 0;
    uint8_t *pSrc = src;
    uint8_t *pDst = dst;
    for (unsigned i = 0; i < dirtySize; i++)
    {
      uint8_t d = dirty[i];
      if (d)
      {
        for (unsigned j = 0; j < 8; j++)
        {
          if (d&1)
          {
            // If not at very end of region, then copy an extra 4 bytes to allow for a possible 32-bit overlap
            uint32_t toCopy = (i < dirtySize - 1 || j < 7 ? PAGE_SIZE + 4 : PAGE_SIZE);
            memcpy(pDst, pSrc, toCopy);
            copied += toCopy;
          }
          d >>= 1;
          pSrc += PAGE_SIZE;
          pDst += PAGE_SIZE;
        }
        dirty[i] = 0;
      }
      else
      {
        pSrc += 8 * PAGE_SIZE;
        pDst += 8 * PAGE_SIZE;
      }
    }
    return copied;
  }
}

void CReal3D::SyncBufferedMem(UpdateBlock* updateBlock, uint32_t* updateBuffer, uint32_t* dst, uint8_t* dirty)
{
    if (updateBlock) {                          // this is a pointer to the end of the buffer, or null if no data

        auto ub = (UpdateBlock*)updateBuffer;   // this takes us back to the start

        while (true) {

            auto count      = ub->Count();
            auto startAddr  = ub->startAddr;

            for (auto i = 0u; i < count; i++) {

                auto addr = startAddr + i;
                dst[addr] = ub->data[i];

                if (m_gpuMultiThreaded) {
                    MARK_DIRTY(dirty, (addr*4));
                }
            }

            if (ub == updateBlock) break;      // last block

            ub = ub->Next();    
        }
    }
}

// 11/26 (owner: find the life-up texture): ini VromTexLog = 1 -> vromtex.txt, every different texture upload once
// (VROM ones: word address and header; FIFO ones: header, the last DMA, data into vromtex.bin as u32 header,
// u32 words, words). Debug only.
static FILE *s_vromTexLog = nullptr;
static bool s_vromTexLogOn = false;
static std::set<uint64_t> s_vromTexSeen;
static FILE *s_texBin = nullptr;
static uint32_t s_lastDmaSrc = 0, s_lastDmaDst = 0, s_lastDmaLen = 0;

void CReal3D::FlushTextures()
{
    // Upload textures (if any)
    if (fifoIdx > 2) // If the texture header/data aren't present, discard the texture (prevents garbage textures in Ski Champ)
    {
        for (uint32_t i = 0; i < fifoIdx - 2; )
        {
            uint32_t size = 2 + textureFIFO[i + 0] / 2;
            size /= 4;
            uint32_t header = textureFIFO[i + 1]; // texture information header

            // Spikeout seems to be uploading 0 length textures
            if (0 == size)
            {
                DebugLog("Real3D: 0-length texture upload @ PC=%08X (%08X %08X %08X)\n", ppc_get_pc(), textureFIFO[i + 0], textureFIFO[i + 1], textureFIFO[i + 2]);
                break;
            }

            if (s_vromTexLogOn)
            {
              uint64_t h = 1469598103934665603ull;
              for (uint32_t k = 0; k < size; k++) { h ^= textureFIFO[i + k]; h *= 1099511628211ull; }
              if (s_vromTexSeen.insert(h).second)
              {
                if (!s_vromTexLog) s_vromTexLog = fopen("vromtex.txt", "w");
                if (!s_texBin) s_texBin = fopen("vromtex.bin", "wb");
                if (s_vromTexLog)
                {
                  fprintf(s_vromTexLog, "fifo header=%08X words=%u dma=%08X->%08X len=%X\n", header, size,
                    s_lastDmaSrc, s_lastDmaDst, s_lastDmaLen * 4);
                  fflush(s_vromTexLog);
                }
                if (s_texBin)
                {
                  uint32_t n = size - 2;
                  fwrite(&header, 4, 1, s_texBin); fwrite(&n, 4, 1, s_texBin); fwrite(&textureFIFO[i + 2], 4, n, s_texBin);
                  fflush(s_texBin);
                }
              }
            }
            UploadTexture(header, (uint16_t*)&textureFIFO[i + 2]);
            DebugLog("Real3D: Texture upload completed: %X bytes (%X)\n", size * 4, textureFIFO[i + 0]);

            i += size;
        }
    }

    // Reset texture FIFO
    fifoIdx = 0;
}

bool CReal3D::PollPingPong()
{
    return m_pingPong != m_pingPongCopy;
}

void CReal3D::DrawFrame()
{
    // on real h/w the frame should start drawing here
    // we are drawing at the end of the frame time which does the same

    m_tilegenDrawFrame = false;
    commandPortWritten = false;

    // we need the block culling state when a frame has been triggered for rendering
    m_blockCullingRO = (m_modeword[static_cast<int>(CASIC::Name::Mercury)] & 4) == 4;

    // todo figure out what exactly happens if a frame hasn't been triggered for rendering
    // are we just drawing the previous frame that's left in the buffer
    // or are we triggering white to draw

    if (!m_gpuMultiThreaded) {
        Render3D->SetBlockCulling(m_blockCullingRO);
    }
}

void CReal3D::TilegenDrawFrame(uint32_t flags)
{
    m_tilegenDrawFrame = true;

    bool pingPongFlipped = PollPingPong();

    if (!pingPongFlipped) {
        if (commandPortWritten) {
            DrawFrame();
        }
    }
}

uint32_t CReal3D::UpdateSnapshots(bool copyWhole)
{
  // Update all memory region snapshots
  uint32_t cullLoCopied  = UpdateSnapshot(copyWhole, (uint8_t*)cullingRAMLo, (uint8_t*)cullingRAMLoRO, 0x400000, cullingRAMLoDirty);
  uint32_t cullHiCopied  = UpdateSnapshot(copyWhole, (uint8_t*)cullingRAMHi, (uint8_t*)cullingRAMHiRO, 0x100000, cullingRAMHiDirty);
  uint32_t polyCopied    = UpdateSnapshot(copyWhole, (uint8_t*)polyRAM,      (uint8_t*)polyRAMRO,      0x400000, polyRAMDirty);
  uint32_t textureCopied = UpdateSnapshot(copyWhole, (uint8_t*)textureRAM,   (uint8_t*)textureRAMRO,   0x800000, textureRAMDirty);
  if (ghostRAM && ghostRAMRO && (ghostDirty || copyWhole)) { memcpy(ghostRAMRO, ghostRAM, kGhostBytes); ghostDirty = false; textureCopied += kGhostBytes; }   // 11/23: level 0 + reduced levels
  //printf("Read3D copied - cullLo:%4uK, cullHi:%4uK, poly:%4uK, texture:%4uK\n", cullLoCopied / 1024, cullHiCopied / 1024, polyCopied / 1024, textureCopied / 1024);
  return cullLoCopied + cullHiCopied + polyCopied + textureCopied;
}

void CReal3D::BeginFrame(void)
{
  // If multi-threaded, perform now any queued texture uploads to renderer before rendering begins
  if (m_gpuMultiThreaded)
  {
    for (const auto &it : queuedUploadTexturesRO) {
      Render3D->UploadTextures(it.level, it.x, it.y, it.width, it.height);
    }

    // done syncing data
    queuedUploadTexturesRO.clear();
  }

  Render3D->BeginFrame();
}

void CReal3D::RenderFrame(void)
{
    Render3D->RenderFrame();
}

void CReal3D::EndFrame(void)
{
  Render3D->EndFrame();
}


/******************************************************************************
 Texture Uploading and Decoding
******************************************************************************/

bool g_texGhost = false;   // Spikeout 8 players + New3D: ghost texture pages on (set in Model3.cpp)

void CReal3D::DumpRaw(FILE *f) const
{
  auto sec = [f](const char *name, const void *p, uint32_t len) {
    char n[8] = {}; strncpy(n, name, 8); fwrite(n, 1, 8, f);
    if (!p) len = 0;
    fwrite(&len, 4, 1, f); if (len) fwrite(p, 1, len, f);
  };
  sec("CULLLO",   cullingRAMLo,   0x400000);
  sec("CULLHI",   cullingRAMHi,   0x100000);
  sec("POLY",     polyRAM,        0x400000);
  sec("CULLLOro", cullingRAMLoRO, 0x400000);
  sec("CULLHIro", cullingRAMHiRO, 0x100000);
  sec("POLYro",   polyRAMRO,      0x400000);
}

// Mipmap coordinates for each reduction level (within a single 2048x1024 page)

static constexpr int mipXBase[] = { 0, 1024, 1536, 1792, 1920, 1984, 2016, 2032, 2040, 2044, 2046, 2047 };
static constexpr int mipYBase[] = { 0, 512, 768, 896, 960, 992, 1008, 1016, 1020, 1022, 1023 };
static constexpr int mipDivisor[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024 };

// 11/30 (owner): the swapped textures' places (page, y, x of level 0 -> which swap) - a later "mipmaps only" upload there is swapped too
static std::map<uint32_t, int> s_posterPlaces;
static void PosterWriteLevels(int i, uint16_t *tex, unsigned x, unsigned y, unsigned page)
{
  unsigned w = s_swaps[i].size, h = s_swaps[i].size;
  PosterWrite(i, tex, x, y + page * 1024, w, h);
  for (int l = 1; w >= 4 && h >= 4; l++)   // the same places as UploadTexture's mipmap loop
  {
    w /= 2; h /= 2;
    PosterWrite(i, tex, mipXBase[l] + x / mipDivisor[l], mipYBase[l] + y / mipDivisor[l] + page * 1024, w, h);
  }
}
void PosterScanAll(uint16_t *tex)
{
  for (int i = 0; i < kSwapCount; i++)
  {
    const unsigned sz = s_swaps[i].size;
    for (unsigned page = 0; page < 2; page++)
      for (unsigned y = 0; y + sz <= 1024; y += 32)
        for (unsigned x = 0; x + sz <= 2048; x += 32)
          if (PosterHash(tex, x, y + page * 1024, sz) == s_swaps[i].hash && PosterLoad(i))
          {
            s_posterPlaces[(page << 24) | (y << 12) | x] = i;
            PosterWriteLevels(i, tex, x, y, page);
          }
  }
}

// Tables of texel offsets corresponding to an NxN texel texture tile

static constexpr unsigned decode8x8[64] =
{
   1, 0, 5, 4, 9, 8,13,12,
   3, 2, 7, 6,11,10,15,14,
  17,16,21,20,25,24,29,28,
  19,18,23,22,27,26,31,30,
  33,32,37,36,41,40,45,44,
  35,34,39,38,43,42,47,46,
  49,48,53,52,57,56,61,60,
  51,50,55,54,59,58,63,62
};

static constexpr unsigned decode8x4[32] =
{
   1, 0, 5, 4,
   3, 2, 7, 6,
   9, 8,13,12,
  11,10,15,14,
  17,16,21,20,
  19,18,23,22,
  25,24,29,28,
  27,26,31,30
};

static constexpr unsigned decode8x2[16] =
{
   1, 0,
   3, 2,
   5, 4,
   7, 6,
   9, 8,
  11, 10,
  13, 12,
  15, 14
};

/******************************************************************************
 Spikeout 8 players: new costume colours for slots 4-7 (11/14)

 The game uploads a player's costume as 10 pieces of 128x128 (16-bit, mipmapped) to the slot's place in texture
 RAM; slots 4-7 wrap round to the same 4 colours as 0-3. Here an upload whose header is one of a slot 4-7 piece
 headers, and whose data is that piece of one of the 16 ROM costumes (character c, colour k), is replaced by the
 same piece of a new picture for colour 4+k. The ROM is not touched; only what is drawn changes (not link-synced data).

 11/17 (owner): the new pictures are made at start-up from the player's own ROM (CsRecolor), so no SEGA picture is
 built into the exe or shipped with it. Was: BMPs in a costume folder (11/14), then built into the exe (11/17).
******************************************************************************/

bool g_costumeSwap = false;

bool g_costumeSpikeJr = false;                        // 11/23 SpikeJr=1: every Jr (Spike) in the 1P colour - no new colours for Spike
static uint32_t s_csHdr[8][10];                       // slot 0-7 piece headers (11/14 col8: was 4-7)
static const uint8_t *s_csRam = nullptr;              // PPC RAM: the colour bytes fa_player +0xA0 + slot (11/14 col8)
static const uint16_t *s_csOrig[4][4] = {};           // [character][colour] ROM costume data, texture-FIFO order
static const int CS_NEW = 12;                          // 12/06 CostumeRandom: new looks 4-15 (was 4-7)
static std::vector<uint16_t> s_csNew[4][CS_NEW][10];  // [character][new look - 4][piece], encoded like the FIFO
static unsigned s_csHits = 0, s_csMiss = 0;
static const unsigned CS_PIECE = 21840;               // 128x128 + mipmaps 64..4 in the ROM

static void CsTileWalk(unsigned w, unsigned h, const std::function<void(unsigned idx, unsigned x, unsigned y)> &f)
{
  const unsigned tileX = (std::min)(8u, w), tileY = (std::min)(8u, h);
  const unsigned *dec = (tileX == 8) ? decode8x8 : (tileX == 4) ? decode8x4 : decode8x2;
  unsigned base = 0;
  for (unsigned y = 0; y < h; y += tileY)
    for (unsigned x = 0; x < w; x += tileX)
    {
      for (unsigned yy = 0; yy < tileY; yy++)
        for (unsigned xx = 0; xx < tileX; xx++)
          f(base + dec[yy * tileX + xx], x + xx, y + yy);
      base += tileX * tileY;
    }
}

// 11/17 (owner): the new costume pictures are made here from the 4 ROM colours of the character, exactly like the
// old tools (costume_dump.py + costume_recolor.py) made the BMPs: the costume texels are those that differ (more than
// 16 in a channel, 8-bit) between red and any other ROM colour; they take their shading (HSV value / saturation) from
// red and the hue / saturation of the new colour. Everything else (face, skin) stays as in red.
// rgb: 640x256 (the dump's layout, the 10 pieces placed by slot 0's headers), 8-bit RGB.
struct CsNewColour { double hue, satScale, valA, valB; };
static const CsNewColour kCsNew[CS_NEW] = {   // looks 4-7: pink, purple, grey (11/14: almost black), white
  { 330.0 / 360.0, 0.55, 0.20, 0.85 },
  { 275.0 / 360.0, 0.85, 0.00, 0.95 },
  { 0.0,           0.00, 0.03, 0.27 },
  { 0.0,           0.00, 0.45, 0.60 },
  // 12/06 (owner: new colours, CostumeRandom): 8-15 yellow, lime, mint, cyan, navy, brown, maroon, olive
  {  55.0 / 360.0, 1.00, 0.15, 0.90 },
  {  90.0 / 360.0, 0.90, 0.05, 0.90 },
  { 160.0 / 360.0, 0.80, 0.05, 0.85 },
  { 188.0 / 360.0, 0.90, 0.10, 0.90 },
  { 230.0 / 360.0, 0.90, 0.00, 0.45 },
  {  25.0 / 360.0, 0.80, 0.00, 0.50 },
  { 350.0 / 360.0, 0.90, 0.00, 0.45 },
  {  65.0 / 360.0, 0.80, 0.00, 0.50 },
};

static inline uint8_t Cs5to8(unsigned v) { return (uint8_t) (v * 255 / 31); }

// The ROM picture of one colour as 640x256 8-bit RGB (level 0 of each piece).
static void CsRomPicture(const uint16_t *orig, const unsigned px[10], const unsigned py[10], std::vector<uint8_t> &rgb)
{
  rgb.assign(640 * 256 * 3, 0);
  for (int i = 0; i < 10; i++)
  {
    const uint16_t *src = orig + (size_t) i * CS_PIECE;
    CsTileWalk(128, 128, [&](unsigned idx, unsigned x, unsigned y) {
      const uint16_t v = src[idx];
      uint8_t *q = &rgb[((py[i] + y) * 640 + px[i] + x) * 3];
      q[0] = Cs5to8((v >> 10) & 31); q[1] = Cs5to8((v >> 5) & 31); q[2] = Cs5to8(v & 31);
    });
  }
}

// colorsys.hsv_to_rgb (Python), same arithmetic in double
static void CsHsvToRgb(double h, double s, double v, double &r, double &g, double &b)
{
  if (s == 0.0) { r = g = b = v; return; }
  int i = (int) (h * 6.0);
  const double f = (h * 6.0) - i, p = v * (1.0 - s), q = v * (1.0 - s * f), t = v * (1.0 - s * (1.0 - f));
  switch (i % 6)
  {
  case 0: r = v; g = t; b = p; break;
  case 1: r = q; g = v; b = p; break;
  case 2: r = p; g = v; b = t; break;
  case 3: r = p; g = q; b = v; break;
  case 4: r = t; g = p; b = v; break;
  default: r = v; g = p; b = q; break;
  }
}

// var[0..3]: the ROM pictures red, blue, green, orange; out: the picture of new colour 4+k
static void CsRecolor(const std::vector<uint8_t> var[4], int k, std::vector<uint8_t> &out)
{
  const CsNewColour &nc = kCsNew[k];
  const std::vector<uint8_t> &red = var[0];
  out = red;
  for (size_t t = 0; t < 640 * 256; t++)
  {
    const uint8_t *a = &red[t * 3];
    bool costume = false;
    for (int j = 1; j < 4 && !costume; j++)
      for (int ch = 0; ch < 3; ch++)
        if (std::abs((int) a[ch] - (int) var[j][t * 3 + ch]) > 16) { costume = true; break; }
    if (!costume)
      continue;
    // colorsys.rgb_to_hsv: only s and v are used (the hue is the new colour's)
    const double R = a[0] / 255.0, G = a[1] / 255.0, B = a[2] / 255.0;
    const double maxc = (std::max)(R, (std::max)(G, B)), minc = (std::min)(R, (std::min)(G, B));
    const double v = maxc, s = (minc == maxc) ? 0.0 : (maxc - minc) / maxc;
    const double v2 = (std::min)(1.0, nc.valA + nc.valB * v), s2 = (std::min)(1.0, s * nc.satScale);
    double r, g, b;
    CsHsvToRgb(nc.hue, s2, v2, r, g, b);
    out[t * 3] = (uint8_t) (int) (r * 255 + .5); out[t * 3 + 1] = (uint8_t) (int) (g * 255 + .5); out[t * 3 + 2] = (uint8_t) (int) (b * 255 + .5);
  }
}

// hdrSlot0: slot 0's 10 piece headers (the picture layout); hdr: slots 0-7; orig: ROM costumes [character][colour]
// 11/14 col8 (user): the game now gives same-character players colours 0-7 in pick order on any slot (red blue green
// orange pink purple black white); the ROM costume is fetched with colour & 3. An upload to slot s is swapped when that
// slot's colour byte (fa_player +0xA0 + s) is 4-7: ROM colour k -> new colour 4+k. Was: every upload to slots 4-7.
void Real3DCostumeSwapSetup(const uint32_t hdrSlot0[10], const uint32_t hdr[8][10], const uint16_t *const orig[4][4], const uint8_t *ram)
{
  static const char *names[4] = { "spike", "white", "linda", "tenshin" };
  memcpy(s_csHdr, hdr, sizeof(s_csHdr)); s_csRam = ram;
  for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) s_csOrig[c][k] = orig[c][k];
  unsigned bx0 = 4096, by0 = 4096;
  for (int i = 0; i < 10; i++) { bx0 = (std::min)(bx0, 32 * (hdrSlot0[i] & 0x3F)); by0 = (std::min)(by0, 32 * ((hdrSlot0[i] >> 7) & 0x1F)); }
  unsigned ppx[10], ppy[10];
  for (int i = 0; i < 10; i++) { ppx[i] = 32 * (hdrSlot0[i] & 0x3F) - bx0; ppy[i] = 32 * ((hdrSlot0[i] >> 7) & 0x1F) - by0; }
  unsigned loaded = 0;
  for (int c = 0; c < 4; c++)
  {
    for (int k = 0; k < CS_NEW; k++)
      for (int i = 0; i < 10; i++) s_csNew[c][k][i].clear();
    if (!orig[c][0] || !orig[c][1] || !orig[c][2] || !orig[c][3]) { ErrorLog("CostumeSwap: ROM costumes of %s not found.", names[c]); continue; }
    std::vector<uint8_t> var[4];
    for (int j = 0; j < 4; j++) CsRomPicture(orig[c][j], ppx, ppy, var[j]);
    for (int k = 0; k < CS_NEW; k++)
    {
      std::vector<uint8_t> rgb;
      CsRecolor(var, k, rgb);
      const int w = 640;
      for (int i = 0; i < 10; i++)
      {
        const unsigned px = 32 * (hdrSlot0[i] & 0x3F) - bx0, py = 32 * ((hdrSlot0[i] >> 7) & 0x1F) - by0;
        const uint16_t *src = orig[c][k & 3] + (size_t) i * CS_PIECE;   // 12/06: looks 8-15 take the ROM top bits / unchanged texels of colour k & 3 (the same in every colour)
        // original levels 128..4 (for the top bit of each texel), linear
        std::vector<uint16_t> ol[6]; unsigned so = 0;
        for (int lv = 0, sz = 128; lv < 6; lv++, sz /= 2)
        {
          ol[lv].assign(sz * sz, 0);
          CsTileWalk(sz, sz, [&](unsigned idx, unsigned x, unsigned y) { ol[lv][y * sz + x] = src[so + idx]; });
          so += sz * sz;
        }
        // new levels: top from the new picture, each smaller one the 2x2 average of the one above; top bit from the ROM
        std::vector<uint16_t> &out = s_csNew[c][k][i];
        out.assign(CS_PIECE + 4, 0);
        std::vector<uint32_t> r(128 * 128), g(128 * 128), b(128 * 128);
        for (unsigned y = 0; y < 128; y++)
          for (unsigned x = 0; x < 128; x++)
          {
            const uint8_t *q = &rgb[((py + y) * w + px + x) * 3];
            r[y * 128 + x] = q[0] >> 3; g[y * 128 + x] = q[1] >> 3; b[y * 128 + x] = q[2] >> 3;
          }
        // 11/14: texels the new colour leaves as they are (face, skin - and Spike's other-format pictures, Spike Jr?,
        // which only look like noise as 16-bit) keep the ROM data on every level: averaging them as 1555 broke the
        // ROM's own mipmaps of those pictures. A smaller texel is the ROM one when its whole block above is unchanged.
        std::vector<uint8_t> chg(128 * 128);
        for (unsigned t = 0; t < 128 * 128; t++)
          chg[t] = (uint16_t) (r[t] << 10 | g[t] << 5 | b[t]) != (ol[0][t] & 0x7FFF);
        unsigned oo = 0;
        for (int lv = 0, sz = 128; sz >= 2; lv++, sz /= 2)
        {
          if (lv > 0)
          {
            std::vector<uint32_t> r2(sz * sz), g2(sz * sz), b2(sz * sz);
            for (int y = 0; y < sz; y++)
              for (int x = 0; x < sz; x++)
              {
                const int s2 = sz * 2, a = (2 * y) * s2 + 2 * x;
                r2[y * sz + x] = (r[a] + r[a + 1] + r[a + s2] + r[a + s2 + 1] + 2) / 4;
                g2[y * sz + x] = (g[a] + g[a + 1] + g[a + s2] + g[a + s2 + 1] + 2) / 4;
                b2[y * sz + x] = (b[a] + b[a + 1] + b[a + s2] + b[a + s2 + 1] + 2) / 4;
              }
            r.swap(r2); g.swap(g2); b.swap(b2);
          }
          const int olv = lv < 6 ? lv : 5, osz = 128 >> olv;
          CsTileWalk(sz, sz, [&](unsigned idx, unsigned x, unsigned y) {
            const unsigned ox = (std::min)((unsigned) osz - 1, x << (lv - olv)), oy = (std::min)((unsigned) osz - 1, y << (lv - olv));
            const uint16_t top = ol[olv][oy * osz + ox] & 0x8000;
            bool same = lv < 6;
            for (unsigned by = 0; same && by < (1u << lv); by++)
              for (unsigned bx = 0; bx < (1u << lv); bx++)
                if (chg[((y << lv) + by) * 128 + (x << lv) + bx]) { same = false; break; }
            if (oo + idx < out.size()) out[oo + idx] = same ? ol[lv][y * sz + x] : (uint16_t) (top | r[y * sz + x] << 10 | g[y * sz + x] << 5 | b[y * sz + x]); });
          oo += sz * sz;
        }
      }
      loaded++;
    }
  }
  g_costumeSwap = loaded > 0;
  InfoLog("CostumeSwap: %u of %d new costumes made from the ROM", loaded, 4 * CS_NEW);
}

static const uint16_t *CostumeSwapData(uint32_t header, const uint16_t *texData)
{
  for (int s = 0; s < 8; s++)
    for (int i = 0; i < 10; i++)
    {
      if (s_csHdr[s][i] != header) continue;
      unsigned col = 0;
      if (s_csRam)
      {
        uint32_t fa = *(const uint32_t *) &s_csRam[0x104114];                 // fa_player (SDA -0x3eec)
        if (fa >= 0x100000 && fa < 0x7FFF00) col = s_csRam[(fa + 0xA0 + s) ^ 3];
        const uint8_t lk = s_csRam[(0x0FE0 + s) ^ 3];                         // 12/06 CostumeRandom: the look 0-15 (+1; 0 = none)
        if (lk >= 1 && lk <= 16) col = lk - 1u;
      }
      if (col > 15) return texData;                                            // not set: as it is
      for (int c = 0; c < 4; c++)
        for (int k = 0; k < 4; k++)
        {
          if (c == 0 && g_costumeSpikeJr) continue;                            // 11/23: Spike = Jr stays in the ROM colour (1P)
          const uint16_t *o = s_csOrig[c][k];
          if (!o || memcmp(texData, o + (size_t) i * CS_PIECE, CS_PIECE * sizeof(uint16_t)) != 0) continue;   // 11/14: the whole piece - the first 64 texels are the same in several colours on some pieces (a grey Spike got a pink waist)
          // 12/06: look 0-3 = that ROM colour (the game sent colour byte & 3), 4-15 = a new picture
          const uint16_t *to = col < 4 ? (s_csOrig[c][col] ? s_csOrig[c][col] + (size_t) i * CS_PIECE : nullptr) : (s_csNew[c][col - 4][i].empty() ? nullptr : s_csNew[c][col - 4][i].data());
          if (!to) return texData;
          if ((s_csHits++ & 63) == 0) InfoLog("CostumeSwap: slot %d piece %d = character %d colour %d -> look %u (%u swaps)", s, i, c, k, col, s_csHits);
          return to;
        }
      if ((s_csMiss++ & 63) == 0) InfoLog("CostumeSwap: slot %d piece %d (colour %u) upload matched no ROM costume (%u)", s, i, col, s_csMiss);
      return texData;
    }
  return texData;
}

void CReal3D::StoreTexture(unsigned level, unsigned xPos, unsigned yPos, unsigned width, unsigned height, const uint16_t *texData, bool sixteenBit, bool writeLSB, bool writeMSB, uint32_t &texDataOffset)
{
  const uint32_t tileX = (std::min)(8u, width);
  const uint32_t tileY = (std::min)(8u, height);

  const unsigned* const decode = (tileX == 8) ? decode8x8 : (tileX == 4) ? decode8x4 : (tileX == 2) ? decode8x2 : nullptr;

  texDataOffset = 0;

  // Ghost upload (Spikeout costumes in a mipmap quadrant): write to the ghost pages; the renderer sees them as pages 2-3
  uint16_t *const dst = m_ghostUpload ? (level > 0 ? ghostRAM + kGhostTexels : ghostRAM) : textureRAM;   // 11/23: levels 1.. in the mip sheet
  const bool markDirty = m_gpuMultiThreaded && !m_ghostUpload;
  if (m_ghostUpload) ghostDirty = true;

  if (sixteenBit)  // 16-bit textures
  {
    // Outer 2 loops: NxN tiles
    for (uint32_t y = yPos; y < (yPos + height); y += tileY)
    {
      for (uint32_t x = xPos; x < (xPos + width); x += tileX)
      {
        // Inner 2 loops: NxN texels for the current tile
        uint32_t destOffset = y * 2048 + x;
        for (uint32_t yy = 0; yy < tileY; yy++)
        {
          for (uint32_t xx = 0; xx < tileX; xx++)
          {
            if (markDirty)
              MARK_DIRTY(textureRAMDirty, destOffset * 2);

            dst[destOffset++] = texData[decode[yy * tileX + xx]];

            texDataOffset++;
          }
          destOffset += 2048 - tileX; // next line
        }
        texData += tileY * tileX; // next tile
      }
    }
  }
  else  // 8-bit textures
  {
    /*
     * 8-bit textures appear to be unpacked into 16-bit words in the
     * texture RAM. Oddly, the rows of the decoding table seem to be
     * swapped.
     */

    if (writeLSB && writeMSB)  // write to both?
      DebugLog("Observed 8-bit texture with byte_select=3!");

    // Outer 2 loops: NxN tiles
    const uint8_t byteSelect = (uint8_t)writeLSB | ((uint8_t)writeMSB << 1);
    static constexpr uint16_t byteMask[4] = {0xFFFF, 0xFF00, 0x00FF, 0x0000};
    const uint32_t offset = std::max(1u, (tileY * tileX) / 2);
    for (uint32_t y = yPos; y < (yPos + height); y += tileY)
    {
      for (uint32_t x = xPos; x < (xPos + width); x += tileX)
      {
        // Inner 2 loops: NxN texels for the current tile
        uint32_t destOffset = y * 2048 + x;
        for (uint32_t yy = 0; yy < tileY; yy++)
        {
          for (uint32_t xx = 0; xx < tileX; xx++)
          {
            if (writeLSB | writeMSB) {
              if (markDirty)
                MARK_DIRTY(textureRAMDirty, destOffset * 2);
              dst[destOffset] &= byteMask[byteSelect];
              const uint8_t shift = (8 * ((xx & 1) ^ 1));
              const uint8_t index = (yy ^ 1) * tileX + (xx ^ 1) - (tileX & 1);

              uint16_t tempData = (texData[decode[index] / 2] >> shift) & 0xFF;

              tempData |= tempData << 8;
              tempData &= byteMask[byteSelect] ^ 0xFFFF;
              dst[destOffset] |= tempData;
            }
            destOffset++;
          }
          destOffset += 2048 - tileX; // next line
        }
        texData += offset; // next tile
        texDataOffset += offset; // next tile
      }
    }
  }

  // 11/30 (owner): the FIREHORSE poster -> poster.png (level 0 decides, the later levels of the same upload follow)
  if (g_posterSwap && sixteenBit && !m_ghostUpload)
  {
    if (level == 0)
    {
      m_posterUpload = PosterMatch(textureRAM, xPos, yPos, width, height);
      if (m_posterUpload >= 0) s_posterPlaces[((yPos / 1024) << 24) | ((yPos % 1024) << 12) | xPos] = m_posterUpload;
      // 12/02 (owner): the poster can come inside a bigger upload (live play: never a 64x64 one of its own) - look for the
      // swapped textures at every 32 inside it; their mipmap levels of this upload follow below
      s_posterSubs.clear(); s_posterSubX = xPos; s_posterSubY = yPos;
      if (m_posterUpload < 0)
        for (int i = 0; i < kSwapCount; i++)
        {
          const unsigned sz = s_swaps[i].size;
          if (width < sz || height < sz || (width == sz && height == sz)) continue;
          for (unsigned y = 0; y + sz <= height; y += 32)
            for (unsigned x = 0; x + sz <= width; x += 32)
              if (xPos + x + sz <= 2048 && PosterHash(textureRAM, xPos + x, yPos + y, sz) == s_swaps[i].hash && PosterLoad(i))
              {
                s_posterSubs.push_back({ i, x, y });
                const unsigned ay = yPos + y;
                s_posterPlaces[((ay / 1024) << 24) | ((ay % 1024) << 12) | (xPos + x)] = i;
              }
        }
    }
    if (m_posterUpload >= 0)
      PosterWrite(m_posterUpload, textureRAM, xPos, yPos, width, height);
    for (const PosterSub &u : s_posterSubs)
    {
      const unsigned sz = s_swaps[u.i].size >> level;
      if (sz == 0) continue;
      const unsigned sx = xPos + (u.x >> level), sy = yPos + (u.y >> level);
      if (sx + sz <= 2048 && (u.x >> level) + sz <= width && (u.y >> level) + sz <= height) PosterWrite(u.i, textureRAM, sx, sy, sz, sz);
    }
  }

  // Signal to renderer that textures have changed
  // TO-DO: mipmaps? What if a game writes non-mipmap textures to mipmap area?
  if (m_gpuMultiThreaded)
  {
    // If multi-threaded, then queue calls to UploadTextures for render thread to perform at beginning of next frame
    QueuedUploadTextures upl;
    upl.level = level;
    upl.x = xPos;
    upl.y = yPos + (m_ghostUpload ? 2048 : 0);
    upl.width = width;
    upl.height = height;
    queuedUploadTextures.push_back(upl);
  }
  else
    Render3D->UploadTextures(level, xPos, yPos + (m_ghostUpload ? 2048 : 0), width, height);
}

/*
Texture header:
-------- -------- -------- --xxxxxx X-position
-------- -------- ----xxxx x------- Y-position
-------- -------x xx------ -------- Width
-------- ----xxx- -------- -------- Height
-------- ---x---- -------- -------- Texture page
-------- --x----- -------- -------- Write 8-bit data to the lower byte of texel
-------- -x------ -------- -------- Write 8-bit data to the upper byte of texel
-------- x------- -------- -------- Bitdepth, 0 = 8-bit, 1 = 16-bit
xxxxxxxx -------- -------- -------- Texture type:
                                      0x00 = texture with mipmaps
                                      0x01 = texture without mipmaps
                                      0x02 = only mipmaps
                                      0x80 = possibly gamma table
*/

// Texture data will be in little endian format
// Debug: count of texture uploads per 32x32 block (64 x 64 blocks), dumped with DumpMemory
uint32_t g_texUploadMap[64 * 64];

void CReal3D::UploadTexture(uint32_t header, const uint16_t *texData)
{
  if (g_costumeSwap) texData = CostumeSwapData(header, texData);   // Spikeout slots 4-7: new costume colours (11/14)
  {
    uint32_t bx = header & 0x3F, by = ((header >> 7) & 0x1F) + 32 * ((header >> 20) & 1);
    uint32_t bw = 1u << ((header >> 14) & 7), bh = 1u << ((header >> 17) & 7);
    for (uint32_t j = by; j < by + bh && j < 64; j++)
      for (uint32_t i = bx; i < bx + bw && i < 64; i++)
        g_texUploadMap[j * 64 + i]++;
  }
  // Position: texture RAM is arranged as 2 2048x1024 texel sheets
  uint32_t x              = 32 * (header & 0x3F);
  uint32_t y              = 32 * ((header >> 7) & 0x1F);
  uint32_t page           = (header >> 20) & 1;
  uint32_t width          = 32 << ((header >> 14) & 7);
  uint32_t height         = 32 << ((header >> 17) & 7);
  uint32_t type           = (header >> 24) & 0xFF;
  bool     sixteenBit     = (header >> 23) & 0x1;
  bool     writeUpperByte = (header >> 22) & 0x1;
  bool     writeLowerByte = (header >> 21) & 0x1;
  uint32_t offset         = 0;

  s_posterSubs.clear();   // 12/02: subs found in an earlier upload never carry over
  {   // 11/30: its mipmaps alone
    auto it = s_posterPlaces.find((page << 24) | (y << 12) | x);
    m_posterUpload = (g_posterSwap && type == 0x02 && it != s_posterPlaces.end() && PosterLoad(it->second)) ? it->second : -1;
  }
  // Spikeout 8 players: a texture based in the mipmap quadrant goes to the ghost pages (all its levels)
  m_ghostUpload = g_texGhost && ghostRAM && type <= 0x02 && x >= 1024 && y >= 512;

  switch (type)
  {
  case 0x00:  // texture w/ mipmaps
  case 0x01:  // texture w/out mipmaps
    StoreTexture(0, x, y + (page * 1024), width, height, texData, sixteenBit, writeLowerByte, writeUpperByte, offset);
    texData += offset;
    if (type == 0x01) {
      break;
    }
    [[fallthrough]];
  case 0x02:  // mipmaps only
  {
    for (int i = 1; width >=4 && height >=4; i++) {

      int xPos = mipXBase[i] + (x / mipDivisor[i]);
      int yPos = mipYBase[i] + (y / mipDivisor[i]);

      width /= 2;
      height /= 2;

      StoreTexture(i, xPos, yPos + (page * 1024), width, height, texData, sixteenBit, writeLowerByte, writeUpperByte, offset);
      texData += offset;
    }
    break;
  }
  case 0x80:  // MAME thinks these might be a gamma table (vf3 uploads this as the first texture)
    break;
  default:  // unknown
    DebugLog("Unknown texture format %02X\n", type);
    break;
  }
  m_ghostUpload = false;
}


/******************************************************************************
 DMA Device

 Register 0xC:
 -------------
 +---+---+---+---+---+---+---+---+
 |BUS|???|???|???|???|???|???|IRQ|
 +---+---+---+---+---+---+---+---+
  BUS:  Busy (see von2 0x18A104) if 1.
  IRQ:  IRQ pending.
******************************************************************************/

void CReal3D::DMACopy(void)
{
  s_lastDmaSrc = dmaSrc; s_lastDmaDst = dmaDest; s_lastDmaLen = dmaLength;
  DebugLog("Real3D DMA copy (PC=%08X, LR=%08X): %08X -> %08X, %X %s\n", ppc_get_pc(), ppc_get_lr(), dmaSrc, dmaDest, dmaLength*4, (dmaConfig&0x80)?"(byte reversed)":"");
  //printf("Real3D DMA copy (PC=%08X, LR=%08X): %08X -> %08X, %X %s\n", ppc_get_pc(), ppc_get_lr(), dmaSrc, dmaDest, dmaLength*4, (dmaConfig&0x80)?"(byte reversed)":"");
  if ((dmaConfig&0x80)) // reverse bytes
  {
    while (dmaLength != 0)
    {
      uint32_t data = Bus->Read32(dmaSrc);
      Bus->Write32(dmaDest, FLIPENDIAN32(data));
      dmaSrc += 4;
      dmaDest += 4;
      --dmaLength;
    }
  }
  else
  {
    while (dmaLength != 0)
    {
      Bus->Write32(dmaDest, Bus->Read32(dmaSrc));
      dmaSrc += 4;
      dmaDest += 4;
      --dmaLength;
    }
  }
}

uint8_t CReal3D::ReadDMARegister8(unsigned reg) const
{
  switch (reg)
  {
  case 0xC: // status
    return dmaStatus;
  case 0xE: // configuration
    return dmaConfig;
  default:
    break;
  }

  DebugLog("Real3D: ReadDMARegister8: reg=%X\n", reg);
  return 0;
}

void CReal3D::WriteDMARegister8(unsigned reg, uint8_t data)
{
  switch (reg)
  {
  case 0xD: // IRQ acknowledge
    if ((data&1))
    {
      dmaStatus &= ~1;
      IRQ->Deassert(dmaIRQ);
    }
    break;
  case 0xE: // configuration
    dmaConfig = data;
    break;
  default:
    DebugLog("Real3D: WriteDMARegister8: reg=%X, data=%02X\n", reg, data);
    break;
  }
  //DebugLog("Real3D: WriteDMARegister8: reg=%X, data=%02X\n", reg, data);
}

uint32_t CReal3D::ReadDMARegister32(unsigned reg) const
{
  switch (reg)
  {
  case 0x14:  // command result
    return dmaData;
  default:
    break;
  }

  DebugLog("Real3D: ReadDMARegister32: reg=%X\n", reg);
  return 0;
}

void CReal3D::WriteDMARegister32(unsigned reg, uint32_t data)
{
  switch (reg)
  {
  case 0x00:  // DMA source address
    dmaSrc = data;
    break;
  case 0x04:  // DMA destination address
    dmaDest = data;
    break;
  case 0x08:  // DMA length
    dmaLength = data;
    DMACopy();
    if (dmaConfig & 1)  // only fire an IRQ if the low bit of dmaConfig is set
    {
        dmaStatus |= 1;
        IRQ->Assert(dmaIRQ);
    }
    break;
  case 0x10:  // command register
    if ((data&0x20000000)) // DMA ID command
    {
      // Games requesting PCI ID via the DMA device expect 0x16C311DB, even on step 2.x boards
      dmaData = PCIID::Step1x;
      DebugLog("Real3D: DMA ID command issued (ATTENTION: make sure we're returning the correct value), PC=%08X, LR=%08X\n", ppc_get_pc(), ppc_get_lr());
    }
    else if ((data&0x80000000))
    {
      dmaData = ReadRegister(data & 0x3F);
    }
    break;
  case 0x14:  // ?
    dmaData = 0xFFFFFFFF;
    break;
  default:
    DebugLog("Real3D: WriteDMARegister32: reg=%X, data=%08X\n", reg, data);
    break;
  }
  //DebugLog("Real3D: WriteDMARegister32: reg=%X, data=%08X\n", reg, data);
}

void CReal3D::WriteConfigurationRegister(unsigned reg, uint32_t data)
{
    reg = reg & 0xF;

    // reg 0 = ping pong buffer size (high culling RAM) in 32-bit words
    // reg 4 = flags, probably overload mode etc
    // reg 8 = combined size of the ping pong buffer and the update buffer in 32-bit words

    m_configRegisters.regs[reg / 4] = data;
}

/******************************************************************************
 Basic Emulation Functions, Registers, Memory, and Texture FIFO
******************************************************************************/

void CReal3D::Flush(void)
{
  commandPortWritten = true;
  DebugLog("Real3D 88000000 written @ PC=%08X\n", ppc_get_pc());
  if (!PollPingPong()) {
      FlushTextures();
      if (m_tilegenDrawFrame) {
          DrawFrame();
      }
  }
}

void CReal3D::WriteTextureFIFO(uint32_t data)
{
  PollPingPong();

  if (fifoIdx >= (0x100000/4))
  {
    if (!error)
      ErrorLog("Overflow in Real3D texture FIFO!");
    error = true;
  }
  else
    textureFIFO[fifoIdx++] = data;
}


void CReal3D::WriteTexturePort(unsigned reg, uint32_t data)
{
  if (step == 0x10)
  {
    uint32_t addr = data & 0xFFFFFF;
    uint32_t num_words = (2+vrom[addr+0]/2) / 4;
    if (!num_words)
    {
      DebugLog("Real3D: 0-length VROM texture upload @ PC=%08X (%08X)\n", ppc_get_pc(), data);
      return;
    }
    for (uint32_t i = 0; i < num_words; i++)
      WriteTextureFIFO(vrom[(addr + i) & 0xFFFFFF]);
  }
  else
  {
    if (m_vromTextureFIFOIdx == 2)
    {
      uint32_t addr = m_vromTextureFIFO[0];
      uint32_t header = m_vromTextureFIFO[1];

      // first 4 MB maps to polygon RAM rather than VROM
      // Daytona 2 PE uses zeroed data to replace unused Dreamcast logo textures
      if (s_vromTexLogOn && s_vromTexSeen.insert(((uint64_t)addr << 32) | header).second)
      {
        if (!s_vromTexLog) s_vromTexLog = fopen("vromtex.txt", "w");
        if (s_vromTexLog)
        {
          fprintf(s_vromTexLog, "addr=%06X header=%08X x=%u y=%u page=%u w=%u h=%u type=%02X bits=%u lsb=%u msb=%u\n",
            addr & 0xFFFFFF, header, 32 * (header & 0x3F), 32 * ((header >> 7) & 0x1F), (header >> 20) & 1,
            32u << ((header >> 14) & 7), 32u << ((header >> 17) & 7), header >> 24, ((header >> 23) & 1) ? 16 : 8,
            (header >> 21) & 1, (header >> 22) & 1);
          fflush(s_vromTexLog);
        }
      }
      if (addr < 0x100000)
        UploadTexture(header, (const uint16_t*)&polyRAM[addr & 0xFFFFFF]);
      else
        UploadTexture(header, (const uint16_t*)&vrom[addr & 0xFFFFFF]);
      m_vromTextureFIFOIdx = 0;
    }
    else
      m_vromTextureFIFO[m_vromTextureFIFOIdx++] = data;
  }
}

void CReal3D::WriteLowCullingRAM(uint32_t addr, uint32_t data)
{
  if (m_gpuMultiThreaded)
    MARK_DIRTY(cullingRAMLoDirty, addr);
  cullingRAMLo[addr/4] = data;
}

void CReal3D::WriteHighCullingRAM(uint32_t addr, uint32_t data)
{

  // if ping pong has elapsed we buffer this data, else we write it normally
  if (PollPingPong()) {

      addr = addr / 4;

      if (!m_highRamUpdateBlock) {
          m_highRamUpdateBlock = (UpdateBlock*)cullingRAMLo;            // start (updates are written to the start of low culling memory)
          m_highRamUpdateBlock->startAddr = addr;
      }
      else if (m_highRamUpdateBlock->lastAddr + 1 != addr) {            // new block
          m_highRamUpdateBlock = m_highRamUpdateBlock->Next();
          m_highRamUpdateBlock->startAddr = addr;
      }

      m_highRamUpdateBlock->lastAddr = addr;

      auto offset = m_highRamUpdateBlock->lastAddr - m_highRamUpdateBlock->startAddr;

      m_highRamUpdateBlock->data[offset] = data;
  }
  else {
      if (m_gpuMultiThreaded) {
          MARK_DIRTY(cullingRAMHiDirty, addr);
      }

      cullingRAMHi[addr/4] = data;
  }
}

void CReal3D::WritePolygonRAM(uint32_t addr, uint32_t data)
{
    if (PollPingPong()) {

        addr = addr / 4;

        if (!m_polyUpdateBlock) {
            m_polyUpdateBlock = (UpdateBlock*)(cullingRAMLo + m_configRegisters.pingPongMemSize);     // start
            m_polyUpdateBlock->startAddr = addr;
        }
        else if (m_polyUpdateBlock->lastAddr + 1 != addr) {                         // new block
            m_polyUpdateBlock = m_polyUpdateBlock->Next();
            m_polyUpdateBlock->startAddr = addr;
        }

        m_polyUpdateBlock->lastAddr = addr;

        auto offset = m_polyUpdateBlock->lastAddr - m_polyUpdateBlock->startAddr;

        m_polyUpdateBlock->data[offset] = data;
    }
    else {
        if (m_gpuMultiThreaded) {
            MARK_DIRTY(polyRAMDirty, addr);
        }
        polyRAM[addr / 4] = data;
    }
}

void CReal3D::WriteJTAGModeword(CASIC::Name device, uint32_t data)
{
    if (device == CASIC::Name::Dummy)
        return;

    m_modeword[static_cast<int>(device)] = data;

    switch (device)
    {
    case CASIC::Name::Mercury:
        // block culling (disables rendering for 3d h/w)
        break;
    case CASIC::Name::Mars:
        Render3D->SetSunClamp((data & 0x40000) == 0);
        break;
    default:
        break;
    }
}

// Registers correspond to the Stat_Pckt in the Real3d sdk

/*
Stat Packet

0x00:   xxxx---- -------- -------- --------     spare1
        ----x--- -------- -------- --------     gp_done
        -----x-- -------- -------- --------     dp_done
        ------x- -------- -------- --------     ping_pong
        -------x -------- -------- --------     update_done
        -------- x------- -------- --------     rend_done
        -------- -xxxxxxx xxxxxxxx xxxxxxxx     tot_clks 23bit val (0x7FFFFF). This is a 33.33mhz clock value.
                                                Think this is the time the GPU takes to process the frame, used by software to
                                                estimate the frame rate.

0x01:   -------- -------- -------- --------     spare2
        -------- -xxxxxxx xxxxxxxx xxxxxxxx     vpt0_clks - not sure what this is used for (if anything). It's not used by the SDK

0x02:   -------- -------- -------- --------     spare3
        -------- -xxxxxxx xxxxxxxx xxxxxxxx     vpt1_clks - not sure what this is used for (if anything). It's not used by the SDK

0x03:   -------- -------- -------- --------     spare4
        -------- -xxxxxxx xxxxxxxx xxxxxxxx     vpt2_clks - not sure what this is used for (if anything). It's not used by the SDK

0x04:   -------- -------- -------- --------     spare5
        -------- -xxxxxxx xxxxxxxx xxxxxxxx     vpt3_clks - not sure what this is used for (if anything). It's not used by the SDK


0x05:   range0      (float) Line of sight value for priority level 0
0x06:   range1      (float) Line of sight value for priority level 1
0x07:   range2      (float) Line of sight value for priority level 2
0x08:   range3      (float) Line of sight value for priority level 3
0x09:   ls_cycle    (uint32) Think this is the frame number, don't think it's used by model3, since games never read this far into memory
*/
uint32_t CReal3D::ReadRegister(unsigned reg)
{
  DebugLog("Real3D: Read reg %X\n", reg);
  if (reg == 0)
  {
	  uint32_t ping_pong = (m_pingPong ? 0x02000000 : 0x0);
	  return 0xfdffffff | ping_pong;
  }

  else if (reg >= 20 && reg<=32) {	// line of sight registers

	int index = (reg - 20) / 4;
	float val = Render3D->GetLosValue(index);
	return Util::FloatAsUint32(val);
  }

  return 0xffffffff;
}

// TODO: This returns data in the way that the PowerPC bus expects. Other functions in CReal3D should
// return data this way.
uint32_t CReal3D::ReadPCIConfigSpace(unsigned device, unsigned reg, unsigned bits, unsigned offset) const
{
  uint32_t  d;

  if (bits == 8)
  {
    DebugLog("Real3D: %d-bit PCI read request for reg=%02X\n", bits, reg);
    return 0;
  }

  // This is a little endian device, must return little endian words
  switch (reg)
  {
  case 0x00:  // Device ID and Vendor ID
    d = FLIPENDIAN32(pciID);
    switch (bits)
    {
    case 8:
      d >>= (3-offset)*8; // offset will be 0-3; select appropriate byte
      d &= 0xFF;
      break;
    case 16:
      d >>= (2-offset)*8; // offset will be 0 or 2 only; select either high or low word
      d &= 0xFFFF;
      break;
    default:
      break;
    }
    DebugLog("Real3D: PCI ID read. Returning %X (%d-bits). PC=%08X, LR=%08X\n", d, bits, ppc_get_pc(), ppc_get_lr());
    return d;
  default:
    DebugLog("Real3D: PCI read request for reg=%02X (%d-bit)\n", reg, bits);
    break;
  }

  return 0;
}

void CReal3D::WritePCIConfigSpace(unsigned device, unsigned reg, unsigned bits, unsigned offset, uint32_t data)
{
  DebugLog("Real3D: PCI %d-bit write request for reg=%02X, data=%08X\n", bits, reg, data);
}

void CReal3D::Reset(void)
{
  error = false;

  m_pingPong = 0;
  commandPortWritten = false;
  m_tilegenDrawFrame = false;
  m_blockCullingRO = false;

  queuedUploadTextures.clear();
  queuedUploadTexturesRO.clear();

  fifoIdx = 0;
  m_vromTextureFIFOIdx = 0;

  dmaSrc = 0;
  dmaDest = 0;
  dmaLength = 0;
  dmaData = 0;
  dmaUnknownReg = 0;
  dmaStatus = 0;
  dmaConfig = 0;

  for (auto& r : m_configRegisters.regs) {
      r = 0;
  }

  m_polyUpdateBlock = nullptr;
  m_highRamUpdateBlock = nullptr;

  unsigned memSize = (m_gpuMultiThreaded ? MEMORY_POOL_SIZE : MEM_POOL_SIZE_RW);
  memset(memoryPool, 0, memSize);
  memset(m_vromTextureFIFO, 0, sizeof(m_vromTextureFIFO));
  memset(m_internalRenderConfig, 0, sizeof(m_internalRenderConfig));

  DebugLog("Real3D reset\n");
}


/******************************************************************************
 Configuration, Initialization, and Shutdown
******************************************************************************/

void CReal3D::AttachRenderer(IRender3D *Render3DPtr)
{
  Render3D = Render3DPtr;

  // If mult-threaded, attach read-only snapshots to renderer instead of real ones
  if (m_gpuMultiThreaded)
    Render3D->AttachMemory(cullingRAMLoRO, cullingRAMHiRO, polyRAMRO, vrom, textureRAMRO);
  else
    Render3D->AttachMemory(cullingRAMLo, cullingRAMHi, polyRAM, vrom, textureRAM);
  Render3D->AttachGhostMemory(m_gpuMultiThreaded ? ghostRAMRO : ghostRAM);

  Render3D->SetStepping(step);

  DebugLog("Real3D attached a Render3D object\n");
}

void CReal3D::SetStepping(int stepping)
{
  step = stepping;
  if ((step!=0x10) && (step!=0x15) && (step!=0x20) && (step!=0x21))
  {
    DebugLog("Real3D: Unrecognized stepping: %d.%d\n", (step>>4)&0xF, step&0xF);
    step = 0x10;
  }

  // Set PCI ID
  pciID = stepping >= 0x20 ? PCIID::Step2x : PCIID::Step1x;

  // Pass to renderer
  if (Render3D != NULL)
    Render3D->SetStepping(step);

  DebugLog("Real3D set to Step %d.%d\n", (step>>4)&0xF, step&0xF);
}

Result CReal3D::Init(const uint8_t *vromPtr, IBus *BusObjectPtr, CIRQ *IRQObjectPtr, unsigned dmaIRQBit)
{
  uint32_t memSize = (m_gpuMultiThreaded ? MEMORY_POOL_SIZE : MEM_POOL_SIZE_RW);
  float  memSizeMB = (float)memSize/(float)0x100000;

  s_vromTexLogOn = m_config["VromTexLog"].ValueAsDefault<bool>(false);

  // IRQ and bus objects
  Bus = BusObjectPtr;
  IRQ = IRQObjectPtr;
  dmaIRQ = dmaIRQBit;

  // Allocate all Real3D RAM regions
  memoryPool = new(std::nothrow) uint8_t[memSize];
  if (NULL == memoryPool)
    return ErrorLog("Insufficient memory for Real3D object (needs %1.1f MB).", memSizeMB);

  // Set up main pointers
  cullingRAMLo = (uint32_t *) &memoryPool[OFFSET_8C];
  cullingRAMHi = (uint32_t *) &memoryPool[OFFSET_8E];
  polyRAM = (uint32_t *) &memoryPool[OFFSET_98];
  textureRAM = (uint16_t *) &memoryPool[OFFSET_TEXRAM];
  textureFIFO = (uint32_t *) &memoryPool[OFFSET_TEXFIFO];
  ghostRAM = new(std::nothrow) uint16_t[2 * kGhostTexels]();   // 11/23: level 0 sheet + reduced levels sheet
  if (m_gpuMultiThreaded) ghostRAMRO = new(std::nothrow) uint16_t[2 * kGhostTexels]();

  // If multi-threaded, set up pointers for read-only snapshots and dirty page arrays too
  if (m_gpuMultiThreaded)
  {
    cullingRAMLoRO = (uint32_t *) &memoryPool[OFFSET_8C_RO];
    cullingRAMHiRO = (uint32_t *) &memoryPool[OFFSET_8E_RO];
    polyRAMRO = (uint32_t *) &memoryPool[OFFSET_98_RO];
    textureRAMRO = (uint16_t *) &memoryPool[OFFSET_TEXRAM_RO];
    cullingRAMLoDirty = (uint8_t *) &memoryPool[OFFSET_8C_DIRTY];
    cullingRAMHiDirty = (uint8_t *) &memoryPool[OFFSET_8E_DIRTY];
    polyRAMDirty = (uint8_t *) &memoryPool[OFFSET_98_DIRTY];
    textureRAMDirty = (uint8_t *) &memoryPool[OFFSET_TEXRAM_DIRTY];
  }

  // VROM pointer passed to us
  vrom = (uint32_t *) vromPtr;

  DebugLog("Initialized Real3D (allocated %1.1f MB)\n", memSizeMB);
  return Result::OKAY;
}

CReal3D::CReal3D(const Util::Config::Node &config)
  : m_config(config),
    m_gpuMultiThreaded(config["GPUMultiThreaded"].ValueAs<bool>())
{
  DebugLog("Built Real3D\n");
}

/*
 * CReal3D::~CReal3D(void):
 *
 * Destructor.
 */
CReal3D::~CReal3D(void)
{
  // Dump memory
#if 0
  FILE  *fp;
  fp = fopen("8c000000", "wb");
  if (NULL != fp)
  {
    fwrite(cullingRAMLo, sizeof(uint8_t), 0x400000, fp);
    fclose(fp);
    printf("dumped %s\n", "8c000000");
  }
  else
    printf("unable to dump %s\n", "8c000000");
  fp = fopen("8e000000", "wb");
  if (NULL != fp)
  {
    fwrite(cullingRAMHi, sizeof(uint8_t), 0x100000, fp);
    fclose(fp);
    printf("dumped %s\n", "8e000000");
  }
  else
    printf("unable to dump %s\n", "8e000000");
  fp = fopen("98000000", "wb");
  if (NULL != fp)
  {
    fwrite(polyRAM, sizeof(uint8_t), 0x400000, fp);
    fclose(fp);
    printf("dumped %s\n", "98000000");
  }
  else
    printf("unable to dump %s\n", "98000000");
  fp = fopen("texram", "wb");
  if (NULL != fp)
  {
    fwrite(textureRAM, sizeof(uint8_t), 0x800000, fp);
    fclose(fp);
    printf("dumped %s\n", "texram");
  }
  else
    printf("unable to dump %s\n", "texram");
#endif

  // Dump textures if requested
  if (m_config["DumpTextures"].ValueAsDefault<bool>(false))
  {
    Util::WriteSurfaceToBMP<Util::T1RGB5ContourEnabled>("textures_t1rgb5_contour.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as T1RGB5 (contour bit enabled) to 'textures_t1rgb5_contour.bmp'\n");
    Util::WriteSurfaceToBMP<Util::T1RGB5ContourIgnored>("textures_t1rgb5_opaque.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as T1RGB5 (contour bit ignored) to 'textures_t1rgb5_opaque.bmp'\n");
    Util::WriteSurfaceToBMP<Util::A4L4Low>("textures_a4l4_lo.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as A4L4 (low) to 'textures_a4l4_lo.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L4A4Low>("textures_l4a4_lo.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L4A4 (low) to 'textures_l4a4_lo.bmp'\n");
    Util::WriteSurfaceToBMP<Util::A4L4High>("textures_a4l4_hi.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as A4L4 (high) to 'textures_a4l4_hi.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L4A4High>("textures_l4a4_hi.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L4A4 (high) to 'textures_l4a4_hi.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L8Low>("textures_l8_lo.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L8 (low) to 'textures_l8_lo.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L8High>("textures_l8_hi.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L8 (high) to 'textures_l8_hi.bmp'\n");
    Util::WriteSurfaceToBMP<Util::RGBA4>("textures_rgba4.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as RGBA4 to 'textures_rgba4.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L4Channel0>("textures_l4_0.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L4 (channel 0) to 'textures_l4_0.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L4Channel1>("textures_l4_1.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L4 (channel 1) to 'textures_l4_1.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L4Channel2>("textures_l4_2.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L4 (channel 2) to 'textures_l4_2.bmp'\n");
    Util::WriteSurfaceToBMP<Util::L4Channel3>("textures_l4_3.bmp", reinterpret_cast<uint8_t*>(textureRAM), 2048, 2048, false);
    printf("Wrote textures as L4 (channel 3) to 'textures_l4_3.bmp'\n");
  }

  Render3D = nullptr;
  delete [] memoryPool;
  memoryPool = nullptr;
  delete [] ghostRAM; ghostRAM = nullptr;
  delete [] ghostRAMRO; ghostRAMRO = nullptr;
  cullingRAMLo = nullptr;
  cullingRAMHi = nullptr;
  polyRAM = nullptr;
  textureRAM = nullptr;
  textureFIFO = nullptr;
  vrom = nullptr;

  m_polyUpdateBlock = nullptr;
  m_highRamUpdateBlock = nullptr;

  DebugLog("Destroyed Real3D\n");
}
