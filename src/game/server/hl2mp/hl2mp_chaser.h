/**
 * @file hl2mp_chaser.h
 * @brief The chaser grenade (npc_chaser_grenade) and the NextBot it lets loose (npc_chaser),
 * shown to players as the "Curse of the Djinn".
 *
 * The chaser runs after the nearest living player, whoever they are, and kills anyone
 * it touches. It has 500 health.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_CHASER_H
#define HL2MP_CHASER_H
#ifdef _WIN32
#pragma once
#endif

#include "basegrenade_shared.h"
#include "NextBot.h"
#include "NextBotBehavior.h"
#include "NextBotGroundLocomotion.h"

class CSprite;

class CChaser : public NextBotCombatCharacter
{
public:
	DECLARE_CLASS( CChaser, NextBotCombatCharacter );

	CChaser();
	~CChaser() override;

	void Precache() override;
	void Spawn() override;
	void Update() override;
	void Event_Killed( const CTakeDamageInfo &info ) override;
	void UpdateOnRemove() override;

	DECLARE_INTENTION_INTERFACE( CChaser )
	NextBotGroundLocomotion *GetLocomotionInterface() const override { return m_pLocomotor; }

	/// Kills are credited to whoever threw the grenade.
	void SetThrower( CBaseEntity *pThrower ) { m_hThrower = pThrower; }

	/// Says a voice line on locking onto someone new, unless still saying the last one.
	void OnNewTarget();

private:
	void KillTouchingPlayers();
	void UpdateAnimation();

	NextBotGroundLocomotion *m_pLocomotor;
	EHANDLE m_hThrower;
	CHandle<CSprite> m_hSprite;	///< The picture players see; the model itself is invisible.
	float m_flVoiceDoneTime = 0.0f;
	float m_flLightningTime = 0.0f;	///< When the spawn's lightning plays (after the announcement); 0 once played.
	Activity m_currentActivity = ACT_INVALID;
};

/// Frag-style grenade with a short fuse. When it goes off, a chaser appears where it is.
class CChaserGrenade : public CBaseGrenade
{
	DECLARE_CLASS( CChaserGrenade, CBaseGrenade );
	DECLARE_DATADESC();

public:
	void Spawn() override;
	void Precache() override;
	bool CreateVPhysics() override;
	void Detonate() override;

	void SetTimer( float flDetonateDelay );
	void SetVelocity( const Vector &vecVelocity, const AngularImpulse &angVelocity );

private:
	void DelayThink();
	Vector FindSpawnSpot( const Vector &vecHullMins, const Vector &vecHullMaxs ) const;
};

CBaseGrenade *ChaserGrenade_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                    const AngularImpulse &angVelocity, CBaseEntity *pOwner );

#endif // HL2MP_CHASER_H
