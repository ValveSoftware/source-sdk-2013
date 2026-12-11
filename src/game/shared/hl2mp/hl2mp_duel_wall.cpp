/**
 * @file hl2mp_duel_wall.cpp
 * @brief An invisible solid box (duel_wall) that walls off an honor duel arena.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_duel_wall.h"

#ifndef CLIENT_DLL
	#include "physics_shared.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

IMPLEMENT_NETWORKCLASS_ALIASED( DuelWall, DT_DuelWall )

BEGIN_NETWORK_TABLE( CDuelWall, DT_DuelWall )
END_NETWORK_TABLE()

LINK_ENTITY_TO_CLASS( duel_wall, CDuelWall );

#ifndef CLIENT_DLL
CDuelWall *CDuelWall::Create( const Vector &vecMins, const Vector &vecMaxs )
{
	const Vector vecCenter = ( vecMins + vecMaxs ) * 0.5f;

	auto *pWall = static_cast<CDuelWall *>( CBaseEntity::Create( "duel_wall", vecCenter, vec3_angle ) );
	pWall->SetMoveType( MOVETYPE_NONE );
	pWall->SetSolid( SOLID_BBOX );
	pWall->SetSize( vecMins - vecCenter, vecMaxs - vecCenter );

	// So thrown grenades and props bounce off it too.
	if ( IPhysicsObject *pPhysics = PhysModelCreateBox( pWall, vecMins - vecCenter, vecMaxs - vecCenter, vecCenter, true ) )
		pWall->VPhysicsSetObject( pPhysics );

	return pWall;
}

int CDuelWall::UpdateTransmitState()
{
	// It has no model, so it would never be in anyone's view; everyone needs it to collide with.
	return SetTransmitState( FL_EDICT_ALWAYS );
}
#endif
