/*
 * PakFile.h
 *
 * 12/30 (owner: "only a pak one made oneself works"): spkpatch.pak and sbchars.pak are encrypted for the PC they were made on. The key
 * stands in the file, itself encrypted by Windows (DPAPI, this machine), so another PC cannot open it. At the start the whole file is
 * decrypted and its SHA-256 compared; a file that is there but does not pass stops the emulator (Main.cpp). Without a file the
 * game is the original.
 * The file: "PNPK", u32 1, u32 size of the encrypted key, the encrypted key, the contents (AES-256, counter mode).
 * The key: "PNK1", u8 aes[32], u8 nonce[8], u64 size of the contents, u8 sha256[32]. The counter block: nonce, u64 block (big-endian).
 */
#ifndef INCLUDED_PAKFILE_H
#define INCLUDED_PAKFILE_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#include <bcrypt.h>
#endif

namespace Pak
{
  enum class Result { Missing, Ok, Bad };

  struct File
  {
    std::string path;                 // empty = none
    uint64_t start = 0, size = 0;     // of the contents
    uint8_t aes[32] = {}, nonce[8] = {}, sha[32] = {};
  };

  inline int Seek(FILE *f, uint64_t o)
  {
#ifdef _WIN32
    return _fseeki64(f, (long long) o, SEEK_SET);
#else
    return fseeko(f, (off_t) o, SEEK_SET);
#endif
  }

  // reads a file's contents from one place on; or a file that is not encrypted (path only)
  class Stream
  {
  public:
    Stream(FILE *plain) : m_f(plain) {}
    Stream(const File &file, uint64_t at, size_t part = 0x10000) : m_plain(false), m_file(file), m_at(at), m_part(part)
    {
#ifdef _WIN32
      if (BCryptOpenAlgorithmProvider(&m_alg, BCRYPT_AES_ALGORITHM, nullptr, 0)
          || BCryptSetProperty(m_alg, BCRYPT_CHAINING_MODE, (PUCHAR) BCRYPT_CHAIN_MODE_ECB, sizeof(BCRYPT_CHAIN_MODE_ECB), 0)
          || BCryptGenerateSymmetricKey(m_alg, &m_key, nullptr, 0, m_file.aes, 32, 0)) return;
      m_f = fopen(file.path.c_str(), "rb");
      if (m_f) setvbuf(m_f, nullptr, _IONBF, 0);
#endif
    }
    ~Stream()
    {
      if (m_f) fclose(m_f);
#ifdef _WIN32
      if (m_key) BCryptDestroyKey(m_key);
      if (m_alg) BCryptCloseAlgorithmProvider(m_alg, 0);
#endif
    }
    Stream(const Stream &) = delete;
    Stream &operator=(const Stream &) = delete;
    bool Good() const { return m_f != nullptr; }

    size_t Read(void *to, size_t n)
    {
      if (m_plain) return fread(to, 1, n, m_f);
      size_t done = 0;
      while (done < n)
      {
        if (m_at < m_have || m_at >= m_have + m_buf.size()) if (!Fill()) break;
        const size_t o = (size_t) (m_at - m_have), k = std::min(n - done, m_buf.size() - o);
        memcpy((uint8_t *) to + done, &m_buf[o], k);
        done += k; m_at += k;
      }
      return done;
    }

