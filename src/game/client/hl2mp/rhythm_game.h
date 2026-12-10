/**
 * @file rhythm_game.h
 * @brief Judging and scoring for the rhythm minigame, independent of rendering and input.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef RHYTHM_GAME_H
#define RHYTHM_GAME_H
#ifdef _WIN32
#pragma once
#endif

#include "rhythm_simfile.h"

namespace Rhythm
{
	enum class Judgment
	{
		None,
		Perfect,
		Great,
		Good,
		Miss,
	};

	// Timing windows, in seconds either side of the note.
	constexpr double WINDOW_PERFECT = 0.045;
	constexpr double WINDOW_GREAT   = 0.090;
	constexpr double WINDOW_GOOD    = 0.135;

	/// How long a hold can be let go before it counts as dropped.
	constexpr double HOLD_RELEASE_GRACE = 0.25;

	struct NoteState
	{
		Judgment judgment = Judgment::None;
		bool holdActive = false;   ///< Head was hit and the hold hasn't finished or dropped.
		bool holdOk = false;
		bool holdDropped = false;
		double releasedAt = -1.0;  ///< Song time the key was let go during a hold, or -1 while held.
	};

	struct Results
	{
		int perfect = 0;
		int great = 0;
		int good = 0;
		int miss = 0;
		int holdsOk = 0;
		int holdsDropped = 0;
		int maxCombo = 0;
		double percent = 0.0;
	};

	class Game
	{
	public:
		explicit Game( Chart chart );

		void Press( int column, double songTime );
		void Release( int column, double songTime );

		/// Marks notes that went past their window as missed and resolves holds.
		void Update( double songTime );

		/// Counts every note that hasn't been judged yet as a miss (used when quitting early).
		void MissRemaining();

		const Chart &GetChart() const { return m_chart; }
		const std::vector<NoteState> &GetStates() const { return m_states; }
		bool IsColumnHeld( int column ) const { return m_held[column]; }

		/// Song time at which the last note (or hold) ends.
		double GetLastNoteTime() const { return m_lastNoteTime; }

		Judgment GetLastJudgment() const { return m_lastJudgment; }
		double GetLastJudgmentTime() const { return m_lastJudgmentTime; }
		int GetCombo() const { return m_combo; }

		Results GetResults() const;

	private:
		void Judge( size_t index, Judgment judgment, double songTime );
		void DropHold( size_t index );

		Chart m_chart;
		std::vector<NoteState> m_states;
		bool m_held[NUM_COLUMNS] = {};

		int m_combo = 0;
		Results m_results;
		Judgment m_lastJudgment = Judgment::None;
		double m_lastJudgmentTime = 0.0;
		double m_lastNoteTime = 0.0;
	};
}

#endif // RHYTHM_GAME_H
