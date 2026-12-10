/**
 * @file hl2mp_fps_leaderboard.cpp
 * @brief Server side of the FPS leaderboard: stores each player's reported
 * frame rate and sends the list of human players' numbers to everyone once a
 * second. See hl2mp_fps_leaderboard.h.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_fps_leaderboard.h"
#include <KeyValues.h>

#include <algorithm>
#include <array>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	/// Last report from the player in each slot. The user ID tells a new player in the
	/// same slot from the one who sent the report.
	struct Report
	{
		int iUserID = -1;
		int iFPS = 0;
	};
	std::array<Report, MAX_PLAYERS + 1> s_Reports;

	class CFPSLeaderboardSystem : public CAutoGameSystemPerFrame
	{
	public:
		CFPSLeaderboardSystem() : CAutoGameSystemPerFrame( "CFPSLeaderboardSystem" ) {}

		void LevelInitPostEntity() override
		{
			s_Reports.fill( Report() );
			m_flNextSend = 0.0f;
		}

		void FrameUpdatePostEntityThink() override
		{
			if ( gpGlobals->curtime < m_flNextSend )
				return;
			m_flNextSend = gpGlobals->curtime + HL2MPFPSLeaderboard::UPDATE_INTERVAL;

			std::array<int, MAX_PLAYERS + 1> listed;
			int nListed = 0;
			for ( int i = 1; i <= gpGlobals->maxClients; ++i )
			{
				CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
				if ( pPlayer && !pPlayer->IsFakeClient() && s_Reports[i].iUserID == pPlayer->GetUserID() )
					listed[nListed++] = i;
			}

			CBroadcastRecipientFilter filter;
			UserMessageBegin( filter, HL2MPFPSLeaderboard::MESSAGE );
				WRITE_BYTE( nListed );
				for ( int i = 0; i < nListed; ++i )
				{
					WRITE_BYTE( listed[i] );
					WRITE_SHORT( s_Reports[listed[i]].iFPS );
				}
			MessageEnd();
		}

	private:
		float m_flNextSend = 0.0f;
	};

	CFPSLeaderboardSystem g_FPSLeaderboardSystem;
}

bool FPSLeaderboard_HandleKeyValues( CBasePlayer *pPlayer, KeyValues *pKeyValues )
{
	if ( !FStrEq( pKeyValues->GetName(), HL2MPFPSLeaderboard::REPORT_COMMAND ) )
		return false;

	if ( pPlayer )
	{
		const int iFPS = std::clamp( pKeyValues->GetInt( HL2MPFPSLeaderboard::REPORT_KEY_FPS ), 0, HL2MPFPSLeaderboard::MAX_FPS );
		s_Reports[pPlayer->entindex()] = { pPlayer->GetUserID(), iFPS };
	}
	return true;
}

int FPSLeaderboard_GetFPS( CBasePlayer *pPlayer )
{
	const Report &report = s_Reports[pPlayer->entindex()];
	return report.iUserID == pPlayer->GetUserID() ? report.iFPS : -1;
}
