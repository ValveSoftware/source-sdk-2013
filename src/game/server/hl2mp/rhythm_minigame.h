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

/**
 * Freezes the player in place and starts the rhythm minigame on their client.
 * The song is loaded from songs/<song>/<song>.sm on the client.
 * The player is unfrozen when their client reports the score (or a load error).
 */
void StartRhythmMinigame( CBasePlayer *pPlayer, const char *pszSong, const char *pszDifficulty = "Hard" );

#endif // RHYTHM_MINIGAME_H
