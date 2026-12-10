/**
 * @file rhythm_simfile.h
 * @brief Loads StepMania .sm simfiles into note timings for the rhythm minigame.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef RHYTHM_SIMFILE_H
#define RHYTHM_SIMFILE_H
#ifdef _WIN32
#pragma once
#endif

#include "tier0/valve_minmax_off.h"
#include <string>
#include <vector>
#include "tier0/valve_minmax_on.h"

namespace Rhythm
{
	/// dance-single has four columns, in this order: Left, Down, Up, Right.
	constexpr int NUM_COLUMNS = 4;

	/// One note. Times are in seconds from the start of the music file.
	struct Note
	{
		int column = 0;
		double time = 0.0;
		double endTime = 0.0; ///< Same as time for taps; when to let go for holds.
		bool isHold = false;
	};

	struct Chart
	{
		std::string title;
		std::string musicFile;   ///< #MUSIC as written in the .sm (relative to the song folder).
		std::string difficulty;
		std::vector<Note> notes; ///< Sorted by time.
	};

	/**
	 * Parses .sm text and extracts the dance-single chart with the given
	 * difficulty (case-insensitive).
	 *
	 * Supports #OFFSET, #BPMS, #STOPS/#FREEZES, taps, holds, and rolls (played
	 * as holds). Mines, lifts, fakes, and keysounds are ignored.
	 *
	 * @return false with `error` filled in if the file or chart can't be used.
	 */
	bool LoadChart( const std::string &smText, const std::string &difficulty, Chart &out, std::string &error );
}

#endif // RHYTHM_SIMFILE_H
