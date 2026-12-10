/**
 * @file grenade_flash.h
 * @brief Grenades that affect every player who sees them go off: the flashbang, the flash mob,
 * and the psychosis grenade.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef GRENADE_FLASH_H
#define GRENADE_FLASH_H
#ifdef _WIN32
#pragma once
#endif

#include "basegrenade_shared.h"

/// Timed-fuse grenade with the frag's physics. On detonation it calls AffectPlayer()
/// for every living player that can see it (clear line of sight, grenade in front of them).
class CBaseFlashGrenade : public CBaseGrenade
{
	DECLARE_CLASS( CBaseFlashGrenade, CBaseGrenade );
	DECLARE_DATADESC();

public:
	void Spawn() override;
	void Precache() override;
	bool CreateVPhysics() override;
	void Detonate() override;
	void VPhysicsUpdate( IPhysicsObject *pPhysics ) override;
	int OnTakeDamage( const CTakeDamageInfo &inputInfo ) override;
	void OnPhysGunPickup( CBasePlayer *pPhysGunUser, PhysGunPickup_t reason ) override;

	void SetTimer( float flDetonateDelay );
	void SetVelocity( const Vector &vecVelocity, const AngularImpulse &angVelocity );

protected:
	/// Called for each player who sees the detonation.
	/// flStrength is 0..1: 1 when close and looking straight at it, lower farther away or off to the side.
	virtual void AffectPlayer( CBasePlayer *pPlayer, float flStrength ) = 0;

	virtual const char *GetDetonateSound() const = 0;

private:
	void DelayThink();

	/// Returns false if the player can't see the grenade at vecOrigin.
	bool GetFlashStrength( CBasePlayer *pPlayer, const Vector &vecOrigin, float &flStrength ) const;

	float m_flNextBlipTime = 0.0f;
	bool m_bInSolid = false;
};

/// Whites out the screen of anyone who sees it, CS-style.
class CFlashbangGrenade : public CBaseFlashGrenade
{
	DECLARE_CLASS( CFlashbangGrenade, CBaseFlashGrenade );

public:
	void Precache() override;

protected:
	void AffectPlayer( CBasePlayer *pPlayer, float flStrength ) override;
	const char *GetDetonateSound() const override { return "FlashbangGrenade.Detonate"; }
};

/// Forces anyone who sees it into 15 seconds of the rhythm minigame with a random song.
class CFlashMobGrenade : public CBaseFlashGrenade
{
	DECLARE_CLASS( CFlashMobGrenade, CBaseFlashGrenade );

public:
	void Precache() override;

protected:
	void AffectPlayer( CBasePlayer *pPlayer, float flStrength ) override;
	const char *GetDetonateSound() const override { return "FlashMobGrenade.Detonate"; }
};

/// Gives anyone who sees it hallucinations until the map changes (see c_hl2mp_psychosis.cpp).
class CPsychosisGrenade : public CBaseFlashGrenade
{
	DECLARE_CLASS( CPsychosisGrenade, CBaseFlashGrenade );

public:
	void Precache() override;

protected:
	void AffectPlayer( CBasePlayer *pPlayer, float flStrength ) override;
	const char *GetDetonateSound() const override { return "PsychosisGrenade.Detonate"; }
};

CBaseGrenade *Flashbang_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                const AngularImpulse &angVelocity, CBaseEntity *pOwner );

CBaseGrenade *FlashMob_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                               const AngularImpulse &angVelocity, CBaseEntity *pOwner );

CBaseGrenade *Psychosis_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                const AngularImpulse &angVelocity, CBaseEntity *pOwner );

#endif // GRENADE_FLASH_H
