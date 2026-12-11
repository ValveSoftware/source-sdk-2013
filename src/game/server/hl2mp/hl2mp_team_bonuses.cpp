/**
 * @file hl2mp_team_bonuses.cpp
 * @brief Points given every second of a round:
 *  - +2 to the team of the human player with the highest FPS,
 *  - +3 to the team of the human player with the lowest FPS,
 *  - +1 per frame each human player is below 60 FPS (at most 10 each), to their team,
 *  - "hysteria": -1 per human team member in psychosis.
 * Bots don't count: they report no FPS and don't actually hallucinate. A tie between
 * players on different teams for highest (or lowest) gives nobody those points.
 * Psychosis wears off when the round ends. Hysteria pops up under the team's
 * score; the FPS points show under the FPS leaderboard instead.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_gamerules.h"
#include "hl2mp_fps_leaderboard.h"
#include "hl2mp_psychosis.h"

#include <algorithm>
#include <array>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	constexpr float AWARD_INTERVAL = 1.0f;

	/// The team holding the highest (or lowest) value seen so far; TEAM_UNASSIGNED if none or tied.
	struct Extreme
	{
		int iValue = 0;
		int iTeam = TEAM_UNASSIGNED;
		bool bTied = false;

		void Consider( int iCandidate, int iCandidateTeam, bool bHigherWins )
		{
			const bool bBetter = bHigherWins ? iCandidate > iValue : iCandidate < iValue;
			const bool bFirst = iTeam == TEAM_UNASSIGNED && !bTied;
			if ( bFirst || bBetter )
			{
				*this = { iCandidate, iCandidateTeam, false };
			}
			else if ( iCandidate == iValue && iCandidateTeam != iTeam )
			{
				bTied = true;
			}
		}

		int Winner() const { return bTied ? TEAM_UNASSIGNED : iTeam; }
	};

	class CTeamBonusSystem : public CAutoGameSystemPerFrame
	{
	public:
		CTeamBonusSystem() : CAutoGameSystemPerFrame( "CTeamBonusSystem" ) {}

		void LevelInitPostEntity() override
		{
			m_flNextTick = 0.0f;
			m_flRoundEndTime = 0.0f;
		}

		void FrameUpdatePostEntityThink() override
		{
			CHL2MPRules *pRules = HL2MPRules();
			if ( !pRules )
				return;

			// A new round without a round end in between (mp_restartgame) cures too.
			if ( pRules->GetRoundState() != RoundState::Playing || pRules->GetRoundStateEndTime() != m_flRoundEndTime )
			{
				m_flRoundEndTime = pRules->GetRoundStateEndTime();
				Psychosis_CureAll();
				m_flNextTick = 0.0f;
				return;
			}

			// The first tick is a second into the round.
			if ( m_flNextTick == 0.0f )
				m_flNextTick = gpGlobals->curtime + AWARD_INTERVAL;
			if ( gpGlobals->curtime < m_flNextTick )
				return;

			m_flNextTick = gpGlobals->curtime + AWARD_INTERVAL;
			AwardPoints( pRules );
		}

	private:
		static void AwardPoints( CHL2MPRules *pRules )
		{
			Extreme fastest;
			Extreme slowest;
			std::array<int, TEAM_RED + 1> fpsPoints{};
			std::array<int, TEAM_RED + 1> inPsychosis{};

			for ( int i = 1; i <= gpGlobals->maxClients; ++i )
			{
				CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
				if ( !pPlayer )
					continue;

				const int iTeam = pPlayer->GetTeamNumber();
				if ( iTeam != TEAM_RED && iTeam != TEAM_BLUE )
					continue;

				if ( pPlayer->IsFakeClient() )
					continue;

				if ( Psychosis_IsAffected( pPlayer ) )
					++inPsychosis[iTeam];

				const int iFPS = FPSLeaderboard_GetFPS( pPlayer );
				if ( iFPS < 0 )
					continue;

				fastest.Consider( iFPS, iTeam, true );
				slowest.Consider( iFPS, iTeam, false );
				fpsPoints[iTeam] += std::clamp( HL2MPPoints::LOW_FPS_THRESHOLD - iFPS, 0, HL2MPPoints::LOW_FPS_MAX );
			}

			if ( fastest.Winner() != TEAM_UNASSIGNED )
				fpsPoints[fastest.Winner()] += HL2MPPoints::HIGHEST_FPS;
			if ( slowest.Winner() != TEAM_UNASSIGNED )
				fpsPoints[slowest.Winner()] += HL2MPPoints::LOWEST_FPS;

			CBroadcastRecipientFilter filter;
			UserMessageBegin( filter, HL2MPFPSLeaderboard::POINTS_MESSAGE );
				WRITE_SHORT( fpsPoints[TEAM_RED] );
				WRITE_SHORT( fpsPoints[TEAM_BLUE] );
			MessageEnd();

			for ( const int iTeam : { TEAM_RED, TEAM_BLUE } )
			{
				if ( fpsPoints[iTeam] > 0 )
					pRules->AddTeamPoints( iTeam, fpsPoints[iTeam] );
				if ( inPsychosis[iTeam] > 0 )
					pRules->AddTeamPoints( iTeam, HL2MPPoints::HYSTERIA * inPsychosis[iTeam], "HYSTERIA" );
			}
		}

		float m_flNextTick = 0.0f;
		float m_flRoundEndTime = 0.0f;	///< Of the round being scored; changes when a new round starts.
	};

	CTeamBonusSystem g_TeamBonusSystem;
}
