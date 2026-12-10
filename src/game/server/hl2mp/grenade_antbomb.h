/**
 * @file grenade_antbomb.h
 * @brief Impact grenade that bursts into a swarm of antlions where it lands.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef GRENADE_ANTBOMB_H
#define GRENADE_ANTBOMB_H
#ifdef _WIN32
#pragma once
#endif

#include "basegrenade_shared.h"

class CAntbombGrenade : public CBaseGrenade
{
	DECLARE_CLASS( CAntbombGrenade, CBaseGrenade );
	DECLARE_DATADESC();

public:
	void Spawn() override;
	void Precache() override;
	bool CreateVPhysics() override;
	void Detonate() override;

	void VPhysicsUpdate( IPhysicsObject *pPhysics ) override;
	void VPhysicsCollision( int index, gamevcollisionevent_t *pEvent ) override;
	int OnTakeDamage( const CTakeDamageInfo &inputInfo ) override;
	void OnPhysGunPickup( CBasePlayer *pPhysGunUser, PhysGunPickup_t reason ) override;

	void SetTimer( float flDetonateDelay );
	void SetVelocity( const Vector &vecVelocity, const AngularImpulse &angVelocity );

private:
	void DelayThink();

	/// Flags the grenade to go off on its next think. Detonation is deferred
	/// because entities can't be safely created inside physics callbacks.
	void TriggerImpact();

	bool m_bImpacted = false;
	bool m_bInSolid = false;
};

/// Creates a live antbomb. It detonates on impact.
CBaseGrenade *AntBombgrenade_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                     const AngularImpulse &angVelocity, CBaseEntity *pOwner );

#endif // GRENADE_ANTBOMB_H
