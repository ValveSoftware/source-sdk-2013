/**
 * @file c_rhythm_minigame.h
 * @brief Client side of the rhythm minigame: the overlay, input, audio, and score screen.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef C_RHYTHM_MINIGAME_H
#define C_RHYTHM_MINIGAME_H
#ifdef _WIN32
#pragma once
#endif

#include "inputsystem/ButtonCode.h"

namespace Rhythm
{
	/// True while the minigame (or its score screen) is up.
	bool IsMinigameActive();

	/// True while the minigame is up and blocking game input (keys and mouse look).
	bool IsMinigameTakingOverInput();

	/// Key handler for the client mode while the minigame is active. Returns 0 to swallow the key.
	int MinigameKeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding );
}

#endif // C_RHYTHM_MINIGAME_H
