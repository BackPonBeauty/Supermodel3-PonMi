/*
 * Secrets.cpp
 *
 * Streaming keys embedded at build time (11/16). See Secrets.h.
 */

#include "Secrets.h"
#include <cstdio>
#include <cstdlib>
#include <mutex>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#endif

#if __has_include("EmbeddedKeys.h")
#include "EmbeddedKeys.h"
#define HAVE_EMBEDDED_KEYS 1
#endif

namespace StreamSecrets
{
#ifdef HAVE_EMBEDDED_KEYS
  // 12/30: opens the block made by Scripts/gen_keys.ps1 (Seal): AES-256-CBC, the key = SHA-256 of (part A xor part B). "" = none
  static std::string OpenBlock()
  {
    std::string out;
#ifdef _WIN32
    using namespace EmbeddedKeys;
    if (kDataLen <= 0 || kALen != 32 || kBLen != 32 || kIvLen != 16) return out;
    UCHAR x[32], key[32], iv[16];
    for (int i = 0; i < 32; i++) x[i] = kA[i] ^ kB[i];
    for (int i = 0; i < 16; i++) iv[i] = kIv[i];
    BCRYPT_ALG_HANDLE sha = nullptr, aes = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    BCRYPT_KEY_HANDLE k = nullptr;
    ULONG n = 0;
    out.resize(kDataLen);
    const bool ok = !BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, nullptr, 0) && !BCryptCreateHash(sha, &hash, nullptr, 0, nullptr, 0, 0)
      && !BCryptHashData(hash, x, 32, 0) && !BCryptFinishHash(hash, key, 32, 0)
      && !BCryptOpenAlgorithmProvider(&aes, BCRYPT_AES_ALGORITHM, nullptr, 0)
      && !BCryptSetProperty(aes, BCRYPT_CHAINING_MODE, (PUCHAR) BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0)
      && !BCryptGenerateSymmetricKey(aes, &k, nullptr, 0, key, 32, 0)
      && !BCryptDecrypt(k, (PUCHAR) kData, kDataLen, nullptr, iv, 16, (PUCHAR) &out[0], kDataLen, &n, BCRYPT_BLOCK_PADDING);
    out.resize(ok ? n : 0);
    if (k) BCryptDestroyKey(k);
    if (hash) BCryptDestroyHash(hash);
    if (aes) BCryptCloseAlgorithmProvider(aes, 0);
    if (sha) BCryptCloseAlgorithmProvider(sha, 0);
    SecureZeroMemory(key, 32); SecureZeroMemory(x, 32);
#endif
    return out;
  }

  // the value of one "name=value" line
  static std::string Value(const std::string &text, const char *name)
  {
    const std::string t = "\n" + text + "\n", k = std::string("\n") + name + "=";
    const size_t p = t.find(k);
    return p == std::string::npos ? "" : t.substr(p + k.size(), t.find('\n', p + k.size()) - p - k.size());
  }
#endif

  const Keys &Get()
  {
    static Keys keys;
    static std::once_flag once;
    std::call_once(once, []() {
#ifdef HAVE_EMBEDDED_KEYS
      const std::string text = OpenBlock();
      keys.firebaseApiKey    = Value(text, "FirebaseApiKey");
      keys.firebaseDbUrl     = Value(text, "FirebaseDbUrl");
      keys.discordClientId   = Value(text, "DiscordClientId");
      keys.discordGuildId    = Value(text, "DiscordGuildId");
      int port = atoi(Value(text, "DiscordRedirectPort").c_str());
      if (port > 0 && port < 65536)
        keys.discordRedirectPort = port;
      keys.discordInviteUrl  = Value(text, "DiscordInviteUrl");
      keys.discordWebhookUrl = Value(text, "DiscordWebhookUrl");
      keys.ticketUrl         = Value(text, "TicketUrl");
      keys.ticketPublicKey   = Value(text, "TicketPublicKey");
      keys.fileFound = !keys.firebaseApiKey.empty() || !keys.discordClientId.empty();
#endif
      printf("[Keys] embedded keys: Firebase %s, Discord login %s, Discord post %s, entry tickets %s\n",
             (!keys.firebaseApiKey.empty() && !keys.firebaseDbUrl.empty()) ? "yes" : "no",
             (!keys.discordClientId.empty() && !keys.discordGuildId.empty()) ? "yes" : "no",
             !keys.discordWebhookUrl.empty() ? "yes" : "no",
             (!keys.ticketUrl.empty() && !keys.ticketPublicKey.empty()) ? "yes" : "no");
    });
    return keys;
  }

  bool HasFirebase()
  {
    const Keys &k = Get();
    return !k.firebaseApiKey.empty() && !FirebaseDbHost().empty();
  }

  bool HasDiscordWebhook()
  {
    return !Get().discordWebhookUrl.empty();
  }

  std::wstring FirebaseDbHost()
  {
    std::string url = Get().firebaseDbUrl;
    size_t p = url.find("://");
    if (p != std::string::npos)
      url = url.substr(p + 3);
    while (!url.empty() && url.back() == '/')
      url.pop_back();
    return std::wstring(url.begin(), url.end());
  }
}
