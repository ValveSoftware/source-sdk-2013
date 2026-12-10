/**
 * @file item_luckybox.cpp
 * @brief Lucky boxes: crates that appear at random player spawn points and give
 * whoever touches them a random item from scripts/luckybox_items.txt.
 *
 * The server keeps sv_luckybox_count boxes on the map. A box that's picked up
 * comes back at a different spawn point 30 seconds later.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "filesystem.h"
#include "ammodef.h"
#include "weapon_parse.h"

#include <algorithm>
#include <string>
#include <vector>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar sv_luckybox_count( "sv_luckybox_count", "3", FCVAR_NOTIFY, "How many lucky boxes are on the map at once.", true, 0, false, 0 );

namespace
{
	constexpr const char *BOX_MODEL = "models/items/item_item_crate.mdl";
	constexpr const char *ITEMS_FILE = "scripts/luckybox_items.txt";

	/// Seconds before a picked-up box comes back somewhere else.
	constexpr float RESPAWN_TIME = 30.0f;

	/// A spawn point this close to a box already has one.
	constexpr float SPAWN_POINT_TAKEN_DISTANCE = 64.0f;

	/// How far the pickup area reaches past the crate's own box.
	constexpr float PICKUP_BLOAT = 24.0f;

	const char *const SPAWN_POINT_CLASSES[] = { "info_player_deathmatch", "info_player_combine", "info_player_rebel" };
}

class CLuckyBox : public CBaseAnimating
{
	DECLARE_CLASS( CLuckyBox, CBaseAnimating );
	DECLARE_DATADESC();

public:
	void Spawn() override;
	void Precache() override;

private:
	void BoxTouch( CBaseEntity *pOther );
};

LINK_ENTITY_TO_CLASS( item_luckybox, CLuckyBox );
PRECACHE_REGISTER( item_luckybox );

BEGIN_DATADESC( CLuckyBox )
	DEFINE_ENTITYFUNC( BoxTouch ),
END_DATADESC()

namespace
{
	/// Keeps the right number of boxes on the map and hands out the items.
	class CLuckyBoxSystem : public CAutoGameSystemPerFrame
	{
	public:
		CLuckyBoxSystem() : CAutoGameSystemPerFrame( "CLuckyBoxSystem" ) {}

		void LevelInitPostEntity() override;
		void LevelShutdownPostEntity() override;
		void FrameUpdatePostEntityThink() override;

		/// Gives pPlayer a random item. Returns false if there was nothing to give.
		bool GiveRandomItem( CBasePlayer *pPlayer ) const;

		void OnBoxPickedUp();

	private:
		void LoadItems();
		bool SpawnBox();

		std::vector<std::string> m_Items;
		std::vector<EHANDLE> m_Boxes;
		std::vector<float> m_RespawnTimes;
	};

	CLuckyBoxSystem g_LuckyBoxSystem;

	void CLuckyBoxSystem::LevelInitPostEntity()
	{
		LoadItems();
		m_Boxes.clear();
		m_RespawnTimes.clear();
	}

	void CLuckyBoxSystem::LevelShutdownPostEntity()
	{
		m_Boxes.clear();
		m_RespawnTimes.clear();
	}

	// Reads the item list. Classnames that don't exist in this build are skipped.
	void CLuckyBoxSystem::LoadItems()
	{
		m_Items.clear();

		KeyValues *pKV = new KeyValues( "LuckyBox" );
		if ( !pKV->LoadFromFile( filesystem, ITEMS_FILE, "GAME" ) )
		{
			Warning( "Lucky box: couldn't load %s\n", ITEMS_FILE );
			pKV->deleteThis();
			return;
		}

		for ( KeyValues *pItem = pKV->GetFirstValue(); pItem; pItem = pItem->GetNextValue() )
		{
			const char *pszClass = pItem->GetString();
			if ( CanCreateEntityClass( pszClass ) )
				m_Items.emplace_back( pszClass );
			else
				DevMsg( "Lucky box: skipping %s, no such entity in this build\n", pszClass );
		}
		pKV->deleteThis();
	}

	void CLuckyBoxSystem::FrameUpdatePostEntityThink()
	{
		m_Boxes.erase( std::remove_if( m_Boxes.begin(), m_Boxes.end(),
			[]( const EHANDLE &hBox ) { return !hBox || hBox->IsMarkedForDeletion(); } ), m_Boxes.end() );

		// Boxes that were picked up come back after their timer.
		for ( auto it = m_RespawnTimes.begin(); it != m_RespawnTimes.end(); )
		{
			if ( gpGlobals->curtime >= *it && SpawnBox() )
				it = m_RespawnTimes.erase( it );
			else
				++it;
		}

		// Any other shortfall (map start, a raised count, a map cleanup) is filled right away.
		const size_t nWanted = sv_luckybox_count.GetInt();
		while ( m_Boxes.size() + m_RespawnTimes.size() < nWanted )
		{
			if ( !SpawnBox() )
				break;
		}

		// A lowered count takes boxes away, waiting ones first.
		while ( m_Boxes.size() + m_RespawnTimes.size() > nWanted )
		{
			if ( !m_RespawnTimes.empty() )
			{
				m_RespawnTimes.pop_back();
			}
			else
			{
				UTIL_Remove( m_Boxes.back() );
				m_Boxes.pop_back();
			}
		}
	}

	// Puts a box at a random spawn point that doesn't already have one.
	bool CLuckyBoxSystem::SpawnBox()
	{
		std::vector<CBaseEntity *> freePoints;
		for ( const char *pszClass : SPAWN_POINT_CLASSES )
		{
			for ( CBaseEntity *pPoint = gEntList.FindEntityByClassname( nullptr, pszClass ); pPoint; pPoint = gEntList.FindEntityByClassname( pPoint, pszClass ) )
			{
				const bool bTaken = std::any_of( m_Boxes.begin(), m_Boxes.end(), [pPoint]( const EHANDLE &hBox )
				{
					return hBox && ( hBox->GetAbsOrigin() - pPoint->GetAbsOrigin() ).Length2D() < SPAWN_POINT_TAKEN_DISTANCE;
				} );
				if ( !bTaken )
					freePoints.push_back( pPoint );
			}
		}
		if ( freePoints.empty() )
			return false;

		CBaseEntity *pPoint = freePoints[RandomInt( 0, freePoints.size() - 1 )];

		// Sit on the floor under the spawn point.
		trace_t tr;
		UTIL_TraceLine( pPoint->GetAbsOrigin(), pPoint->GetAbsOrigin() - Vector( 0, 0, 256 ), MASK_SOLID_BRUSHONLY, nullptr, COLLISION_GROUP_NONE, &tr );

		CBaseEntity *pBox = CBaseEntity::Create( "item_luckybox", tr.endpos, QAngle( 0, pPoint->GetAbsAngles()[YAW], 0 ) );
		if ( !pBox )
			return false;

		m_Boxes.emplace_back( pBox );
		return true;
	}

	void CLuckyBoxSystem::OnBoxPickedUp()
	{
		m_RespawnTimes.push_back( gpGlobals->curtime + RESPAWN_TIME );
	}

	// Picks an item the player doesn't have yet. If they have all of them, gives
	// ammo for one that uses ammo instead.
	bool CLuckyBoxSystem::GiveRandomItem( CBasePlayer *pPlayer ) const
	{
		std::vector<const char *> notOwned;
		std::vector<const char *> refillable;
		for ( const std::string &item : m_Items )
		{
			if ( !pPlayer->Weapon_OwnsThisType( item.c_str() ) )
			{
				notOwned.push_back( item.c_str() );
				continue;
			}

			const FileWeaponInfo_t *pInfo = GetFileWeaponInfoFromHandle( LookupWeaponInfoSlot( item.c_str() ) );
			if ( pInfo && pInfo->iDefaultClip1 > 0 && GetAmmoDef()->Index( pInfo->szAmmo1 ) >= 0 )
				refillable.push_back( item.c_str() );
		}

		if ( !notOwned.empty() )
			return pPlayer->GiveNamedItem( notOwned[RandomInt( 0, notOwned.size() - 1 )] ) != nullptr;

		if ( refillable.empty() )
			return false;

		const FileWeaponInfo_t *pInfo = GetFileWeaponInfoFromHandle( LookupWeaponInfoSlot( refillable[RandomInt( 0, refillable.size() - 1 )] ) );
		return pPlayer->GiveAmmo( pInfo->iDefaultClip1, pInfo->szAmmo1 ) > 0;
	}
}

void CLuckyBox::Precache()
{
	PrecacheModel( BOX_MODEL );
}

void CLuckyBox::Spawn()
{
	Precache();
	SetModel( BOX_MODEL );
	SetMoveType( MOVETYPE_NONE );
	SetSolid( SOLID_BBOX );
	AddSolidFlags( FSOLID_NOT_SOLID | FSOLID_TRIGGER );
	CollisionProp()->UseTriggerBounds( true, PICKUP_BLOAT );
	SetTouch( &CLuckyBox::BoxTouch );
}

void CLuckyBox::BoxTouch( CBaseEntity *pOther )
{
	CBasePlayer *pPlayer = ToBasePlayer( pOther );
	if ( !pPlayer || !pPlayer->IsAlive() || IsMarkedForDeletion() )
		return;

	if ( !g_LuckyBoxSystem.GiveRandomItem( pPlayer ) )
		return;

	g_LuckyBoxSystem.OnBoxPickedUp();
	SetTouch( nullptr );
	UTIL_Remove( this );
}
