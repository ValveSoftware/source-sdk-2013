/**
 * @file hl2mp_announcer.cpp
 * @brief Map-wide announcer sounds: round wins, negative team scores, Cain tax and dominations.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_announcer.h"

#include <array>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	constexpr int DOMINATION_KILLS = 3;

	constexpr const char *SOUNDS[] =
	{
		"Announcer.RedWins", "Announcer.BlueWins", "Announcer.RedNegative", "Announcer.BlueNegative",
		"Announcer.CainTax", "Announcer.Domination",
	};

	/// s_kills[a][b]: times player a has killed player b since b last killed a.
	std::array<std::array<int, MAX_PLAYERS + 1>, MAX_PLAYERS + 1> s_kills{};
}

void Announcer_Precache()
{
	for ( const char *pszSound : SOUNDS )
		CBaseEntity::PrecacheScriptSound( pszSound );
}

float Announcer_Play( const char *pszSound )
{
	CBroadcastRecipientFilter filter;
	filter.MakeReliable();
	float flDuration = 0.0f;
	CBaseEntity::EmitSound( filter, 0, pszSound, nullptr, 0.0f, &flDuration );
	return flDuration;
}

void Announcer_PlayerKilled( CBasePlayer *pKiller, CBasePlayer *pVictim )
{
	if ( !pKiller || !pVictim || pKiller == pVictim )
		return;

	const int iKiller = pKiller->entindex();
	const int iVictim = pVictim->entindex();
	s_kills[iVictim][iKiller] = 0;
	if ( ++s_kills[iKiller][iVictim] == DOMINATION_KILLS )
		Announcer_Play( "Announcer.Domination" );
}

void Announcer_PlayerLeft( CBasePlayer *pPlayer )
{
	if ( !pPlayer )
		return;

	const int iPlayer = pPlayer->entindex();
	s_kills[iPlayer].fill( 0 );
	for ( auto &row : s_kills )
		row[iPlayer] = 0;
}