  private:
    bool Fill()
    {
#ifdef _WIN32
      m_buf.clear();
      if (m_at >= m_file.size) return false;
      m_have = m_at & ~(uint64_t) 15;
      const size_t n = (size_t) std::min<uint64_t>(m_part, m_file.size - m_have), blocks = (n + 15) & ~(size_t) 15;
      std::vector<uint8_t> in(n), pad(blocks);
      if (Seek(m_f, m_file.start + m_have) || fread(in.data(), 1, n, m_f) != n) return false;
      uint64_t block = m_have / 16;
      for (size_t i = 0; i < blocks; i += 16, block++)
      {
        memcpy(&pad[i], m_file.nonce, 8);
        for (int j = 0; j < 8; j++) pad[i + 8 + j] = (uint8_t) (block >> (56 - 8 * j));
      }
      ULONG got = 0;
      if (BCryptEncrypt(m_key, pad.data(), (ULONG) blocks, nullptr, nullptr, 0, pad.data(), (ULONG) blocks, &got, 0) || got != blocks) return false;
      for (size_t i = 0; i < n; i++) in[i] ^= pad[i];
      m_buf.swap(in);
      return true;
#else
      return false;
#endif
    }
    FILE *m_f = nullptr;
    bool m_plain = true;
    File m_file;
    uint64_t m_at = 0, m_have = 0;
    size_t m_part = 0;
    std::vector<uint8_t> m_buf;
#ifdef _WIN32
    BCRYPT_ALG_HANDLE m_alg = nullptr;
    BCRYPT_KEY_HANDLE m_key = nullptr;
#endif
  };

  // opens the file and checks all of it. Bad: why = what to tell the player
  inline Result Open(const std::string &path, File &out, std::string &why)
  {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return Result::Missing;
    char id[4] = {};
    uint32_t h[2] = {};
    std::vector<uint8_t> sealed;
    bool ok = fread(id, 1, 4, f) == 4 && !memcmp(id, "PNPK", 4) && fread(h, 4, 2, f) == 2 && h[0] == 1 && h[1] < 0x10000;
    if (!ok) { fclose(f); why = "it was made with an older version, or it is damaged"; return Result::Bad; }
    sealed.resize(h[1]);
    ok = fread(sealed.data(), 1, sealed.size(), f) == sealed.size();
    fclose(f);
    File r;
    r.path = path;
    r.start = 12 + (uint64_t) h[1];
#ifdef _WIN32
    DATA_BLOB in = { h[1], sealed.data() }, key = {};
    ok = ok && CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &key);
    if (ok)
    {
      ok = key.cbData == 84 && !memcmp(key.pbData, "PNK1", 4);
      if (ok)
      {
        memcpy(r.aes, key.pbData + 4, 32); memcpy(r.nonce, key.pbData + 36, 8);
        memcpy(&r.size, key.pbData + 44, 8); memcpy(r.sha, key.pbData + 52, 32);
      }
      SecureZeroMemory(key.pbData, key.cbData);
      LocalFree(key.pbData);
    }
    if (!ok) { why = "it was not made on this PC"; return Result::Bad; }
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    ok = !BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) && !BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0);
    {
      Stream s(r, 0, 1 << 20);
      std::vector<uint8_t> b(1 << 20);
      uint64_t n = 0;
      ok = ok && s.Good();
      for (size_t k; ok && (k = s.Read(b.data(), b.size())) > 0; n += k) ok = !BCryptHashData(hash, b.data(), (ULONG) k, 0);
      uint8_t sum[32] = {};
      ok = ok && n == r.size && !BCryptFinishHash(hash, sum, 32, 0) && !memcmp(sum, r.sha, 32);
    }
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
#else
    ok = false;
#endif
    if (!ok) { why = "it is damaged"; return Result::Bad; }
    out = r;
    return Result::Ok;
  }

  // the one beside the game's zip, else the one in the cabinet's own folder
  inline Result Find(const std::string &gameZip, const char *name, File &out, std::string &why)
  {
    const size_t cut = gameZip.find_last_of("/\\");
    const Result r = Open((cut == std::string::npos ? "" : gameZip.substr(0, cut + 1)) + name, out, why);
    return r == Result::Missing ? Open(name, out, why) : r;
  }
}

// a pak's file is read like any other
inline size_t fread(void *to, size_t size, size_t n, Pak::Stream *s) { return size ? s->Read(to, size * n) / size : 0; }
inline int fgetc(Pak::Stream *s) { uint8_t b; return s->Read(&b, 1) == 1 ? b : EOF; }
inline int fclose(Pak::Stream *s) { delete s; return 0; }

#endif  // INCLUDED_PAKFILE_H
