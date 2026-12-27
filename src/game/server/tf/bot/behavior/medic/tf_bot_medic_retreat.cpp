//========= Copyright Valve Corporation, All rights reserved. ============//
// tf_bot_retreat.cpp
// Retreat towards our spawn to find another patient
// Michael Booth, May 2009

#include "cbase.h"
#include "tf_player.h"
#include "tf_gamerules.h"
#include "tf_weapon_medigun.h"
#include "bot/tf_bot.h"
#include "bot/behavior/medic/tf_bot_medic_retreat.h"

#include "nav_mesh.h"

extern ConVar tf_bot_path_lookahead_range;
extern ConVar tf_bot_medic_max_heal_range;


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot >	CTFBotMedicRetreat::OnStart( CTFBot *me, Action< CTFBot > *priorAction )
{
	m_goalArea = me->GetSpawnArea();

	if ( m_goalArea == NULL )
	{
		return Done( "No home area!" );
	}

	m_path.SetMinLookAheadDistance( tf_bot_path_lookahead_range.GetFloat() );

	UpdateRetreatPath( me, true );

	return Continue();
}


//---------------------------------------------------------------------------------------------
// Find places teammates can pass through as they leave a forward spawn.
class CCollectMedicSpawnExitAreas : public ISearchSurroundingAreasFunctor
{
public:
	virtual bool operator()( CNavArea *area, CNavArea *priorArea, float travelDistanceSoFar )
	{
		m_areas.AddToTail( area );
		return true;
	}

	virtual bool ShouldSearch( CNavArea *adjArea, CNavArea *currentArea, float travelDistanceSoFar )
	{
		// A spawn door can be blocked until a teammate walks up to it.
		return travelDistanceSoFar == 0.0f || !adjArea->IsBlocked( TEAM_ANY );
	}

	CUtlVector< CNavArea * > m_areas;
};


//---------------------------------------------------------------------------------------------
CTFNavArea *CTFBotMedicRetreat::GetRetreatArea( CTFBot *me ) const
{
	// A capture can move our team's spawn while we're waiting for a patient.
	const int spawnRoomFlag = ( me->GetTeamNumber() == TF_TEAM_RED ) ? TF_NAV_SPAWN_ROOM_RED : TF_NAV_SPAWN_ROOM_BLUE;
	if ( m_goalArea->HasAttributeTF( spawnRoomFlag ) )
		return m_goalArea;

	CTFNavArea *homeArea = me->GetSpawnArea();
	if ( homeArea && homeArea->HasAttributeTF( spawnRoomFlag ) )
		return homeArea;

	// Keep the existing destination on maps without marked spawn exits.
	const CUtlVector< CTFNavArea * > *exits = TheTFNavMesh()->GetSpawnRoomExitAreas( me->GetTeamNumber() );
	if ( !exits )
		return m_goalArea;

	CTFNavArea *closest = m_goalArea;
	float closestRangeSq = FLT_MAX;
	FOR_EACH_VEC( *exits, i )
	{
		CTFNavArea *area = (*exits)[i];
		float rangeSq = me->GetRangeSquaredTo( area->GetCenter() );
		if ( rangeSq < closestRangeSq && me->GetLocomotionInterface()->IsAreaTraversable( area ) )
		{
			closestRangeSq = rangeSq;
			closest = area;
		}
	}

	return closest;
}


