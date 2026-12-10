/**
 * @file hl2mp_rounds.h
 * @brief Round-based Red vs Blue: round states, point values, and the server
 * settings for round length, score limit and best-of count.
 *
 * To change a team's score from anywhere on the server:
 *     HL2MPRules()->AddTeamPoints( TEAM_RED, 50 );
 *     HL2MPRules()->AddTeamPoints( TEAM_BLUE, -25 );
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_ROUNDS_H
#define HL2MP_ROUNDS_H
#ifdef _WIN32
#pragma once
#endif

class ConVar;

enum class RoundState
{
	NotStarted,	///< Before the first round of the map.
	Playing,
	RoundOver,	///< Break between rounds: the winner is shown and players are frozen.
	MatchOver,	///< A team has won the match; the map changes after the break.
};

/// Points given to (or, if negative, taken from) a team.
namespace HL2MPPoints
{
	constexpr int ENEMY_KILL = 100;
	constexpr int TEAM_KILL = -100;
}

extern ConVar mp_round_time;		///< Minutes per round.
extern ConVar mp_round_scorelimit;	///< Points that win a round.
extern ConVar mp_round_bestof;		///< Rounds per match; the first team to win most of them wins.
extern ConVar mp_round_break;		///< Seconds to show the winner between rounds.

/// Round wins needed to win the match.
int HL2MPRounds_WinsNeeded();

#endif // HL2MP_ROUNDS_H
