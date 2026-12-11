/**
 * @file hl2mp_duel.cpp
 * @brief Honor duels: the player menu, the arena, and the duel itself (honor_duel).
 *
 * The arena is a box of invisible walls (duel_wall) plus a ceiling, outlined with beams.
 * It's put where the most open floor space is found around nav areas, spawn points and
 * the two duelists. Anyone else standing inside is moved to a spawn point. Round resets
 * remove the duel along with its walls.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_duel.h"
#include "hl2mp_duel_wall.h"
#include "beam_shared.h"
#include "collisionutils.h"
#include "nav_mesh.h"
#include "nav_area.h"
#include "world.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	constexpr int COUNTDOWN = 3;
	constexpr float FIGHT_TIME = 60.0f;		///< After this, both die.
	constexpr float RETURN_DELAY = 2.0f;	///< The winner sees the win before being sent back.

	constexpr float MAX_HALF_SIZE = 512.0f;	///< The arena is at most 1024 x 1024...
	constexpr float MAX_HEIGHT = 320.0f;	///< ...and this tall.
	constexpr float MIN_LENGTH = 384.0f;
	constexpr float MIN_WIDTH = 128.0f;
	constexpr float MIN_HEIGHT = 100.0f;
	constexpr float MIN_DISTANCE = 256.0f;	///< Shortest distance between the duelists, if the arena is long enough.
	constexpr float EDGE_MARGIN = 48.0f;	///< Duelists start at least this far from the walls.
	constexpr float STEP_HEIGHT = 18.0f;
	constexpr float WALL_THICKNESS = 16.0f;
	constexpr float WALL_DEPTH = 256.0f;	///< How far the walls reach below the floor, for slopes and pits.
	constexpr int TOP_NAV_AREAS = 40;		///< The biggest nav areas are tried, plus as many random ones.
	constexpr int PLACEMENT_TRIES = 16;

	constexpr const char *BEAM_SPRITE = "sprites/laserbeam.vmt";

	constexpr int NAMES_PER_PAGE = 7;
	constexpr int SLOT_PREVIOUS = 8;
	constexpr int SLOT_NEXT = 9;
	constexpr int SLOT_CANCEL = 10;	///< The 0 key.

	/// Alive, playing, and not frozen (e.g. in the rhythm minigame).
	bool IsFreeToDuel( CBasePlayer *pPlayer )
	{
		return pPlayer && pPlayer->IsConnected() && pPlayer->IsAlive() && !pPlayer->IsObserver()
			&& !( pPlayer->GetFlags() & FL_FROZEN );
	}

	/// Where the arena goes and where the duelists start in it.
	struct Arena
	{
		Vector vecMins;	///< Inside of the walls; z is the floor where it was measured.
		Vector vecMaxs;
		std::array<Vector, 2> vecStart;
		std::array<QAngle, 2> angStart;
	};

	bool IsInsideArena( CBaseEntity *pEntity, const Arena &arena )
	{
		const Vector vecPad( WALL_THICKNESS, WALL_THICKNESS, WALL_THICKNESS );
		return IsBoxIntersectingBox( pEntity->GetAbsOrigin() + pEntity->WorldAlignMins(), pEntity->GetAbsOrigin() + pEntity->WorldAlignMaxs(),
		                             arena.vecMins - vecPad - Vector( 0, 0, WALL_DEPTH ), arena.vecMaxs + vecPad );
	}

	/// Spots to measure: the biggest nav areas and some random ones, spawn points, and the duelists.
	std::vector<Vector> GetCandidateSpots( CBasePlayer *pA, CBasePlayer *pB )
	{
		std::vector<Vector> spots{ pA->GetAbsOrigin(), pB->GetAbsOrigin() };

		std::vector<CNavArea *> areas;
		for ( int i = 0; i < TheNavAreas.Count(); ++i )
			areas.push_back( TheNavAreas[i] );
		std::sort( areas.begin(), areas.end(), []( const CNavArea *a, const CNavArea *b )
		{
			return a->GetSizeX() * a->GetSizeY() > b->GetSizeX() * b->GetSizeY();
		} );
		for ( int i = 0; i < (int)areas.size() && i < TOP_NAV_AREAS; ++i )
			spots.push_back( areas[i]->GetCenter() );
		if ( (int)areas.size() > TOP_NAV_AREAS )
		{
			for ( int i = 0; i < TOP_NAV_AREAS; ++i )
				spots.push_back( areas[RandomInt( TOP_NAV_AREAS, areas.size() - 1 )]->GetCenter() );
		}

		static const char *const s_spawnClasses[] =
		{
			"info_player_deathmatch", "info_player_combine", "info_player_rebel", "info_player_start",
			"info_player_terrorist", "info_player_counterterrorist",
		};
		for ( const char *pszClass : s_spawnClasses )
		{
			for ( CBaseEntity *pSpawn = gEntList.FindEntityByClassname( nullptr, pszClass ); pSpawn; pSpawn = gEntList.FindEntityByClassname( pSpawn, pszClass ) )
				spots.push_back( pSpawn->GetAbsOrigin() );
		}

		return spots;
	}

	/// Measures the open space around a spot. Returns its score (bigger is better), or -1 if there isn't enough room.
	float MeasureSpot( const Vector &vecSpot, CBasePlayer *pA, CBasePlayer *pB, Arena &arena )
	{
		const Vector vecHullMins = VEC_HULL_MIN;
		const Vector vecHullMaxs = VEC_HULL_MAX;
		CTraceFilterWorldOnly filter;
		trace_t tr;

		UTIL_TraceHull( vecSpot + Vector( 0, 0, 24 ), vecSpot - Vector( 0, 0, 128 ), vecHullMins, vecHullMaxs, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
		if ( tr.startsolid || tr.fraction == 1.0f )
			return -1.0f;
		const Vector vecFloor = tr.endpos;

		// Measure a step up, so small steps and slopes don't count as walls.
		const Vector vecStart = vecFloor + Vector( 0, 0, STEP_HEIGHT );
		UTIL_TraceHull( vecStart, vecStart, vecHullMins, vecHullMaxs, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
		if ( tr.startsolid )
			return -1.0f;

		static const Vector s_dirs[4] = { Vector( 1, 0, 0 ), Vector( -1, 0, 0 ), Vector( 0, 1, 0 ), Vector( 0, -1, 0 ) };
		float flExtent[4];
		for ( int i = 0; i < 4; ++i )
		{
			UTIL_TraceHull( vecStart, vecStart + s_dirs[i] * MAX_HALF_SIZE, vecHullMins, vecHullMaxs, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
			flExtent[i] = std::min( tr.fraction * MAX_HALF_SIZE + vecHullMaxs.x, MAX_HALF_SIZE );
		}

		UTIL_TraceHull( vecStart, vecStart + Vector( 0, 0, MAX_HEIGHT ), vecHullMins, vecHullMaxs, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
		const float flHeight = std::min( tr.endpos.z - vecFloor.z + vecHullMaxs.z, MAX_HEIGHT );
		if ( flHeight < MIN_HEIGHT )
			return -1.0f;

		arena.vecMins = Vector( vecFloor.x - flExtent[1], vecFloor.y - flExtent[3], vecFloor.z );
		arena.vecMaxs = Vector( vecFloor.x + flExtent[0], vecFloor.y + flExtent[2], vecFloor.z + flHeight );

		const Vector vecSize = arena.vecMaxs - arena.vecMins;
		if ( std::max( vecSize.x, vecSize.y ) < MIN_LENGTH || std::min( vecSize.x, vecSize.y ) < MIN_WIDTH )
			return -1.0f;

		// Rather not have to move anyone out of the way.
		float flScore = vecSize.x * vecSize.y;
		for ( int i = 1; i <= gpGlobals->maxClients; ++i )
		{
			CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
			if ( pPlayer && pPlayer != pA && pPlayer != pB && pPlayer->IsAlive() && IsInsideArena( pPlayer, arena ) )
			{
				flScore *= 0.25f;
				break;
			}
		}
		return flScore;
	}

	/// Picks the duelists' start spots: back to back on a line along the arena's long side, a random distance apart.
	bool PlaceDuelists( CBasePlayer *pA, CBasePlayer *pB, Arena &arena )
	{
		const Vector vecHullMins = VEC_HULL_MIN;
		const Vector vecHullMaxs = VEC_HULL_MAX;
		CTraceFilterSkipTwoEntities filter( pA, pB, COLLISION_GROUP_PLAYER_MOVEMENT );

		const Vector vecSize = arena.vecMaxs - arena.vecMins;
		const bool bAlongX = vecSize.x >= vecSize.y;
		const Vector vecAxis = bAlongX ? Vector( 1, 0, 0 ) : Vector( 0, 1, 0 );
		const Vector vecSide = bAlongX ? Vector( 0, 1, 0 ) : Vector( 1, 0, 0 );
		const float flLength = bAlongX ? vecSize.x : vecSize.y;
		const float flWidth = bAlongX ? vecSize.y : vecSize.x;
		const Vector vecCenter = ( arena.vecMins + arena.vecMaxs ) * 0.5f;

		const float flMaxDist = flLength - 2.0f * EDGE_MARGIN;
		const float flMinDist = std::min( MIN_DISTANCE, flMaxDist );
		const float flMaxSide = std::max( 0.0f, flWidth * 0.5f - EDGE_MARGIN );
		const float flYaw = bAlongX ? 0.0f : 90.0f;

		for ( int iTry = 0; iTry < PLACEMENT_TRIES; ++iTry )
		{
			const float flDist = RandomFloat( flMinDist, flMaxDist );
			const float flSlack = ( flMaxDist - flDist ) * 0.5f;
			const Vector vecMiddle = vecCenter + vecAxis * RandomFloat( -flSlack, flSlack ) + vecSide * RandomFloat( -flMaxSide, flMaxSide );

			bool bOk = true;
			for ( int i = 0; i < 2 && bOk; ++i )
			{
				const float flSign = ( i == 0 ) ? -1.0f : 1.0f;
				const Vector vecSpot = vecMiddle + vecAxis * ( flSign * flDist * 0.5f );

				// Drop onto the floor from just under the ceiling.
				trace_t tr;
				UTIL_TraceHull( Vector( vecSpot.x, vecSpot.y, arena.vecMaxs.z - vecHullMaxs.z - 1.0f ), Vector( vecSpot.x, vecSpot.y, arena.vecMins.z - 128.0f ),
				                vecHullMins, vecHullMaxs, MASK_PLAYERSOLID, &filter, &tr );
				if ( tr.startsolid || tr.fraction == 1.0f )
				{
					bOk = false;
					break;
				}

				arena.vecStart[i] = tr.endpos;
				arena.angStart[i] = QAngle( 0, ( i == 0 ) ? flYaw + 180.0f : flYaw, 0 );	// facing away from each other
			}

			if ( !bOk )
				continue;

			// No map wall between them: the arena can take in more than one room.
			trace_t tr;
			CTraceFilterWorldOnly worldFilter;
			const Vector vecEye( 0, 0, 64 );
			UTIL_TraceLine( arena.vecStart[0] + vecEye, arena.vecStart[1] + vecEye, MASK_SOLID_BRUSHONLY, &worldFilter, &tr );
			if ( tr.fraction == 1.0f )
				return true;
		}
		return false;
	}

	std::optional<Arena> FindArena( CBasePlayer *pA, CBasePlayer *pB )
	{
		std::vector<std::pair<float, Arena>> found;
		for ( const Vector &vecSpot : GetCandidateSpots( pA, pB ) )
		{
			Arena arena;
			const float flScore = MeasureSpot( vecSpot, pA, pB, arena );
			if ( flScore > 0.0f )
				found.emplace_back( flScore, arena );
		}

		std::sort( found.begin(), found.end(), []( const auto &a, const auto &b ) { return a.first > b.first; } );
		for ( auto &[flScore, arena] : found )
		{
			if ( PlaceDuelists( pA, pB, arena ) )
				return arena;
		}
		return std::nullopt;
	}

	void PrintTo( CBasePlayer *pPlayer, int iDest, const char *pszMessage, const char *pszParam = nullptr )
	{
		ClientPrint( pPlayer, iDest, pszMessage, pszParam );
	}
}

//-----------------------------------------------------------------------------
// honor_duel: runs one duel, and owns the arena's walls and beams.
//-----------------------------------------------------------------------------
class CHonorDuel : public CLogicalEntity
{
	DECLARE_CLASS( CHonorDuel, CLogicalEntity );
	DECLARE_DATADESC();

public:
	void Precache() override;
	void Spawn() override;
	void UpdateOnRemove() override;

	void Begin( CBasePlayer *pChallenger, CBasePlayer *pTarget, const Arena &arena );
	bool IsDuelist( const CBaseEntity *pEntity ) const;

private:
	enum class Stage
	{
		Countdown,
		Fight,
		Won,
	};

	struct Duelist
	{
		CHandle<CBasePlayer> hPlayer;
		Vector vecReturnPos;
		QAngle angReturn;
		std::string name;	///< Kept for the announcements, in case they leave.
	};

	void DuelThink();
	void BuildArena( const Arena &arena );
	bool IsAlive( int iDuelist ) const;
	/// Ends the fight if a duelist died or left. Returns true if it did.
	bool CheckForEnd();
	void TimeUp();
	void ReturnWinner();
	/// Shows the big countdown number (0 for GO) to both duelists.
	void SendCountdown( int iCount );

	std::array<Duelist, 2> m_duelists;
	Stage m_stage = Stage::Countdown;
	int m_iCount = COUNTDOWN;
	float m_flFightEnd = 0.0f;
	float m_flReturnTime = 0.0f;
	int m_iWinner = -1;
	std::vector<EHANDLE> m_parts;
};

LINK_ENTITY_TO_CLASS( honor_duel, CHonorDuel );

BEGIN_DATADESC( CHonorDuel )
	DEFINE_THINKFUNC( DuelThink ),
END_DATADESC()

namespace
{
	CHandle<CHonorDuel> g_hDuel;	///< The duel under way, if any.
}

void CHonorDuel::Precache()
{
	BaseClass::Precache();
	PrecacheModel( BEAM_SPRITE );
}

void CHonorDuel::Spawn()
{
	Precache();
	BaseClass::Spawn();
}

void CHonorDuel::UpdateOnRemove()
{
	for ( const EHANDLE &hPart : m_parts )
		UTIL_Remove( hPart.Get() );
	m_parts.clear();

	// Removed mid-countdown (round reset): don't leave them frozen.
	if ( m_stage == Stage::Countdown )
	{
		for ( const Duelist &duelist : m_duelists )
		{
			if ( CBasePlayer *pPlayer = duelist.hPlayer.Get() )
				pPlayer->RemoveFlag( FL_FROZEN );
		}
	}

	BaseClass::UpdateOnRemove();
}

void CHonorDuel::Begin( CBasePlayer *pChallenger, CBasePlayer *pTarget, const Arena &arena )
{
	CBasePlayer *pPlayers[2] = { pChallenger, pTarget };
	for ( int i = 0; i < 2; ++i )
	{
		Duelist &duelist = m_duelists[i];
		duelist.hPlayer = pPlayers[i];
		duelist.vecReturnPos = pPlayers[i]->GetAbsOrigin();
		duelist.angReturn = pPlayers[i]->EyeAngles();
		duelist.name = pPlayers[i]->GetPlayerName();
	}

	BuildArena( arena );

	for ( int i = 0; i < 2; ++i )
	{
		pPlayers[i]->Teleport( &arena.vecStart[i], &arena.angStart[i], &vec3_origin );
		pPlayers[i]->SnapEyeAngles( arena.angStart[i] );
		pPlayers[i]->AddFlag( FL_FROZEN );
	}

	UTIL_ClientPrintAll( HUD_PRINTTALK, "%s1 challenged %s2 to an honor duel!", m_duelists[0].name.c_str(), m_duelists[1].name.c_str() );
	SendCountdown( m_iCount );

	SetThink( &CHonorDuel::DuelThink );
	SetNextThink( gpGlobals->curtime + 1.0f );
}

void CHonorDuel::BuildArena( const Arena &arena )
{
	const Vector &mins = arena.vecMins;
	const Vector &maxs = arena.vecMaxs;
	const float t = WALL_THICKNESS;
	const float zBottom = mins.z - WALL_DEPTH;
	const float zTop = maxs.z + t;

	const std::pair<Vector, Vector> walls[] =
	{
		{ Vector( mins.x - t, mins.y - t, zBottom ), Vector( mins.x, maxs.y + t, zTop ) },
		{ Vector( maxs.x, mins.y - t, zBottom ), Vector( maxs.x + t, maxs.y + t, zTop ) },
		{ Vector( mins.x, mins.y - t, zBottom ), Vector( maxs.x, mins.y, zTop ) },
		{ Vector( mins.x, maxs.y, zBottom ), Vector( maxs.x, maxs.y + t, zTop ) },
		{ Vector( mins.x, mins.y, maxs.z ), Vector( maxs.x, maxs.y, zTop ) },	// ceiling
	};
	for ( const auto &[vecMins, vecMaxs] : walls )
		m_parts.push_back( CDuelWall::Create( vecMins, vecMaxs ) );

	// Outline it so people can see where it is.
	const Vector corners[4] = { Vector( mins.x, mins.y, 0 ), Vector( maxs.x, mins.y, 0 ), Vector( maxs.x, maxs.y, 0 ), Vector( mins.x, maxs.y, 0 ) };
	auto addBeam = [this]( const Vector &vecStart, const Vector &vecEnd )
	{
		CBeam *pBeam = CBeam::BeamCreate( BEAM_SPRITE, 2.0f );
		pBeam->PointsInit( vecStart, vecEnd );
		pBeam->SetColor( 255, 190, 40 );
		pBeam->SetBrightness( 200 );
		m_parts.push_back( pBeam );
	};
	for ( const float z : { mins.z + 8.0f, mins.z + 64.0f, maxs.z } )
	{
		for ( int i = 0; i < 4; ++i )
			addBeam( corners[i] + Vector( 0, 0, z ), corners[( i + 1 ) % 4] + Vector( 0, 0, z ) );
	}
	for ( const Vector &corner : corners )
		addBeam( corner + Vector( 0, 0, mins.z ), corner + Vector( 0, 0, maxs.z ) );

	// Move anyone else out of the way.
	for ( int i = 1; i <= gpGlobals->maxClients; ++i )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || !pPlayer->IsAlive() || IsDuelist( pPlayer ) || !IsInsideArena( pPlayer, arena ) )
			continue;

		if ( CBaseEntity *pSpawn = pPlayer->EntSelectSpawnPoint() )
			pPlayer->Teleport( &pSpawn->GetAbsOrigin(), &pSpawn->GetAbsAngles(), &vec3_origin );
	}
}

bool CHonorDuel::IsDuelist( const CBaseEntity *pEntity ) const
{
	return pEntity && ( m_duelists[0].hPlayer.Get() == pEntity || m_duelists[1].hPlayer.Get() == pEntity );
}

bool CHonorDuel::IsAlive( int iDuelist ) const
{
	CBasePlayer *pPlayer = m_duelists[iDuelist].hPlayer.Get();
	return pPlayer && pPlayer->IsConnected() && pPlayer->IsAlive();
}

void CHonorDuel::SendCountdown( int iCount )
{
	CRecipientFilter filter;
	for ( const Duelist &duelist : m_duelists )
	{
		if ( CBasePlayer *pPlayer = duelist.hPlayer.Get() )
			filter.AddRecipient( pPlayer );
	}
	filter.MakeReliable();

	UserMessageBegin( filter, "DuelCountdown" );
		WRITE_BYTE( iCount );
	MessageEnd();
}

void CHonorDuel::DuelThink()
{
	if ( CheckForEnd() )
		return;

	switch ( m_stage )
	{
	case Stage::Countdown:
		if ( --m_iCount > 0 )
		{
			SendCountdown( m_iCount );
			SetNextThink( gpGlobals->curtime + 1.0f );
		}
		else
		{
			SendCountdown( 0 );
			for ( const Duelist &duelist : m_duelists )
				duelist.hPlayer->RemoveFlag( FL_FROZEN );
			m_stage = Stage::Fight;
			m_flFightEnd = gpGlobals->curtime + FIGHT_TIME;
			SetNextThink( gpGlobals->curtime + 0.1f );
		}
		break;

	case Stage::Fight:
		if ( gpGlobals->curtime >= m_flFightEnd )
		{
			TimeUp();
			return;
		}
		SetNextThink( gpGlobals->curtime + 0.1f );
		break;

	case Stage::Won:
		if ( gpGlobals->curtime >= m_flReturnTime )
		{
			ReturnWinner();
			UTIL_Remove( this );
			return;
		}
		SetNextThink( gpGlobals->curtime + 0.1f );
		break;
	}
}

bool CHonorDuel::CheckForEnd()
{
	if ( m_stage == Stage::Won )
	{
		// The winner died before getting back (a grenade from the loser, say): nothing to return.
		if ( !IsAlive( m_iWinner ) )
		{
			UTIL_Remove( this );
			return true;
		}
		return false;
	}

	const bool bAlive[2] = { IsAlive( 0 ), IsAlive( 1 ) };
	if ( bAlive[0] && bAlive[1] )
		return false;

	if ( !bAlive[0] && !bAlive[1] )
	{
		UTIL_ClientPrintAll( HUD_PRINTTALK, "%s1 and %s2 both died in their honor duel.", m_duelists[0].name.c_str(), m_duelists[1].name.c_str() );
		UTIL_Remove( this );
		return true;
	}

	m_iWinner = bAlive[0] ? 0 : 1;
	const int iLoser = 1 - m_iWinner;
	UTIL_ClientPrintAll( HUD_PRINTTALK, "%s1 won the honor duel against %s2.", m_duelists[m_iWinner].name.c_str(), m_duelists[iLoser].name.c_str() );

	if ( m_stage == Stage::Countdown )
		m_duelists[m_iWinner].hPlayer->RemoveFlag( FL_FROZEN );

	m_stage = Stage::Won;
	m_flReturnTime = gpGlobals->curtime + RETURN_DELAY;
	SetNextThink( gpGlobals->curtime + 0.1f );
	return true;
}

void CHonorDuel::TimeUp()
{
	UTIL_ClientPrintAll( HUD_PRINTTALK, "%s1 and %s2 ran out of time in their honor duel. Both die.", m_duelists[0].name.c_str(), m_duelists[1].name.c_str() );

	for ( int i = 0; i < 2; ++i )
	{
		if ( !IsAlive( i ) )
			continue;

		CTakeDamageInfo info( GetWorldEntity(), GetWorldEntity(), 10000.0f, DMG_GENERIC );
		m_duelists[i].hPlayer->TakeDamage( info );
	}

	UTIL_Remove( this );
}

void CHonorDuel::ReturnWinner()
{
	const Duelist &winner = m_duelists[m_iWinner];
	CBasePlayer *pPlayer = winner.hPlayer.Get();

	auto isFree = [pPlayer]( const Vector &vecSpot )
	{
		trace_t tr;
		UTIL_TraceHull( vecSpot, vecSpot, VEC_HULL_MIN, VEC_HULL_MAX, MASK_PLAYERSOLID, pPlayer, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
		return !tr.startsolid;
	};

	// If someone's standing there now, use the nearest free spot around it.
	Vector vecPos = winner.vecReturnPos;
	for ( int iTry = 0; iTry < 16 && !isFree( vecPos ); ++iTry )
	{
		const float flRadius = ( iTry < 8 ) ? 48.0f : 96.0f;
		const float flAngle = DEG2RAD( 45.0f * ( iTry % 8 ) );
		vecPos = winner.vecReturnPos + Vector( cosf( flAngle ), sinf( flAngle ), 0 ) * flRadius;
	}
	if ( !isFree( vecPos ) )
		vecPos = winner.vecReturnPos;

	pPlayer->Teleport( &vecPos, &winner.angReturn, &vec3_origin );
	pPlayer->SnapEyeAngles( winner.angReturn );
	pPlayer->SetHealth( pPlayer->GetMaxHealth() );
}

//-----------------------------------------------------------------------------
// The player menu
//-----------------------------------------------------------------------------
namespace
{
	struct DuelMenu
	{
		bool bOpen = false;
		int iPage = 0;
		std::vector<int> userIds;
	};

	std::array<DuelMenu, MAX_PLAYERS + 1> g_menus;	///< By player entindex.

	/// Sends the HUD menu (hud_menu), in pieces small enough for a user message.
	void SendMenu( CBasePlayer *pPlayer, int iValidSlots, const std::string &text )
	{
		constexpr size_t CHUNK = 175;

		CSingleUserRecipientFilter filter( pPlayer );
		filter.MakeReliable();

		for ( size_t pos = 0; pos < text.size(); pos += CHUNK )
		{
			UserMessageBegin( filter, "ShowMenu" );
				WRITE_WORD( iValidSlots );
				WRITE_CHAR( -1 );	// stays up until picked
				WRITE_BYTE( pos + CHUNK < text.size() ? 1 : 0 );
				WRITE_STRING( text.substr( pos, CHUNK ).c_str() );
			MessageEnd();
		}
	}

	void ShowMenuPage( CBasePlayer *pPlayer, const DuelMenu &menu )
	{
		std::string text = "Honor duel: pick your opponent\n\n";
		int iValidSlots = 1 << ( SLOT_CANCEL - 1 );

		const int iFirst = menu.iPage * NAMES_PER_PAGE;
		const int iEnd = std::min<int>( iFirst + NAMES_PER_PAGE, menu.userIds.size() );
		for ( int i = iFirst; i < iEnd; ++i )
		{
			const int iSlot = i - iFirst + 1;
			CBasePlayer *pTarget = UTIL_PlayerByUserId( menu.userIds[i] );
			text += "->" + std::to_string( iSlot ) + ". " + ( pTarget ? pTarget->GetPlayerName() : "(left)" ) + "\n";
			iValidSlots |= 1 << ( iSlot - 1 );
		}

		text += "\n";
		if ( menu.iPage > 0 )
		{
			text += "->8. Previous\n";
			iValidSlots |= 1 << ( SLOT_PREVIOUS - 1 );
		}
		if ( iEnd < (int)menu.userIds.size() )
		{
			text += "->9. More\n";
			iValidSlots |= 1 << ( SLOT_NEXT - 1 );
		}
		text += "->0. Cancel";

		SendMenu( pPlayer, iValidSlots, text );
	}

	/// Starts a duel if everything still allows it, using up the challenger's item.
	void TryStartDuel( CBasePlayer *pChallenger, CBasePlayer *pTarget )
	{
		CBaseCombatWeapon *pItem = pChallenger->Weapon_OwnsThisType( "weapon_duel" );
		if ( !pItem || !IsFreeToDuel( pChallenger ) )
			return;

		if ( g_hDuel )
		{
			PrintTo( pChallenger, HUD_PRINTCENTER, "An honor duel is already under way." );
			return;
		}

		if ( !IsFreeToDuel( pTarget ) )
		{
			PrintTo( pChallenger, HUD_PRINTCENTER, "%s1 can't duel right now.", pTarget ? pTarget->GetPlayerName() : "They" );
			return;
		}

		const std::optional<Arena> arena = FindArena( pChallenger, pTarget );
		if ( !arena )
		{
			PrintTo( pChallenger, HUD_PRINTCENTER, "There's no room for an honor duel on this map." );
			return;
		}

		if ( pChallenger->GetActiveWeapon() == pItem )
			pChallenger->SwitchToNextBestWeapon( pItem );
		pChallenger->Weapon_Detach( pItem );
		UTIL_Remove( pItem );

		auto *pDuel = static_cast<CHonorDuel *>( CreateEntityByName( "honor_duel" ) );
		DispatchSpawn( pDuel );
		g_hDuel = pDuel;
		pDuel->Begin( pChallenger, pTarget, *arena );
	}
}

void HonorDuel_OpenMenu( CBasePlayer *pChallenger )
{
	if ( !IsFreeToDuel( pChallenger ) )
		return;

	if ( g_hDuel )
	{
		PrintTo( pChallenger, HUD_PRINTCENTER, "An honor duel is already under way." );
		return;
	}

	DuelMenu &menu = g_menus[pChallenger->entindex()];
	menu = DuelMenu();
	for ( int i = 1; i <= gpGlobals->maxClients; ++i )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( pPlayer != pChallenger && IsFreeToDuel( pPlayer ) )
			menu.userIds.push_back( pPlayer->GetUserID() );
	}

	if ( menu.userIds.empty() )
	{
		PrintTo( pChallenger, HUD_PRINTCENTER, "There's nobody to challenge." );
		return;
	}

	menu.bOpen = true;
	ShowMenuPage( pChallenger, menu );
}

bool HonorDuel_MenuSelect( CBasePlayer *pPlayer, int iSlot )
{
	DuelMenu &menu = g_menus[pPlayer->entindex()];
	if ( !menu.bOpen )
		return false;

	if ( iSlot == SLOT_PREVIOUS || iSlot == SLOT_NEXT )
	{
		const int iLastPage = ( (int)menu.userIds.size() - 1 ) / NAMES_PER_PAGE;
		menu.iPage = std::clamp( menu.iPage + ( iSlot == SLOT_NEXT ? 1 : -1 ), 0, iLastPage );
		ShowMenuPage( pPlayer, menu );
		return true;
	}

	menu.bOpen = false;
	const int iIndex = menu.iPage * NAMES_PER_PAGE + iSlot - 1;
	if ( iSlot < 1 || iSlot > NAMES_PER_PAGE || iIndex >= (int)menu.userIds.size() )
		return true;	// cancelled

	TryStartDuel( pPlayer, UTIL_PlayerByUserId( menu.userIds[iIndex] ) );
	return true;
}

std::optional<bool> HonorDuel_CanTakeDamage( CBasePlayer *pVictim, CBaseEntity *pAttacker )
{
	const CHonorDuel *pDuel = g_hDuel.Get();
	if ( !pDuel || !pAttacker )
		return std::nullopt;

	const bool bVictimDueling = pDuel->IsDuelist( pVictim );
	const bool bAttackerDueling = pDuel->IsDuelist( pAttacker );

	if ( bVictimDueling )
	{
		if ( bAttackerDueling )
			return true;	// each other (or themselves), even on the same team
		if ( pAttacker->MyCombatCharacterPointer() )
			return false;	// anyone else, including NPCs and bots
		return std::nullopt;	// the map (falls, trigger_hurt)
	}

	if ( bAttackerDueling )
		return false;
	return std::nullopt;
}
