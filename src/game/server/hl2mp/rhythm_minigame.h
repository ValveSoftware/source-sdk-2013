/**
 * @file rhythm_minigame.h
 * @brief Server side of the rhythm minigame: starts it on a player's client and receives the score.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef RHYTHM_MINIGAME_H
#define RHYTHM_MINIGAME_H
#ifdef _WIN32
#pragma once
#endif

class CBasePlayer;

struct RhythmMinigameOptions
{
	float flDuration = 0.0f;  ///< Seconds to play for, including the lead-in. 0 plays the whole song.
	bool bLocked = false;     ///< The player can't quit with Escape, and the score screen closes by itself.
	bool bFlashIn = false;    ///< The screen flashes white and fades into the minigame.
	bool bFreeze = true;      ///< Freeze the player and block game input. Otherwise they can still move and look around.
	/// If set, the player's team gets (score% - 100) points when it ends (so usually a loss), with
	/// this popup label. Disconnecting before the end costs the full 100.
	const char *pszPenaltyLabel = nullptr;
};

/**
 * Starts the rhythm minigame on the player's client. If it freezes them, they're
 * unfrozen when their client reports the score (or a load error).
 * Bots can't play, so a freezing minigame just freezes them for flDuration.
 *
 * @param pszSong  Loaded from songs/<song>/<song>.sm on the client. Empty picks a random
 *                 song from the client's own songs folder.
 */
void StartRhythmMinigame( CBasePlayer *pPlayer, const char *pszSong, const char *pszDifficulty = "Hard",
                          const RhythmMinigameOptions &options = {} );

#endif // RHYTHM_MINIGAME_H
