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

CON_COMMAND( fps_report, "Sent by clients once a second with their frame rate, for the FPS leaderboard." )
{
	CBasePlayer *pPlayer = UTIL_GetCommandClient();
	if ( !pPlayer || args.ArgC() < 2 )
		return;

	s_Reports[pPlayer->entindex()] = { pPlayer->GetUserID(), std::clamp( atoi( args.Arg( 1 ) ), 0, HL2MPFPSLeaderboard::MAX_FPS ) };
}
