/*
 * Version.h
 *
 * 11/16 (owner): the build number of main5 (host and client are the same supermodel.exe), compared with the
 * newest one published in Firebase at /main5/supermodel (written by the owner in the Firebase console only;
 * the database rules make /main5 read-only for the program). When Firebase has a larger number:
 *   - the client (lobby) shows "please update" and does not connect (playing locally with SKIP still works),
 *   - the launcher does not START.
 * /main5/url (optional) is the download page; kDefaultDownloadUrl otherwise.
 *
 * Raise kBuild (YYYYMMDD, or YYYYMMDDn for several builds a day) for every release, then the number in Firebase.
 * "supermodel.exe -build-version" prints it (the launcher reads it from there).
 */

#ifndef INCLUDED_STREAM_VERSION_H
#define INCLUDED_STREAM_VERSION_H

namespace StreamVersion
{
  constexpr long long kBuild = 20270102;   // 11/23: release 20261123 (netlink); 11/23 night: release 20261124 (bots); 11/24: 20261125; 11/26: 20261126; 11/28: 20261127; 11/29: 20261129; 11/30: 20261130; 12/05: 20261205; 12/06: 20261206; 12/06 later: 20261207; 12/11: 20261211; 12/11 later: 20261212; 12/11 night: 20261213; 12/12: 20261214 (upstream merge); 12/15: 20261215; 12/15 later: 20261216 (netplay host screens); 12/23: 20261223; 12/24: 20261224 (12 more characters); 12/25: 20261225 (STREAM / REMOTE back); 12/26: 20261226; 12/26 later: 20261227; 12/27: 20261228; 12/29: 20261229; 12/29 later: 20261230; 12/30: 20261231
  constexpr const char *kDefaultDownloadUrl = "https://github.com/BackPonBeauty/Supermodel3-PonMi/releases";
}

#endif // INCLUDED_STREAM_VERSION_H
