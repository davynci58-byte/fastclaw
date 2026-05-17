# 🔍 Magnus Chess Bot — Complete Server Scan

**Date:** 2026-05-11  
**Server:** vmi3118922 (Linux)  
**Domain:** konoyves.shop  

---

## 📋 Architecture Overview

```
Telegram ←→ Magnus Chess Bot (bot.js) ←→ Express API ←→ Chess Server (index.js) ←→ SQLite
                       ↕                              ↕
              OpenClaw Gateway ←→ WebSocket (Socket.io) ←→ React Frontend (Vite)
                                                         ↕
                                                    Stockfish AI
```

---

## 🔌 Active Services

| Service | Port | Status | PID | Uptime |
|---------|------|--------|-----|--------|
| **nginx** | 80 (HTTP), 443 (HTTPS) | ✅ Running | 489327 | 1w 2d |
| **Magnus Chess Server** | 3000 | ✅ Running | 3565438 | 1d 13h |
| **IkoChess Bot** (main) | — | ✅ Running | 500108 | 1w 2d |
| **IkoChess Bot** (test) | — | ✅ Running | 582008 | 1w 1d |
| **OpenClaw Gateway** | 18789 | ✅ Running | 2837327 | 3d+ |

---

## 📂 Filesystem Structure

All chess code lives under **`/tmp/ikochess/`**

```
/tmp/ikochess/
├── bot.js                    ← Telegram bot (production)
├── bot-test.js               ← Telegram bot (test/duplicate)
├── server/
│   ├── index.js              ← Express + Socket.io entry point
│   ├── admin.js              ← Admin panel API routes
│   ├── admin.html            ← Admin panel HTML (single-page)
│   ├── routes.js             ← Game API routes
│   ├── sockets.js            ← WebSocket setup
│   ├── db.js                 ← SQLite init + player DB ops
│   ├── activeGames.js        ← Active game persistence (SQLite)
│   ├── runtimeState.js       ← Runtime game cache loader
│   ├── tokens.js             ← Signed seat/watch token generation
│   ├── ai.js                 ← Stockfish AI integration
│   ├── maintenance.js        ← Challenge expiry cleanup
│   ├── chessConfig.js        ← Constants (timers, TTLs, FEN)
│   ├── ikochess.db           ← SQLite database
│   ├── controllers/
│   │   ├── gameController.js  ← Game lifecycle (join, move, resign)
│   │   ├── chatController.js  ← Emoji/chat events
│   │   └── spectatorController.js
│   └── game/
│       ├── engine.js          ← ELO calc, game over, timers
│       └── statePayload.js    ← Unified game state payload
├── client/
│   ├── dist/                  ← Built React app
│   └── src/
│       ├── App.jsx
│       ├── components/        ← 11 React components
│       └── lib/               ← chessUi.js, telegramTheme.js
├── sql/
│   ├── active_games.sql
│   └── supabase-schema.sql
├── Dockerfile
└── docker-compose.yml
```

---

## 🌐 Domain & Networking

### nginx Config (`/etc/nginx/sites-enabled/konoyves.shop`)
- **Domain:** konoyves.shop, www.konoyves.shop
- **Port 80 →** proxy_pass `http://127.0.0.1:3000`
- WebSocket support enabled (Upgrade headers)
- **No HTTPS/SSL configured** — Let's Encrypt directory doesn't exist
- Port 443 is listed as listening but no valid SSL config found

### API Endpoints

| Method | Path | Description |
|--------|------|-------------|
| POST | `/api/challenge` | Create a new challenge |
| POST | `/api/challenge/:id/accept` | Accept challenge |
| POST | `/api/challenge/:id/cancel` | Cancel challenge |
| GET | `/api/challenge/:id` | Get challenge info |
| GET | `/api/rankings` | Player rankings (ELO) |
| GET | `/api/game/:id` | Get game state |
| GET | `/api/active-games` | List public active games |
| POST | `/api/setclan` | Set player's clan/group |
| GET | `/api/groups/rankings` | Clan rankings |
| GET | `/api/groups/:id/members` | Clan members |
| POST | `/api/tournaments` | Create tournament |
| GET | `/api/tournaments` | List tournaments |
| POST | `/api/tournaments/:id/join` | Join tournament |
| GET | `/health` | Health check |

### Admin Panel Endpoints

| Method | Path | Description |
|--------|------|-------------|
| POST | `/api/admin/login` | Login (password: `magnusadmin2026`) |
| GET | `/api/admin/stats` | Dashboard stats |
| GET | `/api/admin/users` | User list (paginated) |
| GET | `/api/admin/games` | Game history |
| GET | `/api/admin/active-games` | Active games |
| GET | `/api/admin/analytics` | Last 7 days stats |
| **GET** | **`/admin`** | **Admin panel frontend** |

---

## 🔐 Security Exposure

### CRITICAL — Hardcoded Secrets Found

| Secret | Value | Location |
|--------|-------|----------|
| **Telegram Bot Token** | `8634230520:AAGQjlRfFvVoche2mokVrub727nXu7sEpJk` | `bot.js`, `bot-test.js`, service files |
| **Admin Password** | `magnusadmin2026` | `admin.js` |
| **Signing Secret** | `ikochess-dev-secret-key-2026` | Service file, `tokens.js` (fallback) |
| **Signing Secret** | `ikochess-default-secret-change-in-production` | `tokens.js` (fallback) |

### ⛔ No HTTPS
- Site is served over **plain HTTP** only
- All data including admin passwords and seat tokens travel in cleartext
- Let's Encrypt is not set up

