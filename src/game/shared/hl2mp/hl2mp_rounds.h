/**
 * @file hl2mp_rounds.h
 * @brief Round-based Red vs Blue: round states, point values, and the server
 * settings for round length, score limit and best-of count.
 *
 * To change a team's score from anywhere on the server:
 *     HL2MPRules()->AddTeamPoints( TEAM_RED, 50 );
 *     HL2MPRules()->AddTeamPoints( TEAM_BLUE, -25, "PENALTY" );	// with a popup under the team's score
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
	constexpr int TEAM_KILL = -100;	///< "Cain tax"

	// Every second (hl2mp_team_bonuses.cpp).
	constexpr int HIGHEST_FPS = 2;	///< Team of the fastest player.
	constexpr int LOWEST_FPS = 3;	///< Team of the slowest player.
	constexpr int LOW_FPS_THRESHOLD = 60;	///< Plus 1 per frame a player is below this,
	constexpr int LOW_FPS_MAX = 10;			///< up to this many per player.
	constexpr int HYSTERIA = -1;	///< Per human team member in psychosis.

	/// User message to everyone when a team's score changes: byte team, long points, string label.
	constexpr const char *MESSAGE = "TeamPoints";
}

extern ConVar mp_round_time;		///< Minutes per round.
extern ConVar mp_round_scorelimit;	///< Points that win a round.
extern ConVar mp_round_bestof;		///< Rounds per match; the first team to win most of them wins.
extern ConVar mp_round_break;		///< Seconds to show the winner between rounds.

/// Round wins needed to win the match.
int HL2MPRounds_WinsNeeded();

#endif // HL2MP_ROUNDS_H
