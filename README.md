# 🎮 Supermodel3-PonMi — Spikeout Final Edition for up to 8 players

<img width="640" alt="Eight players in one fight" src="Docs/Images/8players.gif" />

**4人用だったスパイクアウト ファイナルエディションを、最大8人で遊べます。ボットと一人でも、ネットで友達とも。**

**The arcade game was made for 4 players. Here 8 can fight side by side: with bots on your own, or with friends over the internet.**
A Windows build of the Sega Model 3 emulator [Supermodel](https://github.com/trzy/Supermodel). The emulator is free and open source (GPL v3).

### [⬇️ 最新版をダウンロード / Download the latest version](https://github.com/BackPonBeauty/Supermodel3-PonMi/releases/latest)

> Build 20270102 / PonLuncher 3.1.4 · Windows 10 / 11, 64-bit

**ファンが作った非公式のもので、セガとは関係ありません。無料です。ゲームのROMは入っていません。ゲームやキャラクターの名前などの権利は、それぞれの権利者のものです。**

**This is an unofficial fan project, not affiliated with or endorsed by SEGA. It is free, and no game ROM is included. The names of the game and its characters belong to their respective owners.**

**[日本語](#-日本語)** · **[English](#-english)**

---

## 🇯🇵 日本語

### ▶️ ボットと一人で遊ぶ

1. [最新版のzip](https://github.com/BackPonBeauty/Supermodel3-PonMi/releases/latest)をダウンロードして、解凍します
2. 自分のROM `spikeofe.zip` を `PonMi/Roms/` に入れます（ゲームは入っていません）
3. [Discord サーバー「ポン美」](https://discord.com/invite/zpKBFDA52f)に参加を申請します。**参加には承認が必要です。** 承認されるまでお待ちください（一人で遊ぶときも、メンバーであることが必要です）
4. コントローラーをつないで `PonMi/PonLuncher.exe` を起動し、**DISCORD** タブでログインしてから、**MAIN** タブで **SOLO** を押します（人数は **LINKS** で2〜8人。はじめは8人です）

タイトル画面で **START** を押せば始まります。ボットは自動で入ってきます。

| Xbox型コントローラー | ゲーム |
|---|---|
| X | ビート |
| Y | チャージ |
| RB | ジャンプ |
| A | シフト |
| START / BACK | スタート / コイン |

#### 便利なキー（キーボード）

| キー | 表示するもの |
|---|---|
| **F4** | キャラクターの頭の上の**名前タグ**（名前、HPバー、スペシャルの残り）。押すたびに切り替わります：全員＋敵 → 自分以外＋敵 → 敵だけ → ボスだけ → なし。**はじめは「なし」です** |
| **Tab** | 名前タグの**名前だけ**をオン／オフ。HPバーとスペシャルの残りはそのまま出ます（STREAM の席では使えません） |
| **F2** | スパイクアウトの**画面効果**（影、光、水や濡れた床の反射など）。押すたびに切り替わります：全部あり → 左だけありの比較 → なし。はじめは「なし」です。重くなるので、カクつくときは「なし」にしてください |
| **F3** | **フレームレート（FPS）**（オン／オフ）。ネットで遊ぶときは、往復の時間と通信量も出ます。NETLINK の席では、ボタンを押してからゲームに届くまでの時間も出ます |

> 初めて起動するとき、Windows の警告が出ることがあります。「詳細情報」→「実行」で起動できます

### 🌐 友達と遊ぶ

- **参加する**：`PonMi/00/supermodel.exe -lobby` を起動して、Discord でログインし、あいている席を押します
- **ホストになる**：`PonMi/PonLuncher.exe` を起動して、**DISCORD** タブでログインし、**HOST** タブで名前を入れて、**MAIN** タブの **LUNCH** を押します
- 一人でもネットでも、遊べるのは [Discord サーバー「ポン美」](https://discord.com/invite/zpKBFDA52f)のメンバーだけです（参加には承認が必要です）。遊ぶ相手もここで探せます
- 映像で参加する席なら、ROMを持っていない友達も遊べます

一人ひとりに自分の画面があって、同じ戦いに参加します。

<img width="640" alt="The screens of four of the eight players" src="Docs/Images/8players_screens.gif" />

### 🚀 PonLuncher（ランチャー）の使い方

`PonMi/PonLuncher.exe` は、ゲームの設定と起動をまとめて行う画面です。

<img width="800" alt="PonLuncher の MAIN タブ" src="Docs/Images/ponluncher.png" />

**下のボタン（MAIN タブ）**

| ボタン | はたらき |
|---|---|
| **SOLO** | ボットと一人で遊びます。「ポン美」のメンバーの Discord ログインが必要です（LINKS は2以上） |
| **LUNCH** | ホストとして全部の席を起動し、ロビーに出します。「ポン美」のメンバーの Discord ログインと HOST NAME が必要です |
| **STOP** | LUNCH で起動したものを全部止めます |
| **LOBBY** | ロビーを開いて、ほかの人のホストに参加します |
| **SAVE** | 変えた設定を保存します |

**席の種類（SLOT 1〜8）**

| 種類 | 遊ぶ人 |
|---|---|
| **LOCAL** | このPCのコントローラーで遊ぶ人 |
| **BOT** | ボット。右の欄でキャラクターを選べます。最初の BOT より後ろの席は、全部 BOT になります |
| **NETLINK** | ネットの人。自分のROMで動かすので、遅れが少ないです |
| **STREAM** | ネットの人。映像で遊ぶので、ROMがいりません |
| **REMOTE** | ネットの人。NETLINK か STREAM かを、入るときに選べます |

NETLINK、STREAM、REMOTE の席は、右の欄でボットを選んでおくと、だれもいない間はボットが遊びます。

**タブ**

| タブ | 設定すること |
|---|---|
| **MAIN** | 人数（LINKS）、席、ボットの進む道（ROUTE）、やられたボットが続けるか（BOT CONTINUE）など |
| **HOST** | ロビーに出る名前（HOST NAME、英数字）、映像の形式、NET BUFFER |
| **GAME** | ゲームの地域と難しさ |
| **DISPLAY** | 画面の大きさ |
| **DISCORD** | ログイン。ログインしていないと、最初にこのタブが開きます |
| **DEVELOP** | 遊び方を変えるオプション。闘技場（ARENA）とプレイヤー同士の対戦（FRIENDLY ATTACK）もここです |

灰色の CONTROLS、GRAPHICS、AUDIO は、今は使えません。

ロビーのくわしい説明は [ホストとロビーの使い方](README_HOST_LOBBY.md) を見てください。

---

## 🇬🇧 English

### ▶️ Play alone with bots

No network setup, nobody to wait for. You join our Discord server (each request needs our approval) and log in with Discord once.

1. **Unzip** `Supermodel3-PonMi-….zip`
2. **Put your own ROM** `spikeofe.zip` in `PonMi/Roms/` (no game is included)
3. **Join** [our Discord server](https://discord.com/invite/zpKBFDA52f): every game starts only for its members. **You apply to join and we approve each request**, so please wait until yours is accepted
4. **Plug in your controller**, start `PonMi/PonLuncher.exe`, log in on the **DISCORD** tab, open the **MAIN** tab and press **SOLO** (**LINKS** = number of players, 2–8; it starts at 8)

Press **START** at the title. You are player 1, and the bots join by themselves.

| Xbox-type controller | Game |
|---|---|
| X | Beat |
| Y | Charge |
| RB | Jump |
| A | Shift |
| START / BACK | Start / coin |

#### Handy keys (keyboard)

| Key | What it shows |
|---|---|
| **F4** | **Name tags** over the characters: name, HP bar and special stock. Each press goes to the next view: everyone + enemies → all but yourself + enemies → enemies only → bosses only → off. They start off |
| **Tab** | The **names** on the tags, on / off. The HP bars and special stock stay (not on a STREAM slot) |
| **F2** | **Picture effects** for Spikeout (shadows, light, reflections in water and wet floors): all on → left half on, right half off → off. They start off, and they need a stronger GPU |
| **F3** | **Frame rate**, on / off. In online play also the round trip and data rate, and on a NETLINK slot the button → game time |

> Windows may warn you the first time: [what to do](#%EF%B8%8F-windows-smartscreen)

### 🌐 Play with friends

| You want to | Do this |
|---|---|
| **Join a game** | Start `PonMi/00/supermodel.exe -lobby`, log in with Discord, press a free slot → [Playing](#%EF%B8%8F-playing-client) |
| **Host a game** | Start `PonMi/PonLuncher.exe`, log in on the **DISCORD** tab, type a name on the **HOST** tab, press **LUNCH** on **MAIN** → [Hosting](#-hosting) |

Playing, alone or online, is for members of [our Discord server](https://discord.com/invite/zpKBFDA52f). Joining needs our approval. It is also the place to find people to play with.
Some slots stream the game as video, so a friend **without the ROM** can join too.

### 🚀 PonLuncher, the launcher

`PonMi/PonLuncher.exe` holds the settings and starts the game (picture [above](#-ponluncherランチャーの使い方)). The buttons on its **MAIN** tab:

| Button | What it does |
|---|---|
| **SOLO** | You and bots. Needs the Discord login of a member of our server (LINKS 2 or more) |
| **LUNCH** | Starts every slot as a host and lists it in the lobby. Needs the Discord login of a member of our server and a HOST NAME |
| **STOP** | Stops everything LUNCH started |
| **LOBBY** | Opens the lobby to join somebody else's game |
| **SAVE** | Keeps the settings you changed |

All tabs, options and slot types: [Hosting](#-hosting)

---

## 🆕 What's new

- **20270102** — with `GPUMultiThreaded = 1`, our own pictures on the 2D screens are loaded properly, and they and the additional characters are drawn from the same frame as the rest. Link play with many cabinets runs lighter, and its log files are no longer written. Everybody in a game needs this same version. The pictures for the loading screen, the joining screen and the faces beside the life bars, missing from the earlier zips, are now included (`PonMi\Config\ai_gate.png`, `ai_team.png`, `ai_faces.png`). The rows of the DEVELOP tab no longer lie under SAVE. PonLuncher 3.1.4
- **20270101** — **a game now starts only for members of [our Discord server](https://discord.com/invite/zpKBFDA52f)**, SOLO too; a Discord login alone is no longer enough. Merged with the official Supermodel of 2027-01-01: Namco System 21, 22 and 23 support and force feedback effects. Link play no longer goes out of step when a player or a bot gets one of the additional characters on the select screen, and the same character picked twice gets its costume colours in the right order. The shadows on the satellite screen stand still. The lobby's Discord message no longer shows the host's IP, and becomes GAME OVER when the host closes. Make `spkpatch.pak` and `sbchars.pak` again with **SpkPatchMaker v1.1** and **SBCharMaker v16.1**. PonLuncher 3.1.2
- **20261231** — **the 8-player patches are a file of their own**, `spkpatch.pak`, which you make from your own ROM with **SpkPatchMaker** (on the [SBCharMaker page](https://github.com/BackPonBeauty/SBCharMaker/releases)). Without it Spikeout Final Edition is the original game: up to 4 linked players and its own four characters. **`spkpatch.pak` and `sbchars.pak` work only on the PC they were made on**; make `sbchars.pak` again with SBCharMaker v16. **HP LOW** on the DEVELOP tab starts the players in the HELP state. The host and lobby buttons are gone from the emulator's own window: use PonLuncher. The lobby's host list is shown only after the Discord login. PonLuncher 3.1.1
- **20261230** — takes the place of 20261229, which was withdrawn for its defects. The additional characters stand on the floor at their own height, AKEMI has a look of her own, and GORN, ALBERTO, HIKARU and FENGLI have their costume colours from blue on. **The `sbchars.pak` made with SBCharMaker v15.1 is read again** (one made with v16 too), and JUNIOR and AKEMI come with it. The figures of MAKE A TEAM!! no longer shake, and the demo's camera is back in its place. PonLuncher 3.1.0
- **20261229** (withdrawn) — **picture effects** for Spikeout on **F2** (off at the start), the HUD and the map at half the size, FPS on **F3** in every mode. JUNIOR and AKEMI join the additional characters: **every game now starts with a Discord login**. Bots go for the boss first in every stage and use stairs; many fixes to the moves of the additional characters. PonLuncher 3.1.0
- **20261228** — **SOLO**: play Spikeout Final Edition alone with 1–7 bots in **one** supermodel.exe. Press **SOLO** on PonLuncher's MAIN tab; no Discord login was needed (it is since 20261229). A player on an online slot can no longer save / load a state or change the save slot. PonLuncher 3.0.9
- **20261227** — **ARENA**: the first area can be an arena of our own, and players can fight each other there (**FRIENDLY ATTACK**: 4 VS 4 or ALL). CONTROL > CONFIG no longer crashes in a host folder. Hit fixes for two of the additional characters. PonLuncher 3.0.8
- **20261226** — a NETLINK client can move over all characters on the first character select again (only four could be reached), and a team mate's face no longer stays in the sky after a player joins. The host screen has the launcher's **DEVELOP** options on a tab of their own, and several supermodel.exe can run at once. The game list shows platform, year and whether the ROM is there. An ini file without this version's own settings gets them written at the first start
<details>
<summary><b>Older changes and the full list of features</b></summary>

- **20261225** — **STREAM and REMOTE slots are back**: a player without the ROM can join by video again. NETLINK clients can pick the additional characters, and joining during a fight no longer puts players out of place. On the character select the announcer says the additional characters' names (needs a `sbchars.pak` made with SBCharMaker v15.1 or later; an older file works, without the names). The window size set with **F11 / F12** is kept for the next start
- **20261224** — **support for 12 additional characters** in Spikeout Final Edition, when a character file (`sbchars.pak`) stands beside `spikeofe.zip`. The file is **not included** and holds game data, so please do not share it; without it the game has its own four characters. In link play every player must have the same file, or nobody: a player with it and one without it cannot join each other. Most of their "thanks / help / sorry" lines are synthetic speech (preset speakers of Qwen3-TTS, Apache-2.0), not recordings or copies of the actors
- **20261223** — online slots were NETLINK only in 20261223 and 20261224 (STREAM is back since 20261225). Hold **Start for 5 seconds** during play to put your own player down. Steadier 57.5 frames per second, more reliable link start-up, and bots that use doors which open by themselves
- **NETLINK (new in 20261123)** — a second way to join over the internet: instead of video, the host sends the link data, and the client runs the game itself from its own ROM. Low latency (button → game about 22–24 ms on a nearby connection with NET BUFFER 1) and little traffic (about 20–50 kbit/s). In the lobby NETLINK slots are blue. Players without the ROM can still join the STREAM slots. Since 20261129: about 20 ms less from button to screen — the host sends each frame's inputs ahead of the rest of the link data, and the client starts the frame as soon as they arrive
- **Spikeout Final Edition with up to 8 players** (2–8 links). Bots can play the cabinets nobody is using
- **The client is the same supermodel.exe** — no StreamReceiver. Start it with `-lobby` and it opens straight in the lobby
- **PonLuncher 3.0.0** (new in 20261125) — one full-screen launcher in the game's own font: the link line-up (MAIN), the host settings (HOST), the game's REGION / DIFFICULTY written into every node's NVRAM (GAME), the display size, Discord and the test options (DEVELOP). **LUNCH** starts the link, **STOP** ends it, **LOBBY** opens the client lobby on this PC
- **Discord sign-in** — only members of the designated Discord server can host and join
- **Entry tickets** — your Discord token never goes to the host. A small server checks your membership and gives you a signed, single-use ticket for that host and slot
- **Firebase lobby** — hosts and free slots are listed automatically. No IP address to type
- **Game progress in the lobby and on Discord** — each running game is shown as stage, area and number of players (GAME A, GAME B, …)
- **Discord status post** — the host's free and used slots are posted to a Discord channel and kept up to date (Slot 1–4 and Slot 5–8 in two columns)
- **Automatic port forwarding with UPnP** — in most homes no router setup is needed
- **NVENC (NVIDIA) without the CUDA Toolkit** — the NVIDIA driver is enough. On other GPUs the stream is encoded with FFmpeg (x264 / x265, CPU)
- **H.264 / H.265** video, Opus audio
- **Anti-abuse** — disconnect after 3 minutes without input, host-side kick, one PonLuncher per PC, one slot per Discord account, old versions cannot connect
- **Satellite node 09** (new in 20261120) — a spectator cabinet that shows one player after another, from the link data alone, with its own overlay (title, the player's name and life bar, STAGE - AREA, bosses with their names and life bars, a scrolling ticker). Since 20261121: the followed player's name in its HUD colour, allies on the left with their colours (`_BOT` on bot cabinets), `LOADING...` during joins and area / stage changes, and the timer held at 99 so the satellite never times out. Since 20261122: the camera is the game's own camera moved over to the shown player, following smoothly and gliding to the next one without going through walls; while a boss is out it shows the boss (every 10 s the next boss), with all 8 players in the ally list and ⚡ marks for their specials; the satellite also changes the cabinet it copies mid-game (only while the link is quiet and both players are alive). Since 20261125: the ally list on the left shows every player, the followed one too; the ticker reads `Welcome to PonMi's SPIKEOUT FE 8-Link ONLINE SYSTEM. ::: Current status Difficulty … ::: Stage …: Area … ::: …/… Player(s) ...` (the difficulty from slot 1's NVRAM); the overlay text has the font's dark edge on top as well
- **Name tags (20261205)** — each player's name over their head (Discord name, or `CHARACTER_BOT` on bot cabinets), in the colour of their costume (black costumes in grey). Shown in the window, the stream picture, on the satellite and on NETLINK clients; **F4** switches what is shown. Since 20261206: a small HP bar under each name (green, yellow under 50 %, red under 25 %) and the special stock as small lightning marks
- **WATCH (20261205)** — up to 4 spectators per host can watch from the lobby (entry ticket over the internet; TCP 55034, opened with UPnP)
- **Bots on online slots (20261205)** — a STREAM / NETLINK / REMOTE slot can have a bot that plays until a player connects, and again 3 seconds after the player leaves
- **Lobby** (20261125) — each server shows its ping (ms) after its name: green under 60, yellow under 120, red above; `-` = no answer (a host on an older build). The setup screen shows the build number next to its title

### Spikeout FE changes

- **5–8 players:** players 5–8 get their own costume colours (made from your own ROM when the game starts; no pictures are shipped), their own name colours on the HUD, and the KO / PK counters and ally stats for 8 players
- **Bonus stages:** players 5–8 get the bonus-stage scores too (all three bonus stages), and their K.O. counts are shown correctly
- **Joining a running game:** a player who joins always joins **GAME A**, the game already in progress
- **Time limit:** with 5 or more players in a game, the in-game countdown is held at 99. With 4 or fewer it runs as in the original
- **3-minute mode is blocked:** pressing START while holding Shift + Beat + Charge + Jump does nothing
- **Enemy textures:** when someone joins, enemy textures that could not be loaded are loaded again (no more black enemies until the next area)
- **Bots** can tell humans from bots through the link itself (no helper files). Their character is chosen in the launcher (BOT CHAR), and they can pick a random character when a game starts
- **Bots (20261121):**
  - With every slot a BOT, slot 1 starts the game by itself. With a LOCAL or STREAM slot, the bots wait for the player to start
  - When no enemy is after a bot, it goes for the boss first. A bot the boss is after keeps 4–6 away and faces it
  - Charge attacks on bosses: from behind, on a dizzy boss, and on a downed boss (released once it is up and no longer invincible), or a lever turn + Beat
  - A bot holding an ally with 3 or more enemies around uses the special attack
- **Bots (20261122):**
  - A bot keeps its target for at least 1.5 seconds (it changes earlier only when the target is gone, grabbed by another player, or replaced by the boss coming after the bot)
  - When a juggled enemy is not hit in the air for a while, the bot dashes at it and finishes with a big jump kick
  - Specials: B+C+J mashed for one second; a special when the bot is low on health while holding or held by an enemy; a lever turn when held by a boss
  - A bot near a boss that turns invincible dashes away
- **Bots (20261122b):**
  - Boss fights in every area: two boss handlers per boss (the bots the boss goes for, lowest slot first) go for the boss only and do not back off; the other bots take on the small fry, those going for a boss handler first
  - Before the boss handlers are picked, a bot goes for the nearest small fry instead of the boss
  - The small-fry handlers use a Shift + Charge combo (five Beats, then Charge let go)
  - A long dash is reset twice the way a player does it (Shift + Charge, the lever back, a new dash), Charge held throughout
  - After an ally hold: the thank-you gesture, then the bot steps away from that ally
  - With 4 or more enemies around and 150 HP or less, B+C becomes the special (B+C+J)
- **Bots (20261123):**
  - One boss handler per boss again (was two). The small-fry handlers guard it first of all: the small fry going for a boss handler or within 3 of one come first, and while there is one, they do not walk off for items or weapons
  - The dash attack's special (B+C+J) is also used only with 150 HP or less, like the other specials
- **Bots (20261124):**
  - The boss-fight roles (boss handler / small-fry handlers), the boss lure (area 87) and the wait mode (keeping 4–6 away from a boss after the bot) are gone: a boss after a bot is fought like any other enemy
  - The "two or more enemies after the bot → B+C, B" rule is gone; the combo is drawn at random
  - A downed enemy is now seen as down (the height check was too tight and missed nine in ten): the bot leaves it and takes another, and hits it as it gets up
  - No pause after a special, after the charge combo's release, after a dash arrival's B+C / C+J, or after a throw
  - A back grab's jump throw goes toward the nearest other enemy (was away from allies)
  - Area 75: the bots no longer get stuck at the start room's swing door
- **Bots (20261125):**
  - Starting: when every cabinet **in the link** is a bot (a 4-link looks at slots 1–4 only), each bot keeps checking whether a game is running — it joins one if there is, and starts one if there is not (they all start together and make one game). With any cabinet in the link that is not a bot, the bots join once that player has started
  - A target that goes down or invincible is dropped at once for an enemy that can be hit (the boss-first rule and the 1.5-second hold no longer bring it back); with nothing else to hit, the bot waits by it and hits it as it gets up. The charge / lever turn at a downed boss is gone
  - Area 75 start room: bosses only until the bot has once been within 1 of a boss; then the small fry too
  - A boss within 2 turning invincible: if the bot is facing it (within 15°) and is not in front of it (more than 90° off its facing), the bot holds C and closes in, letting go as the invincibility ends; otherwise Shift + lever away with a small jump (Jump held 15 frames)
  - Charge from behind a boss: only when facing it within 15° and not in its front half; C is let go at once if the boss turns round
  - A dizzy target while the bot is mid-combo: the combo is dropped, every button let go, and the bot dashes away, then looks for a target again
  - A back grab's jump throw goes away from the nearest ally within 3; with no ally near, toward the nearest other enemy
- **Bots (20261126):** the bot AI has been rebuilt and is smarter
- **Bots (20261127):** marathon mode in areas 6, 27, 29, 40, 41, 43 and 47 — a bot that has a target but neither takes nor lands a hit for 15 seconds (in areas 41 / 47: has no target for 15 seconds) runs a fixed route through the room instead of standing by; being hit ends it
- **Bots (20261130):**
  - Reaching an enemy at dash speed, the bot uses the dash attack (B+C with the lever still pushed)
  - Coming within 3 of its target at dash speed, a bot keeps dashing 20% of the time (then the dash attack) and lets go of the lever 80% of the time
  - Juggling an enemy in the air, a bot now and then (10%) holds C+J and follows with B
  - LINDA holding a boss from the front plays a fixed combo (Beat ×3, Charge held, then B+J)
- **Bots (20261205):**
  - Teamwork and survival: they dodge attacks, retreat to safe spots and healthy allies when low on health, and help allies that are surrounded or low; each character has its own combo list. An 8-link all-bot run now clears Diesel Town with no deaths
  - Fewer specials: the crowd special needs 4 or more enemies within 3 and a hit on the bot in the last 30 frames, and B, C and J no longer come together by accident
  - No slowdown with two bosses out (lighter path searches)
- **GREAT TYPHOON (20261205):** with 5 or more players, a small-fry enemy that is beaten comes back as copies — 1 copy with 5 players, 2 with 6, 3 with 7, 4 with 8 (bosses make no copies). The copies come from the same place and height as the enemy did. An area's "beat nn enemies" counts an enemy when its last copy is beaten. When the area script stops all enemy generators, every small-fry enemy still alive is beaten. On by default; `GreatTyphoon = 0` in Supermodel.ini, or GREAT TYPHOON in PonLuncher's DEVELOP tab, turns it off (the host's setting is used on NETLINK clients too)
- **Damage with 5–8 players (20261205):** the damage players receive grows with the number of players only up to the 4-player amount. Boss HP and recovery still grow as before
- **Boss colours (20261205):** a boss no longer appears with wrong colours when the game's enemy picture places are full (copies holding a place on their own give it up)
- **GREAT TYPHOON (20261206):** when a player opens any door, the copies on the field are removed and no new copies come in that area. Copies only come in while the game's enemy spawn queue has room, so the "too many to open enemy" error no longer appears. An Opera area that could stop progressing (the area did not count its last enemies) now progresses
- **Bots in the Opera (20261206):** with the DIRECT route (`AIRoute3 = 1`), bots run to the gate when it opens and go straight through it
- **Satellite (20261205):** cursor left / right picks who to follow (players, then bosses), up locks it, down lets go; the sky moves with its camera
- **Wide screen (20261130):** the bundled `Supermodel.ini` files have `WideBackground = 1`. The full-screen title pictures (TEAM SPIKEOUT PRESENTS, SPIKEOUT FINAL EDITION) fill the 16:9 screen, the character select stays 4:3, and the stretched background sky scrolls at the same speed as the 3D scenery (the satellite too)
- **Posters (20261130):** the red poster and the "IS THIS REALLY VANDALISM?" billboard show our own pictures, built into the exe (a `Config/poster.png` or `Config/miyabi.png` next to supermodel.exe replaces them; `PosterSwap = 0` turns it off)
- **PonLuncher 3.0.4:** SAVE also writes the DEVELOP values to the single player folder 00, and 00 gets its bot setting (AIPlayer, AIChar) from SLOT 1
- **DEVELOP options (20261127):** MOON SOMERSAULT / MOON SOMERSAULT (CHEST) (how high a downed enemy bounces), PLAYER JUMP (1.0–6.0), BALLERINA THROW (NORAH) (NORAH can follow her front hold with the ballerina throw, which the enemy NORAH never used), FIRST AID CROSS (RED / GREEN)
- **Area 4 garage (20261127):** the shutters stay open during the fight, so enemies that appear later are no longer shut in with 5 or more players
- **Single cabinet (20261127):** with LINKS 1 (or the single player folder 00) Shift + Beat + Charge + Jump + Start enters the 3-minute mode again; it stays blocked on linked cabinets
- **Headless cabinets run faster (20261127):** no 2D drawing on a headless node, and a faster RAM path in the CPU core
- **Enemy list (20261126, test option):** with `EnemyHud = 1` in a node's Supermodel.ini, the live enemies are listed on the left of the game screen (name, life bar, HP, which player each one is after, distance, state, motion ids), in the game font
- **Save states with the link (20261123):** a save or load on one cabinet is done on every cabinet of the link at the same frame
- **BOSS HP x1** also keeps the damage players receive at x1 (it normally grows with the number of players)

</details>

---

## ✅ Tested titles

- **Spikeout Final Edition** (spikeofe) — 2–8 links; 8 players over the internet confirmed

---

## ⚙️ Specifications and limits

- **One player per slot** (no streamed spectators; the satellite node 09 shows the game on the host PC). A slot in use cannot be joined
- **When a player disconnects, their character stands still** (it does not become a bot). The next person who joins that slot takes control
- **3 minutes without input disconnects you automatically** (a warning is shown for the last 30 seconds)
- **Connecting over the internet requires Discord sign-in.** Without sign-in you can only connect from the same PC or your home network
- **The client needs the ROM only for NETLINK slots (and to play alone with LAUNCH)** — a STREAM slot plays without it
- **Connect your controllers before starting** so Windows recognises them (controllers connected later are not detected)
- The client uses the first controller
- Streaming 8 slots at once puts a heavy load on the host. For 8 links a lower resolution (960×540 or 640×360) is recommended (tested: 8 links at 640×360 on an RTX 3060 host)
- The room password option is turned off in the launcher for now (all rooms are public)
- **NETLINK:** the client needs the ROM and **exactly the same supermodel.exe** as the host (the same release). A different exe or ROM is refused when connecting. The host's game settings (BOSS HP x1, NET BUFFER and so on) are sent to the client, so both run the same game
- **NETLINK:** latency is the round trip plus about one frame per NET BUFFER step; far-away players feel the distance as with any online game

---

## 📦 Package contents (host)

One folder per node, next to the launcher (since 20261120):

```
PonMi/
├── PonLuncher.exe              ← launcher (start here)
├── Config/
│   └── PonLuncher.ini          ← the launcher's settings
├── Roms/                       ← put your ROM files here
├── 00/                         ← single player / client
├── 01/                         ← slot 1
│   ├── supermodel.exe
│   ├── Config/Supermodel.ini
│   ├── NVRAM/
│   └── Assets/
├── 02/ … 08/                   ← slots 2–8 (the same)
└── 09/                         ← satellite (spectator) node
```

Each node folder has its own `supermodel.exe`, `Config/Supermodel.ini` and `NVRAM/`. The ROMs in `PonMi/Roms/` are used by every node.
A client only needs `PonMi/00/` and the ROM in `PonMi/Roms/`.

> ⚠️ ROM files are not included. Use ROMs you own.

PonLuncher is distributed as a program only; its source is not part of this repository.

---

## 💻 Requirements

### Host

| Item | Requirement |
|------|-------------|
| OS | Windows 10 / 11, 64-bit |
| CPU | Intel Core i7 or AMD Ryzen 7 or better (single-thread speed matters) |
| GPU | NVIDIA (NVENC) recommended. Other GPUs stream with FFmpeg (CPU) |
| Discord | Member of the designated Discord server |
| Router | UPnP enabled (or forward the ports by hand) |
| Connection | 20 Mbps upload or more recommended (more players need more) |

### Client

| Item | Requirement |
|------|-------------|
| OS | Windows 10 / 11, 64-bit |
| Discord | Member of the designated Discord server (over the internet) |
| Other | The ROM file, an XInput or DirectInput controller (a keyboard also works) |
| NETLINK | The same release as the host. The game runs on the client PC, so it needs a PC that runs Supermodel at full speed (AVX2 CPU) |

> Test machine: Core i7-13700F / RTX 4070 Super 12GB / 64GB RAM / Windows 11 (hosting also tested on an RTX 3060 PC)

---

## 🔌 Ports (UDP)

Slot n uses 4 ports starting at `55000 + (n − 1) × 4`.
A NETLINK slot uses the input and session ports (UDP), and the video port number as **TCP** for the link data (opened with UPnP too); it uses no audio port.

| Slot | Input | Session | Video | Audio |
|------|-------|---------|-------|-------|
| 1 | 55000 | 55001 | 55002 | 55003 |
| 2 | 55004 | 55005 | 55006 | 55007 |
| 3 | 55008 | 55009 | 55010 | 55011 |
| 4 | 55012 | 55013 | 55014 | 55015 |
| 5 | 55016 | 55017 | 55018 | 55019 |
| 6 | 55020 | 55021 | 55022 | 55023 |
| 7 | 55024 | 55025 | 55026 | 55027 |
| 8 | 55028 | 55029 | 55030 | 55031 |

---

## 🚀 Hosting

### 1. Allow it in Windows Firewall

Allow `supermodel.exe` on both private and public networks.

### 2. Add the ROM

Put the ROM file (`spikeofe.zip` etc.) in `PonMi/Roms/`.

### 3. Start PonLuncher (3.1.0)

PonLuncher opens full screen. Its tabs (CONTROLS, GRAPHICS and AUDIO are greyed out for now):

1. **DISCORD**: press LOGIN and sign in to Discord in your browser. Your Discord name appears at the top, and SERVER MEMBER shows YES if you are a member of the server
2. **MAIN** — the link line-up:
   - LINKS: number of links (1–8)
   - SLOT 1–8: the mode of each slot (table below), and the bot's character for a BOT slot — ORIGINAL (the cursor's character), SPIKE, LINDA, TENSHIN or WHITE. From the first BOT slot on, every later slot is BOT
   - ROUTE / ROUTE2 / ROUTE3: the bots' route — ROUTE: FRONT MALL / BACK MALL / FRONT SHIP / BACK SHIP, ROUTE2: OTHER SIDE / TOY SHOP, ROUTE3: COURTYARD / DIRECT
   - BOT OPENS GATE: bots break gates and doors open by themselves. Always on when every slot is a BOT
   - BOT RANDOM CHAR: with ORIGINAL, bots pick a random character when a game starts and keep it when they continue, in link games and in SOLO. Off: each slot has its own fixed character
   - HEADLESS BOT/NL: BOT slots (and NETLINK slots with 2 or more links) run without a window
   - MINIMIZE STREAM: STREAM / NETLINK / REMOTE windows start minimised (the stream is not affected)
   - BOT CONTINUE: a beaten bot continues (ON) or leaves the game (OFF), in link games and in SOLO
   - SATELLITE (09): start the satellite node `PonMi/09` (a spectator screen on the host PC). It is outside the link ring: slot 1 sends it the link data (TCP 55034, this PC only), so it can start late and be closed at any time without stopping the link
   - POST DISCORD: post the room's free and used slots to Discord
3. **HOST** — HOST NAME (the name shown in the lobby), CODEC (H264 / H265), ENCODER (AUTO = NVENC on NVIDIA, FFmpeg otherwise / NVENC / FFMPEG), NET BUFFER (0 / 1 / 2, default 1: frames a NETLINK client keeps in hand; 0 = lowest latency, 2 = smoother on a shaky connection, about 17 ms more per step)
4. **GAME** — REGION and DIFFICULTY, written into the NVRAM of every node with SAVE (linked nodes must use the same region)
5. **DISPLAY** — RESOLUTION (from `Config/Resolution.txt`; KEEP = leave each node as it is), written to the link nodes at LUNCH
6. **DEVELOP** — test options written to every node at LUNCH: ELECTRIC THUNDER, FLAMING KOMA (KNOCK UP / KNOCK SIDE), P1 SUPERNOVA (slot 1 takes no damage), FISH POSE (TIMER STOP: the countdown stays at 99), TARGET MARKER (a marker over each bot's target), BOSS HP x1 (the boss's life and the damage players take stay as for one player), ARENA (the first area as an arena: ENEMIES = the area's enemies, 1 ENEMY = one enemy that comes back and no boss), FRIENDLY ATTACK (shown with ARENA on: 4 VS 4 = players 1–4 against 5–8, ALL = everybody against everybody), HIT SPHERES (shows the hit spheres), and the log switches (leave them off)
7. **SAVE** keeps the settings. On MAIN, **LUNCH** launches every slot and lists the host in the lobby, **STOP** ends it, and **LOBBY** starts `PonMi/00` as a client in the lobby
8. **SOLO** (MAIN, beside LOBBY) starts a game for you alone: you are player 1 and the other places of LINKS (2–8) are bots that join by themselves, all inside the one supermodel.exe of `PonMi/01`. The bots' characters are those chosen in SLOT 2–8 (ORIGINAL / NO BOT = random). It needs the Discord login, and nobody can join from the lobby

| Mode | Meaning |
|------|---------|
| STREAM | A slot for a player over the internet (streamed) |
| NETLINK | A slot for a player over the internet who runs the game from their own ROM (link data, no video) |
| REMOTE | A slot for a player over the internet who picks STREAM or NETLINK when joining |
| LOCAL | A slot played with a controller on the host PC |
| BOT | A slot played by a bot |

> The streaming windows can be minimised. This does not affect the stream.

---

## 🕹️ Playing (client)

1. Start `PonMi/00/supermodel.exe` **with `-lobby`** — for example a shortcut whose target ends in ` -lobby`, or `supermodel.exe -lobby` in a terminal in `PonMi/00`. The lobby opens at once
   - Without `-lobby` the setup screen opens, and **LAUNCH** there starts Spikeout FE on its own (offline, no lobby)
2. Press **LOGIN** at the top right of the lobby (Discord). Once signed in, your Discord name is shown there
3. In the host list, press a **green slot (free, STREAM)**, a **blue slot (free, NETLINK — plays from your own ROM)** or a **light-blue slot (free, REMOTE — you choose STREAM or NETLINK)**. The number after each server name is its ping
4. Once connected, the game screen appears. A NETLINK game goes back to the lobby when you close it

On a NETLINK slot, **F3** shows the round trip, the frames in hand, button → game latency and the data rate.

| Key | Action |
|-----|--------|
| F11 / F12 | Smaller / larger window (the last size is used at the next start) |
| F2 | Picture effects (Spikeout): all on → left half only → off |
| F3 | Frame rate; in online play also connection and latency, on / off |
| F4 | Name tags (off at the start): everyone + enemies → all but yourself + enemies → enemies only → bosses only → off |
| Tab | The names on the tags on / off, the HP bars stay (not on a STREAM slot) |
| ↑ / ↓ | Raise / lower the bitrate |
| ESC | Full screen → window → back to the lobby |

> A host on the same PC or in your home network is found through the same list (the lobby connects to it over the local network).

---

## 🔧 Settings

### Video codec

Chosen with CODEC in the launcher (`Codec = H264` / `Codec = H265` in the ini).

| Codec | Value | Notes |
|-------|-------|-------|
| H.264 (AVC) | `H264` | Default. Light and runs on any PC |
| H.265 (HEVC) | `H265` | Lower bitrate for the same quality. Slightly more CPU load on the client |

> The client decodes the video on the CPU, so any client GPU works.

### Encoder

| Value | Meaning |
|-------|---------|
| `AUTO` | NVENC if there is an NVIDIA GPU, FFmpeg otherwise |
| `NVENC` | Stream with the NVIDIA GPU (low latency; no CUDA Toolkit, the driver is enough) |
| `FFMPEG` | Stream with the CPU (x264 / x265). Works with any GPU |

---

## 🛠️ Building from source

To build supermodel.exe yourself, see [Docs/BUILD_FFMPEG.md](Docs/BUILD_FFMPEG.md).

---

## ⚠️ Windows SmartScreen

The program has no code-signing certificate, so SmartScreen may warn you the first time you run it.
Click **"More info" → "Run anyway"** to start it.

---

## 📜 License

This software is distributed under the **GNU General Public License version 3 (GPL v3)**. The full text is in [LICENSE](LICENSE).

`supermodel.exe` とそのソースは **GPL v3** です。自由に改変・再配布できますが、GPL v3 の条件に従ってください（配布するときは、改変の有無にかかわらず、ソースも GPL v3 で提供すること）。全文は [LICENSE](LICENSE) にあります。PonLuncher.exe は別のプログラムで、GPL ではありません（下の説明をご覧ください）。

- It is based on [Supermodel3](https://github.com/trzy/Supermodel), which is GPL v3, so this modified program as a whole is GPL v3 as well.
- The FFmpeg (`--enable-gpl`), x264 and x265 it contains are GPL too, and the distributed exe is under the GPL. Versions and build steps: [Docs/BUILD_FFMPEG.md](Docs/BUILD_FFMPEG.md).
- Parts of it, mainly the Sega Model 1 and Model 2 and Namco System 21, 22 and 23 support, are based on code from [MAME](https://www.mamedev.org) by Aaron Giles, Alex W. Jackson, Andreas Naive, Angelo Salese, Ariane Fugmann, Bryan McPhail, David Haywood, ElSemi, Ernesto Corvi, Fabio Priuli, Farfetch'd, hap, K.Wilkins, Karl Stenerud, Matthew Daniels, Miguel Angel Horna, Morten Shearman Kirkegaard, Naibo, Nathan Woods, Olivier Galibert, Peter Wilhelmsen, Phil Stroffolino, Philip Bennett, R. Belmont, Robbbert, Ryan Holtz, Samuel Neves, smf, superctr, Tony La Porta, Vas Crabb and Ville Linde. Their code was made available under the BSD 3-Clause License: the full notice is in the Acknowledgments section of [Docs/README.txt](Docs/README.txt).
- Anyone may use, modify and redistribute it. When you distribute it (modified or not), provide the source under GPL v3 too.
- The licenses of the libraries are listed below and in [PonMi_LICENSE.txt](PonMi_LICENSE.txt). Their full license texts are in [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt) (include it when you distribute the exe).
- No game ROM is included.
- **PonLuncher.exe** (the launcher) is a separate program and is not covered by the GPL: it only writes the ini files and starts supermodel.exe with command-line options. It is freeware. You may use it and redistribute it free of charge, unmodified, together with this package. Its source is not published, and it comes with no warranty. **Please do not reverse engineer PonLuncher.exe. Unauthorized access is reported immediately, and the unlock key is changed. / PonLuncher.exe の解析（リバースエンジニアリング）はしないでください。不正アクセスは直ちに通知され、解除キーは変更されます。**

```
Supermodel3-PonMi
Copyright (C) 2026 BackPonBeauty

Based on Supermodel3 (https://github.com/trzy/Supermodel)
Copyright (C) 2003-2026 The Supermodel Team

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
```

## Libraries

This software uses the following libraries (~~struck through~~ = no longer used in this version).

### [Firebase](https://firebase.google.com/)
- Realtime Database and Authentication through their REST API (no SDK)
- License: https://firebase.google.com/terms
- Copyright 2023 Google LLC.

### ~~[Newtonsoft.Json](https://www.newtonsoft.com/json)~~
- ~~License: MIT~~
- ~~Copyright (c) 2007 James Newton-King~~

### ~~[SharpDX](http://sharpdx.org/)~~
- ~~License: MIT~~
- ~~Copyright (c) 2010-2015 SharpDX - Alexandre Mutel~~

### ~~[System.Reactive](https://github.com/dotnet/reactive)~~
- ~~License: MIT~~
- ~~Copyright (c) .NET Foundation and Contributors~~

### [miniupnpc](https://github.com/miniupnp/miniupnp)
- [License: BSD 3-Clause License](https://github.com/miniupnp/miniupnp/blob/master/LICENSE)
- Copyright (c) 2005-2022, Thomas BERNARD. All rights reserved.

### ~~[ViGEm Bus Driver](https://vigem.org/)~~
- ~~[License: MIT License](https://github.com/ViGEm/ViGEmBus/blob/master/LICENSE)~~
- ~~Copyright (c) 2016-2022 Nefarius Software Solutions e.U.~~

### [NVIDIA CUDA Toolkit](https://developer.nvidia.com/cuda-toolkit)
- Only the CUDA driver API header (`cuda.h`) at build time. Not needed to run (the CUDA runtime is not used)
- [License: CUDA Toolkit EULA](https://docs.nvidia.com/cuda/eula/index.html)
- Copyright (c) 2020 NVIDIA Corporation. All rights reserved.

### [NVIDIA Video Codec SDK](https://developer.nvidia.com/nvidia-video-codec-sdk)
- Only the header `nvEncodeAPI.h` is included in the source (that file is MIT-licensed). Encoding uses the GPU driver's `nvEncodeAPI64.dll`, loaded at run time
- License: MIT License (at the top of `Src/Video/nvEncodeAPI.h`)
- Copyright (c) 2010-2024 NVIDIA Corporation

### ~~[Concentus & Concentus.Oggfile](https://github.com/lostindetails/Concentus)~~
- ~~License: Microsoft Public License (MS-PL)~~
- ~~Copyright (c) 2015 Logan Stromberg~~

### ~~[LiteDB](https://www.litedb.org/)~~
- ~~[License: MIT License](https://github.com/mbdavid/LiteDB/blob/master/LICENSE)~~
- ~~Copyright (c) 2015 Maurício David~~

### ~~[NAudio](https://github.com/naudio/NAudio)~~
- ~~[License: MIT License](https://github.com/naudio/NAudio/blob/master/LICENSE)~~
- ~~Copyright (c) 2020 Mark Heath~~

### ~~[Mono.Nat](https://github.com/mono/mono.nat)~~
- ~~[License: MIT License](https://github.com/mono/mono.nat/blob/master/LICENSE)~~
- ~~Copyright (c) Alan McGovern and Contributors~~

### [FFmpeg](https://www.ffmpeg.org/)
- This build includes x264 / x265, so it is GPL (`--enable-gpl`)
- Version: `master` commit `a5e6c01` (2026-07-15, `8.0.git`). Build steps: [Docs/BUILD_FFMPEG.md](Docs/BUILD_FFMPEG.md)
- [License: GPL ver.2 or later (this build) / LGPL ver.2.1 or later (FFmpeg itself)](https://www.ffmpeg.org/legal.html)
- Copyright (c) 2000-2026 the FFmpeg developers

### [x264](https://www.videolan.org/developers/x264.html) (new)
- H.264 software encoding (FFMPEG encoder)
- Version: 0.165.r3222.b35605a (MSYS2 package, static library)
- [License: GPL ver.2 or later](https://code.videolan.org/videolan/x264/-/blob/master/COPYING)
- Copyright (c) the x264 project

### [x265](https://www.videolan.org/developers/x265.html) (new)
- H.265 software encoding (FFMPEG encoder)
- Version: 4.1 (MSYS2 package, static library)
- [License: GPL ver.2 or later](https://bitbucket.org/multicoreware/x265_git/src/master/COPYING)
- Copyright (c) MulticoreWare, Inc

### ~~[FirebaseDatabase.net](https://github.com/step-up-labs/firebase-database-dotnet)~~
- ~~[License: MIT License](https://github.com/step-up-labs/firebase-database-dotnet/blob/master/LICENSE)~~
- ~~Copyright (c) 2017 Step Up Labs, Inc.~~

### ~~[FirebaseAuthentication.net](https://github.com/step-up-labs/firebase-authentication-dotnet)~~
- ~~[License: MIT License](https://github.com/step-up-labs/firebase-authentication-dotnet/blob/master/LICENSE)~~
- ~~Copyright (c) 2017 Step Up Labs, Inc.~~

### [SDL2](https://www.libsdl.org/)
- [License: zlib License](https://www.libsdl.org/license.php)
- Copyright (c) 1997-2026 Sam Lantinga

### [SDL2_net](https://github.com/libsdl-org/SDL2_net)
- [License: zlib License](https://github.com/libsdl-org/SDL2_net/blob/main/LICENSE.txt)
- Copyright (c) 1997-2026 Sam Lantinga

### [zlib](https://zlib.net/)
- [License: zlib License](https://zlib.net/zlib_license.html)
- Copyright (c) 1995-2026 Jean-loup Gailly and Mark Adler

### [Minizip](https://github.com/madler/zlib/tree/master/contrib/minizip) (new)
- Reads the ROM zip files
- License: zlib License
- Copyright (c) 1998-2010 Gilles Vollant

### [Dear ImGui](https://github.com/ocornut/imgui)
- [License: MIT License](https://github.com/ocornut/imgui/blob/master/LICENSE.txt)
- Copyright (c) 2014-2026 Omar Cornut

### [TinyXML-2](https://github.com/leethomason/tinyxml2)
- [License: zlib License](https://github.com/leethomason/tinyxml2/blob/master/LICENSE.txt)
- Copyright (c) 2011-2026 Lee Thomason

### [GLEW](https://glew.sourceforge.net/) (new)
- [License: Modified BSD License / MIT License](https://github.com/nigels-com/glew/blob/master/LICENSE.txt)
- Copyright (c) the GLEW authors (Milan Ikits, Marcelo Magallon, Nigel Stewart and others)

### [minimp3](https://github.com/lieff/minimp3) (new)
- [License: CC0 1.0](https://github.com/lieff/minimp3/blob/master/LICENSE)
- lieff

### [libiconv](https://www.gnu.org/software/libiconv/) (new)
- [License: LGPL ver.2.1 or later](https://www.gnu.org/software/libiconv/)
- Copyright (c) Free Software Foundation, Inc.

### [Opus](https://www.opus-codec.org/)
- [License: BSD 3-Clause License](https://github.com/xiph/opus/blob/master/COPYING)
- Copyright (c) 2001-2026 Xiph.Org Foundation, Skype Limited, Octasic, Jean-Marc Valin, Timothy B. Terriberry, CSIRO, Gregory Maxwell, Mark Borgerding, Erik de Castro Lopo

### [Musashi M68K Emulator](https://github.com/kstenerud/Musashi)
- Used under the GPL with the permission of Karl Stenerud (see `Src/CPU/68K/Musashi`)
- Copyright (c) Karl Stenerud

### Services used (new)
- [Discord](https://discord.com/): sign-in (OAuth2 / PKCE), server membership check, slot status posts through a webhook — [Discord Developer Terms of Service](https://discord.com/developers/docs/policies-and-agreements/developer-terms-of-service)
- [Cloudflare Workers](https://workers.cloudflare.com/): the entry-ticket server (checks Discord membership and signs the ticket)

---

## 💬 Community

- [BackPonBeauty](https://github.com/BackPonBeauty) — GitHub
- [patreon.com/PonMi](https://patreon.com/PonMi) — Patreon
- [discord.com/invite/zpKBFDA52f](https://discord.com/invite/zpKBFDA52f) — Discord
- [back_pon_beauty](https://twitch.tv/back_pon_beauty) — Twitch