//---------------------------------------------------------------------------------------------
void CTFBotMedicRetreat::UpdateRetreatPath( CTFBot *me, bool forceRepath )
{
	CTFNavArea *goalArea = GetRetreatArea( me );
	if ( !forceRepath && goalArea == m_goalArea )
		return;

	CNavArea *start = me->GetLastKnownArea();
	if ( !start )
	{
		m_path.Invalidate();
		return;
	}

	m_goalArea = goalArea;
	CTFBotPathCost cost( me, FASTEST_ROUTE );
	if ( m_goalArea == me->GetSpawnArea() )
	{
		m_path.Compute( me, m_goalArea->GetCenter(), cost );
		return;
	}

	// Some forward spawns have a one-way drop. Look for a place we can
	// reach along the route our teammates will take out of spawn.
	CCollectMedicSpawnExitAreas nearby;
	SearchSurroundingAreas( m_goalArea, nearby, MAX( 1.0f, tf_bot_medic_max_heal_range.GetFloat() ) );

	m_path.Invalidate();
	CNavArea *end = NULL;
	if ( !NavAreaBuildPath( start, m_goalArea, &m_goalArea->GetCenter(), cost, &end, 0.0f, me->GetTeamNumber() ) )
	{
		// The failed search has visited every reachable area.
		FOR_EACH_VEC( nearby.m_areas, i )
		{
			if ( nearby.m_areas[i]->IsClosed() )
			{
				end = nearby.m_areas[i];
				break;
			}
		}
	}

	if ( end )
	{
		m_path.AssemblePrecomputedPath( me, end->GetCenter(), end );
	}
}


//---------------------------------------------------------------------------------------------
class CUsefulHealTargetFilter : public INextBotEntityFilter
{
public:
	CUsefulHealTargetFilter( int team )
	{
		m_team = team;
	}

	virtual bool IsAllowed( CBaseEntity *entity ) const
	{
		if ( entity && entity->IsPlayer() && entity->GetTeamNumber() == m_team )
		{
			return !ToTFPlayer( entity )->IsPlayerClass( TF_CLASS_MEDIC ) && !ToTFPlayer( entity )->IsPlayerClass( TF_CLASS_SNIPER );
		}
		return false;
	}

	int m_team;
};


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot >	CTFBotMedicRetreat::Update( CTFBot *me, float interval )
{
	// equip the syringegun and defend ourselves!
	CTFWeaponBase *myWeapon = me->m_Shared.GetActiveTFWeapon();
	if ( myWeapon )
	{
		if ( myWeapon->GetWeaponID() != TF_WEAPON_SYRINGEGUN_MEDIC )
		{
			CBaseCombatWeapon *syringeGun = me->Weapon_GetSlot( TF_WPN_TYPE_PRIMARY );

			if ( syringeGun )
			{
				me->Weapon_Switch( syringeGun );
			}
		}
	}

	m_path.Update( me );

	// look around to try to spot a friend to heal
	if ( m_lookAroundTimer.IsElapsed() )
	{
		m_lookAroundTimer.Start( RandomFloat( 0.33f, 1.0f ) );

		UpdateRetreatPath( me, false );

		QAngle angle;
		angle.x = 0.0f;
		angle.y = RandomFloat( -180.0f, 180.0f );
		angle.z = 0.0f;

		Vector forward;
		AngleVectors( angle, &forward );

		me->GetBodyInterface()->AimHeadTowards( me->EyePosition() + forward, IBody::IMPORTANT, 0.1f, NULL, "Looking for someone to heal" );
	}

	// if we see a friend, heal them
	CUsefulHealTargetFilter filter( me->GetTeamNumber() );
	const CKnownEntity *known = me->GetVisionInterface()->GetClosestKnown( filter );
	if ( known )
	{
		return Done( "I know of a teammate" );
	}

	return Continue();
}


//---------------------------------------------------------------------------------------------
ActionResult< CTFBot >	CTFBotMedicRetreat::OnResume( CTFBot *me, Action< CTFBot > *interruptingAction )
{
	UpdateRetreatPath( me, true );

	return Continue();
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotMedicRetreat::OnStuck( CTFBot *me )
{
	UpdateRetreatPath( me, true );

	return TryContinue();
}


//---------------------------------------------------------------------------------------------
EventDesiredResult< CTFBot > CTFBotMedicRetreat::OnMoveToFailure( CTFBot *me, const Path *path, MoveToFailureType reason )
{
	UpdateRetreatPath( me, true );

	return TryContinue();
}


//---------------------------------------------------------------------------------------------
QueryResultType CTFBotMedicRetreat::ShouldAttack( const INextBot *me, const CKnownEntity *them ) const
{
	// defend ourselves!
	return ANSWER_YES;
}
