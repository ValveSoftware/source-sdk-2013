Add in a "lucky box" thing that can be spawned around the map and when you pick it up it gives you a random item out of some set (eventually just ones that I've added)
Add an installer for windows that downloads the sdk and puts the mod files in the correct steam location by pulling them from my github
add a knife with inspect animations
add a grenade that gives people that see it psychosis for the rest of the game and random models appear on their screen even though they aren't actually there

---

## Decisions (Q&A with Brent, 2026-12-09)

### Lean / slide fixes (branch `movement`)
- Lean: increase to 20 degrees.
- Slide after jump: landing with crouch held and enough speed starts a slide (crouch can be pressed any time in the air). Crouch-jumping onto a crate at speed will also slide; accepted.
- Slide camera: roll toward the slide's direction relative to where you look (slide left -> tilt left, right -> tilt right, straight ahead -> level). Replaces the fixed left tilt.

### Branches / commits
- Commit locally, don't push. Movement work on `movement`; AK on its own `ak47` branch; each TODO feature on its own local branch (based on another branch when it needs something from it).

### Lucky box
- Spawns at random player-spawn points; server keeps N boxes (cvar, default 3); a picked-up box respawns somewhere else after 30 s. Works on any map.
- Items: mod items only (AK-47, ant bomb, flashbang, flash mob, psychosis grenade, knife). List lives in an editable script file.

### Psychosis grenade
- Lasts until map change (survives death).
- Every few seconds a random HL2 model (zombies, headcrabs, combine, players, props) appears near the victim for a few seconds, only on their screen.

### Knife
- No real model yet: CS-style knife (fast slash on left click, heavy stab on right, backstab kills) using the crowbar model as a placeholder.
- Inspect: done in code by moving/rotating the view model. Bound to G (G was dropprimary; G now inspects).

### Windows installer
- Tag-triggered GitHub Action builds Windows + Linux and uploads a zip to GitHub Releases.
- install.ps1 (plus a .bat to double-click) triggers the SDK install via steam://install/243750 and unzips the latest release into Steam's sourcemods folder.
- Repo is / will be public, so downloads need no login.

---

## Status (Claude, 2026-12-09 overnight)

All local commits, nothing pushed. Branches:

| Branch | Based on | What |
|---|---|---|
| `movement` | rhythm-minigame tip | CS:S movement, lean, slide + the 20 deg / slide-after-jump / slide-roll fixes |
| `ak47` | `movement` | AK-47 + spray system |
| `knife` | `movement` | weapon_knife + `inspect` on G |
| `psychosis` | `movement` | weapon_psychosis + client hallucinations |
| `luckybox` | `movement` | item_luckybox, sv_luckybox_count, scripts/luckybox_items.txt |
| `installer` | `master` | .github/workflows/release.yml + installer/install.bat/.ps1 |
| `all-features` | `luckybox` | test merge of ak47 + knife + psychosis into luckybox (checked out; current binaries are this build) |

Open questions / things to decide are in the overnight report.

---

## Round 2 feedback (Brent, 2026-12-10)

Issues: slide model too tall (plays crouch-walk); psychosis needs a visible "it went off" cue (brief green flash), auditory hallucinations, and moving phantoms (running at you / around corners); lucky boxes don't work on CS:S maps.

### Decisions (Q&A with Brent, 2026-12-10)
- Slide pose: full crouch (idle crouch, not crouch-walk), with the whole model tilted back ~30 deg and lower, like a feet-first slide. Done on server and client so hitboxes match.
- Psychosis green flash: not asked; Claude's default = brief green screen flash for each affected player (like the flashbang, but short and green).
- Psychosis sounds (all four, victim-only, positioned around them, HL2 sounds): phantom's own sound when it appears; fake combat (gunshots, reloads, grenade bounce, impacts); fake footsteps (running up behind, jump/land); voices (citizen/combine/G-Man lines).
- Phantom movement (all four): charge at you and vanish just before reaching you; start hidden around a corner/doorway edge and run out toward you; run across your view and vanish; some still stand and stare. Props stay still or slide toward you.
- Lucky box on CS:S: cause = boxes only used HL2DM spawn classes. Fix: if the map has a nav mesh, place boxes at random nav areas across the map; otherwise spawn points (now including info_player_terrorist / counterterrorist).

### Status (Claude, 2026-12-10)

| Branch | New commit | What |
|---|---|---|
| `movement` | 812a1db5 | Slide pose: still crouch + body leaned back 30 deg (server bones too, so hitboxes follow) |
| `luckybox` | a19005b3 | Boxes placed across the nav mesh when the map has one, else spawn points (now incl. CS:S T/CT). nav_file.cpp: load .nav from GAME path + skip CS:S per-area data (it made the loader hang) |
| `psychosis` | ccb75cec | Green flash, fake sounds (gunfire/impacts, reload, grenade bounce+tick, footsteps behind, landing, voices), moving phantoms (stand / charge / around corner / run past) |
| `all-features` | 030136d8 | Merged the three above; current binaries are this build |

Tested in game: slide pose (bot frozen in the pose, viewed from all sides); boxes on de_dust2 (v16 nav), cs_office (v9 nav), dm_lockdown (no nav, spawn fallback), pickup + 30 s respawn on nav; green flash; each phantom behavior; G-Man walk; fake footsteps confirmed playing via snd_show.
Not verified: server hitbox positions during the slide (same transform code as lean); hearing the sounds (no audio here).

---

## FPS leaderboard (Brent, 2026-12-10)

"an fps leaderboard for everyone that's connected; display the user and their fps on the top right side of the screen"

### Decisions (Q&A with Brent, 2026-12-10)
- Leaderboard sits in the very top-right corner; the kill feed (also top right in HL2MP) moves down to start just below it.
- Lists real players only (no bots), highest FPS first, updated once a second.

### Status (2026-12-10)
| Item | Branch | State |
|---|---|---|
| FPS leaderboard, top right, humans only, highest first | `fps-leaderboard` (off `master`), merged into `all-features` | Done; tested on dm_lockdown and de_dust2, kill feed sits below it; reports via KeyValues (console fps_report removed) |
- Anti-fake (2026-12-10): the FPS report goes through ServerCmdKeyValues (not typeable in the console) instead of an fps_report console command. No rate limit.

---

## Round-based Red vs Blue (Brent, 2026-12-10)

"round based, rounds should be like 5-10 minutes, and it should be really easy to add/subtract points from a team. Start with 100 points on killing an enemy player, and play to say 1000 points. the teams should be red vs blue, with the score at the top, red on left blue on right"

### Decisions (Q&A with Brent, 2026-12-10)
- Round ends when a team reaches 1000 or the timer runs out (default 10 min, server setting). On time-out the higher score wins; equal is a draw.
- Best of N rounds, default best of 3 (server setting). Between rounds: show the winner ~10 s with players frozen, then reset the map, respawn everyone, team scores to 0. Match ends when a team has the majority; then the map changes.
- Teams renamed Red and Blue (Rebels = Red, Combine = Blue, same models), and player models tinted red/blue.
- Scoring: +100 for killing an enemy, -100 for a team kill. Nothing else.
- Follow-up (Brent, 2026-12-10): friendly fire on by default; mp_timelimit/mp_fraglimit gone is good; player stats resetting each round is fine; negative scores are fine; tint to be judged later.

### Status (2026-12-10)
| Item | Branch | State |
|---|---|---|
| Rounds, Red vs Blue, scoring, top score bar, team tint | `rounds` (off `master`), merged into `all-features` | Done; tested on dm_lockdown and de_dust2 (time-out draw, score-limit win, team kill -100, best-of-3 match end + map change, lucky boxes refill after resets) |
| Crash on CS:S maps at round reset (stale g_pLastSpawn) | `rounds` | Fixed: CS:S spawn points kept through map resets (bug was already on master via mp_restartgame) |
| Rare crash in HL2MP bot AI right after a map reset | — | Open: seen once in ~15 resets on de_dust2, not reproducible. Possible fix: call TheNextBots().OnRoundRestart() in RestartGame like TF2 does. Brent to decide |

---

## Loadout, inspects, FPS/hysteria points, Cain tax (Brent, 2026-12-10)

"make each player begin with knife ak pistol. add inspects to pistol and ak. add a +2point/second to the team with the highest FPS, and a +3 for the team with the lowest FPS. If a team member is below 60FPS, add 1 point for every frame below 60 every second. add a "hysteria" deduction of -1 point per second for each team member in psychosis. call friendly fire "cain tax" when deducting points from a player."

### Decisions (Q&A with Brent, 2026-12-10)
- Spawn with only knife, AK, pistol (plus ammo). Other weapons still come from map pickups and lucky boxes.
- Highest/lowest FPS team = team of the single fastest / single slowest human player. Bots don't count.
- Psychosis (and hysteria) wears off when the round ends.
- Popup for all point events (kills, Cain tax, FPS bonuses, hysteria).
- Change (Brent, 2026-12-10): popups under the score bar for everything EXCEPT the FPS points; FPS points go off to the side (small text under the FPS leaderboard).

### Status (2026-12-10)
| Item | Branch | State |
|---|---|---|
| Spawn with knife, AK, pistol; AK/pistol inspect (knife inspect moved to shared helper) | `loadout` (knife + ak47), merged into `all-features` | Done; tested |
| FPS points (side, under leaderboard), hysteria, Cain tax, popups for labeled events | `team-bonuses` (rounds + fps-leaderboard + psychosis), merged into `all-features` | Done; tested. Open: low-FPS points dominate (one 18-FPS player wins a round in ~20 s) |

### Follow-up (Brent, 2026-12-10)
- Low-FPS points capped at 10 per player per second.
- Bots don't count for hysteria.
- Flash mob grenade: when a hit player's rhythm minigame ends, their team loses (100 - score%) points, with a popup like Cain tax ("FLASH MOB").
| Low-FPS cap 10/player, bots out of hysteria, flash mob penalty (100 - score%) with "FLASH MOB" popup | `team-bonuses` (cd49e634), merged into `all-features` | Done; cap and flash mob tested, bot hysteria exclusion not tested in game |
- Flash mob (Brent, 2026-12-10): score over 100% gives the team points (score% - 100); disconnecting during the minigame costs the full 100.
| Flash mob extra credit gains points, disconnect costs 100, bots never scored | `team-bonuses`, merged into `all-features` | Done; 0% path retested. Extra credit can't happen yet (score maxes at 100%); disconnect path not tested (needs a second client) |

### Psychosis tint + sniper (Brent, 2026-12-10)
- Players in psychosis get a slight green tint at the screen edges (branch `psychosis`).
- New AWP-style sniper rifle, scope done properly, placeholder model (branch `sniper`).
| Psychosis edge tint (TINT_ALPHA 22, TINT_DEPTH 0.15) | `psychosis` (712aef15), merged into `all-features` | Done; tested |
| AWP-style sniper `weapon_awp` (crossbow model placeholder), drawn scope | `sniper` off `movement` (512eaf55), merged into `all-features` | Done; zoom levels, scope, re-scope after bolt, one-shot kill tested. Only via `give weapon_awp` for now |
| Fix: mp_restartgame didn't cure psychosis | `team-bonuses` (b328f309), merged into `all-features` | Done; tested |

### AWP follow-up (Brent, 2026-12-11)
- AWP in the lucky boxes.
- AWP always dropped on death (even when not the active weapon) for someone else to pick up.
- Wall penetration (CS:S .338 Magnum rules: up to 3 walls, 45 units of power scaled by material, damage kept per wall by material).
- AWP ignores suit armor.
| AWP in lucky boxes | `luckybox` (76ce42f6), merged into `all-features` | Done; tested (box gave the AWP) |
| AWP dropped on death, wall penetration, ignores armor | `sniper` (2a15d7ba, 85674e8b), merged into `all-features` | Done; tested: through a 16u dirt wall (30% dmg), through a door into a bot (100 -> 66), 90-armor bot took full damage, dropped AWP picked up after respawn. Not through players, sky or displacements. Dropped AWPs are removed by the round reset like any dropped weapon |

### AWP through players + installer songs (Brent, 2026-12-11)
- AWP bullets penetrate players too.
- Windows installer: point at a song folder and copy the songs into the game's songs folder.
| AWP through players (CS:S: a body costs 24 power, halves damage, counts toward the 3) | `sniper` (c0e9e806), merged into `all-features` | Done; tested: two bots in a line took 115 and 57.5 |
| Installer asks to add songs, folder picker, copies every .sm song under it (chart -> songs\<name>\<name>.sm, .mp3/.wav -> sound\songs\<name>\) | `installer` (605b4dd8), merged into `all-features` | Done; NOT run (no Windows/PowerShell here). Songs with only .ogg play without music |
| Installer: first asks "1) Install or update the mod / 2) Only add songs" (songs-only needs the mod installed) | `installer`, merged into `all-features` | Done; NOT run (no Windows/PowerShell here) |

### Chaser grenade (Brent, 2026-12-11)
- Grenade that spawns a NextBot-style entity that chases everyone, has 500 health and kills on touch.
| `weapon_chaser`: after 1.5 s an `npc_chaser` NextBot appears (500 HP, runs 250 u/s at the nearest living player on any team incl. the thrower, nav mesh path or straight line without one, kills on touch credited to the thrower; fast zombie model placeholder) | `chaser` off `movement` (3b2bc2da), merged into `all-features` | Done; tested on de_dust2 (nav): crossed from T spawn to CT spawn and killed me in ~15 s, died to the 5th AWP body shot. On dm_lockdown (no nav) it never reached me. A kill on someone other than the thrower not seen. Only via `give weapon_chaser` for now |

### Chaser in lucky box + honor duel (Brent, 2026-12-11)
- Chaser grenade in the lucky boxes.
- Honor duel item: use it, pick a player, both get teleported into an enclosed area a random distance apart, backs to each other, 3-2-1 countdown, fight to the death.
- Q&A: arena auto-built in the biggest open spot (walls + ceiling); pick from a name list, target is forced; own loadouts; winner returns to where they were, fully healed; fully frozen during the countdown; sealed off (players and bullets) and announced in chat; 60 s limit then both die; in the lucky box.
| Chaser + honor duel in lucky boxes | `luckybox` (c46dc7a4, f6178942), merged into `all-features` | Done; list only (the box itself was tested with the AWP) |
| `weapon_duel`: click opens a name menu (keys 1-7, 8/9 pages, 0 cancel); arena of invisible walls (`duel_wall`) + ceiling outlined with beams; start spots back to back with a clear line between them; frozen 3-2-1 (center text); outsiders can't hurt duelists or be hurt by them, duelists can hurt each other even on the same team; winner sent back + healed after 2 s; 60 s then both die; one duel at a time; chat announcements | `duel` off `movement` (06a95168), merged into `all-features` | Done; tested on de_dust2 vs a bot: menu, countdown with view locked, win (returned to exact spot, 60 -> 100 hp), loss, timeout (both die), walls stop movement and bullets, cleanup. Not tested: outsider damage blocked (needs a 3rd player), teammates dueling, maps without a nav mesh |
- Follow-up (Brent, 2026-12-11): bigger countdown text, nothing else.
| Big gold 3-2-1-GO in the middle of the screen (HUD element `hud_duel_countdown.cpp`, DuelCountdown user message) | `duel` (61be9924), merged into `all-features` | Done; tested in game |
