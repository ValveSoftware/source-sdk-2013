/**
 * @file rhythm_game.cpp
 * @brief Judging and scoring for the rhythm minigame, independent of rendering and input.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "rhythm_game.h"

#include "tier0/valve_minmax_off.h"
#include <algorithm>
#include <cmath>
#include "tier0/valve_minmax_on.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace Rhythm
{
namespace
{
	// Score weights. A Perfect on every note and every hold held = 100%.
	constexpr int POINTS_PERFECT = 3;
	constexpr int POINTS_GREAT   = 2;
	constexpr int POINTS_GOOD    = 1;
	constexpr int POINTS_HOLD_OK = 3;
}

Game::Game( Chart chart )
	: m_chart( std::move( chart ) ), m_states( m_chart.notes.size() )
{
	for ( const Note &note : m_chart.notes )
		m_lastNoteTime = std::max( m_lastNoteTime, note.endTime );
}

void Game::Press( int column, double songTime )
{
	if ( column < 0 || column >= NUM_COLUMNS || m_held[column] )
		return;

	m_held[column] = true;

	// Pressing again during a hold's grace period picks it back up.
	for ( NoteState &state : m_states )
	{
		if ( state.holdActive && state.releasedAt >= 0.0 &&
		     m_chart.notes[&state - m_states.data()].column == column )
		{
			state.releasedAt = -1.0;
			return;
		}
	}

	// Hit the earliest unjudged note in this column that's inside the window.
	for ( size_t i = 0; i < m_chart.notes.size(); ++i )
	{
		const Note &note = m_chart.notes[i];
		if ( note.column != column || m_states[i].judgment != Judgment::None )
			continue;

		const double delta = std::fabs( songTime - note.time );
		if ( note.time - songTime > WINDOW_GOOD )
			break; // notes are sorted, so everything after this is too far away too

		if ( delta <= WINDOW_GOOD )
		{
			const Judgment judgment = delta <= WINDOW_PERFECT ? Judgment::Perfect
			                        : delta <= WINDOW_GREAT   ? Judgment::Great
			                                                  : Judgment::Good;
			Judge( i, judgment, songTime );

			if ( note.isHold )
				m_states[i].holdActive = true;
			return;
		}
	}
}

void Game::Release( int column, double songTime )
{
	if ( column < 0 || column >= NUM_COLUMNS )
		return;

	m_held[column] = false;

	for ( size_t i = 0; i < m_states.size(); ++i )
	{
		if ( m_states[i].holdActive && m_chart.notes[i].column == column )
			m_states[i].releasedAt = songTime;
	}
}

void Game::Update( double songTime )
{
	for ( size_t i = 0; i < m_chart.notes.size(); ++i )
	{
		const Note &note = m_chart.notes[i];
		NoteState &state = m_states[i];

		if ( state.judgment == Judgment::None && songTime > note.time + WINDOW_GOOD )
		{
			Judge( i, Judgment::Miss, songTime );
			if ( note.isHold )
				DropHold( i );
			continue;
		}

		if ( !state.holdActive )
			continue;

		// Letting go inside the grace period before the end still counts as held.
		const bool graceExpired = state.releasedAt >= 0.0 && songTime - state.releasedAt > HOLD_RELEASE_GRACE &&
		                          state.releasedAt + HOLD_RELEASE_GRACE < note.endTime;
		if ( graceExpired )
		{
			DropHold( i );
		}
		else if ( songTime >= note.endTime )
		{
			state.holdActive = false;
			state.holdOk = true;
			++m_results.holdsOk;
		}
	}
}

void Game::MissRemaining()
{
	for ( size_t i = 0; i < m_states.size(); ++i )
	{
		if ( m_states[i].judgment == Judgment::None )
		{
			Judge( i, Judgment::Miss, m_lastJudgmentTime );
			if ( m_chart.notes[i].isHold )
				DropHold( i );
		}
		else if ( m_states[i].holdActive )
		{
			DropHold( i );
		}
	}
}

Results Game::GetResults() const
{
	Results results = m_results;

	int holdCount = 0;
	for ( const Note &note : m_chart.notes )
		holdCount += note.isHold ? 1 : 0;

	const int maxPoints = POINTS_PERFECT * (int)m_chart.notes.size() + POINTS_HOLD_OK * holdCount;
	const int points = POINTS_PERFECT * results.perfect + POINTS_GREAT * results.great +
	                   POINTS_GOOD * results.good + POINTS_HOLD_OK * results.holdsOk;

	results.percent = maxPoints > 0 ? 100.0 * points / maxPoints : 0.0;
	return results;
}

void Game::Judge( size_t index, Judgment judgment, double songTime )
{
	m_states[index].judgment = judgment;
	m_lastJudgment = judgment;
	m_lastJudgmentTime = songTime;

	switch ( judgment )
	{
	case Judgment::Perfect: ++m_results.perfect; ++m_combo; break;
	case Judgment::Great:   ++m_results.great;   ++m_combo; break;
	case Judgment::Good:    ++m_results.good;    m_combo = 0; break;
	case Judgment::Miss:    ++m_results.miss;    m_combo = 0; break;
	case Judgment::None:    break;
	}

	m_results.maxCombo = std::max( m_results.maxCombo, m_combo );
}

void Game::DropHold( size_t index )
{
	NoteState &state = m_states[index];
	if ( state.holdDropped || state.holdOk )
		return;

	state.holdActive = false;
	state.holdDropped = true;
	++m_results.holdsDropped;
}
}