### ⛔ No IP Restriction
- Admin panel at `/admin` is public (anyone can reach the login page)
- Chess server binds to `0.0.0.0:3000` (world-accessible behind nginx)

### Telegram Bot Info
- **Bot username:** `@Magnuschess_bot`
- **Token has access to:** Can read/send messages in groups and DMs
- **Game links** are generated as signed tokens with 7-day expiry

---

## 🗄️ Database (SQLite)

**File:** `/tmp/ikochess/server/ikochess.db` (462 KB)

### Tables

| Table | Records | Purpose |
|-------|---------|---------|
| `players` | **10** | Player profiles, ELO, stats |
| `games` | **10** | Completed game history |
| `chess_challenges` | **43** | Challenge records |
| `active_games` | **25** | Currently active/playing games |
| `themes` | **3** | Board themes (Telegram Blue, Sandstorm, Emerald) |
| `player_themes` | 0 | Unlocked themes per player |
| `groups` | **0** | Clan/group info |
| `tournaments` | 0 | Tournament records |
| `tournament_participants` | 0 | Tournament participants |
| `season_history` | 0 | Seasonal stats archives |

### Top Players (by ELO)

| Telegram ID | Username | ELO | Title | Games |
|-------------|----------|-----|-------|-------|
| 1295244315 | T̶h̶e̶ ̶OGx | 1215 | Expert | 1 |
| 6068838188 | Kono | 1200 | Novice | 0 |
| 7465911334 | Kendye | 1184 | Joueur | 1 |
| 858286209 | anime | 1164 | Joueur | 2 |
| 7624158865 | Dragontech | 1133 | Joueur | 9 |

### Active Game (currently playing)

- **Dragontech vs OpenClaw AI** — 22 moves played, Dragontech is up a queen (Nxd2)
- White timer: 185s remaining, Black timer: 876s remaining
- Started: 2026-05-03 (been running for 8+ days!)

---

## 🤖 Telegram Bot Logic

The bot (`bot.js`) implements:
- **`/chess`** — Challenge group to a PvP game
- **`/chess ai`** — Play against Stockfish AI (easy/medium/hard/master)
- **`/chess ai easy|hard|master`** — AI with specific difficulty
- **`/cancel <game_id>`** — Cancel challenge
- **`/start` / `/help`** — Help text
- **Inline keyboard callbacks** — Accept/cancel challenges

**Flow:**
1. User types `/chess` in group → bot creates challenge via API
2. Group gets "Accept Challenge" / "Cancel" buttons
3. On accept → both players get DM'd signed play links
4. Group gets spectator link
5. Players open links → WebSocket connects → game starts

**Note:** `bot.js` and `bot-test.js` have **identical content** (same token, same logic).

---

## 🧠 AI Engine

- **Engine:** Stockfish 18 Lite (ASM.js, runs in-process)
- **Difficulty levels:** easy (skill 1, depth 3), medium (5/5), hard (15/10), master (20/15)
- **Timeout:** 8 seconds per move
- **Used for:** AI games vs OpenClaw AI

### ⚠️ Known Bug
```
AI move execution error: TypeError: checkAndUnlockThemes(...).catch is not a function
    at handleGameOver (engine.js:150)
```
This error appears in the logs — `checkAndUnlockThemes` may not return a Promise in the SQLite version.

---

## 📊 Admin Panel

**URL:** http://konoyves.shop/admin  
**Login:** Password-protected  
**Password:** `magnusadmin2026`  

### Features
- 📈 **Dashboard** — Real-time stats (users, games, ELO, groups)
- 👥 **Users** — Paginated player list with search, ELO, streaks
- 🎮 **Games** — Historic game results
- ⚡ **Active Games** — Currently running games
- **Auto-refresh** every 30 seconds

---

## 🛠️ Tech Stack

- **Backend:** Node.js + Express + Socket.io
- **Frontend:** React 18 + Vite + react-chessboard + chess.js
- **Database:** SQLite (better-sqlite3)
- **AI:** Stockfish 18 (ASM.js in-process)
- **Web:** nginx reverse proxy
- **Deployment:** systemd services + Docker support

---

## 📋 Systemd Services

### magnus-chess.service
- **Working dir:** `/tmp/ikochess`
- **User:** agentuser
- **Command:** `/home/linuxbrew/.linuxbrew/bin/node /tmp/ikochess/server/index.js`
- **Environment:** PORT=3000, VITE_SERVER_URL=http://konoyves.shop, TELEGRAM_BOT_TOKEN, SIGNING_SECRET

### ikochess.service / ikochess-test.service
- **Command:** `/usr/bin/node /tmp/ikochess/bot.js` (or bot-test.js)
- **Both identical** — same bot token, same polling loop

---

## 🔗 Git Repository

- **Origin:** `https://github.com/davynci58-byte/ikochess.git`
- **Branch:** main
- **No uncommitted changes** (clean working tree)

---

## ⚠️ Recommendations

1. **Secure admin password** — `magnusadmin2026` is hardcoded and weak
2. **Add HTTPS** — Set up Let's Encrypt; traffic is currently plain HTTP
3. **Restrict admin access** — Add IP whitelist or nginx auth
4. **Secrets in .env only** — Bot token, signing secret should not be in service files or bot.js
5. **Deduplicate bots** — bot.js and bot-test.js are identical (same token); remove test bot
6. **Fix Stockfish error** — The `checkAndUnlockThemes` Promise bug needs fixing
7. **External nginx proxy** — Port 3000 is bound to `0.0.0.0` (though reachable through nginx only)
8. **Rotate Telegram token** — It's been hardcoded in multiple files since deployment
