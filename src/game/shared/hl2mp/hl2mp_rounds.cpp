/**
 * @file hl2mp_rounds.cpp
 * @brief Round-based Red vs Blue. A round ends when a team reaches the score
 * limit or the round timer runs out (higher score wins; equal is a draw). After
 * a short break the map resets for the next round. The first team to win most
 * of the best-of rounds wins the match, and then the map changes.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_gamerules.h"

#ifdef CLIENT_DLL
#include "c_team.h"
#else
#include "team.h"
#endif

#ifndef CLIENT_DLL
#include "hl2mp_announcer.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar mp_round_time( "mp_round_time", "10", FCVAR_NOTIFY | FCVAR_REPLICATED, "Minutes per round.", true, 0.1f, false, 0.0f );
ConVar mp_round_scorelimit( "mp_round_scorelimit", "3000", FCVAR_NOTIFY | FCVAR_REPLICATED, "Points that win a round.", true, 1.0f, false, 0.0f );
ConVar mp_round_bestof( "mp_round_bestof", "3", FCVAR_NOTIFY | FCVAR_REPLICATED, "Rounds per match; the first team to win most of them wins.", true, 1.0f, false, 0.0f );
ConVar mp_round_break( "mp_round_break", "10", FCVAR_NOTIFY | FCVAR_REPLICATED, "Seconds to show the winner between rounds.", true, 0.0f, false, 0.0f );

int HL2MPRounds_WinsNeeded()
{
	return mp_round_bestof.GetInt() / 2 + 1;
}

float CHL2MPRules::GetRoundStateTimeLeft() const
{
	return MAX( 0.0f, m_flRoundStateEndTime - gpGlobals->curtime );
}

int CHL2MPRules::GetRoundWins( int iTeam ) const
{
	if ( iTeam == TEAM_RED )
		return m_iRedRoundWins;
	if ( iTeam == TEAM_BLUE )
		return m_iBlueRoundWins;
	return 0;
}

#ifndef CLIENT_DLL

void CHL2MPRules::AddTeamPoints( int iTeam, int iPoints, const char *pszLabel )
{
	if ( GetRoundState() != RoundState::Playing || ( iTeam != TEAM_RED && iTeam != TEAM_BLUE ) )
		return;

	CTeam *pTeam = GetGlobalTeam( iTeam );
	const bool bWasNegative = pTeam->GetScore() < 0;
	pTeam->AddScore( iPoints );
	if ( !bWasNegative && pTeam->GetScore() < 0 )
		Announcer_Play( iTeam == TEAM_RED ? "Announcer.RedNegative" : "Announcer.BlueNegative" );

	if ( pszLabel )
	{
		CBroadcastRecipientFilter filter;
		UserMessageBegin( filter, HL2MPPoints::MESSAGE );
			WRITE_BYTE( iTeam );
			WRITE_LONG( iPoints );
			WRITE_STRING( pszLabel );
		MessageEnd();
	}

	if ( pTeam->GetScore() >= mp_round_scorelimit.GetInt() )
		EndRound( iTeam );
}

void CHL2MPRules::RoundThink()
{
	switch ( GetRoundState() )
	{
	case RoundState::NotStarted:
		StartRound( true, false );
		break;

	case RoundState::Playing:
		if ( gpGlobals->curtime >= m_flRoundStateEndTime )
		{
			const int iRed = GetGlobalTeam( TEAM_RED )->GetScore();
			const int iBlue = GetGlobalTeam( TEAM_BLUE )->GetScore();
			EndRound( iRed > iBlue ? TEAM_RED : iBlue > iRed ? TEAM_BLUE : TEAM_UNASSIGNED );
		}
		break;

	case RoundState::RoundOver:
		if ( gpGlobals->curtime >= m_flRoundStateEndTime )
			StartRound( false, true );
		break;

	case RoundState::MatchOver:
		// Shows the scoreboard, then changes the map.
		if ( gpGlobals->curtime >= m_flRoundStateEndTime )
			GoToIntermission();
		break;
	}
}

void CHL2MPRules::StartRound( bool bNewMatch, bool bResetMap )
{
	if ( bNewMatch )
	{
		m_iRoundNumber = 0;
		m_iRedRoundWins = 0;
		m_iBlueRoundWins = 0;
	}

	m_iRoundNumber = m_iRoundNumber + 1;
	m_iRoundWinner = TEAM_UNASSIGNED;
	m_iRoundState = static_cast<int>( RoundState::Playing );
	m_flRoundStateEndTime = gpGlobals->curtime + mp_round_time.GetFloat() * 60.0f;

	if ( bResetMap )
	{
		// Rebuilds the map, respawns everyone and zeroes the team scores. The state is
		// already Playing, so respawned players aren't frozen.
		RestartGame();
	}
	else
	{
		GetGlobalTeam( TEAM_RED )->SetScore( 0 );
		GetGlobalTeam( TEAM_BLUE )->SetScore( 0 );
	}
}

void CHL2MPRules::EndRound( int iWinner )
{
	if ( iWinner == TEAM_RED )
		m_iRedRoundWins = m_iRedRoundWins + 1;
	else if ( iWinner == TEAM_BLUE )
		m_iBlueRoundWins = m_iBlueRoundWins + 1;

	const int iWinsNeeded = HL2MPRounds_WinsNeeded();
	const bool bMatchOver = m_iRedRoundWins >= iWinsNeeded || m_iBlueRoundWins >= iWinsNeeded
		|| m_iRoundNumber >= mp_round_bestof.GetInt();

	if ( bMatchOver )
	{
		m_iRoundWinner = m_iRedRoundWins > m_iBlueRoundWins ? TEAM_RED
			: m_iBlueRoundWins > m_iRedRoundWins ? TEAM_BLUE : TEAM_UNASSIGNED;
		m_iRoundState = static_cast<int>( RoundState::MatchOver );
	}
	else
	{
		m_iRoundWinner = iWinner;
		m_iRoundState = static_cast<int>( RoundState::RoundOver );
	}
	m_flRoundStateEndTime = gpGlobals->curtime + mp_round_break.GetFloat();

	if ( iWinner == TEAM_RED || iWinner == TEAM_BLUE )
		Announcer_Play( iWinner == TEAM_RED ? "Announcer.RedWins" : "Announcer.BlueWins" );

	for ( int i = 1; i <= gpGlobals->maxClients; ++i )
	{
		if ( CBasePlayer *pPlayer = UTIL_PlayerByIndex( i ) )
			pPlayer->AddFlag( FL_FROZEN );
	}
}

#endif // !CLIENT_DLL
