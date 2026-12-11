/**
 * @file weapon_duel.cpp
 * @brief The honor duel item (weapon_duel). Clicking with it opens a list of players to
 * challenge; picking one uses it up and starts the duel (server/hl2mp/hl2mp_duel.cpp).
 *
 * Uses the .357's models until it has its own.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "weapon_hl2mpbasehlmpcombatweapon.h"
#include "in_buttons.h"

#ifndef CLIENT_DLL
	#include "hl2mp_duel.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
	#define CWeaponDuel C_WeaponDuel
#endif

class CWeaponDuel : public CBaseHL2MPCombatWeapon
{
	DECLARE_CLASS( CWeaponDuel, CBaseHL2MPCombatWeapon );

public:
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponDuel() = default;

	void Precache() override;
	void PrimaryAttack() override;
	void SecondaryAttack() override {}
	void ItemPostFrame() override;

#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif

private:
	CWeaponDuel( const CWeaponDuel & ) = delete;
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponDuel, DT_WeaponDuel )

BEGIN_NETWORK_TABLE( CWeaponDuel, DT_WeaponDuel )
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponDuel )
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_duel, CWeaponDuel );
PRECACHE_WEAPON_REGISTER( weapon_duel );

#ifndef CLIENT_DLL
acttable_t CWeaponDuel::m_acttable[] =
{
	{ ACT_HL2MP_IDLE,                 ACT_HL2MP_IDLE_PISTOL,                 false },
	{ ACT_HL2MP_RUN,                  ACT_HL2MP_RUN_PISTOL,                  false },
	{ ACT_HL2MP_IDLE_CROUCH,          ACT_HL2MP_IDLE_CROUCH_PISTOL,          false },
	{ ACT_HL2MP_WALK_CROUCH,          ACT_HL2MP_WALK_CROUCH_PISTOL,          false },
	{ ACT_HL2MP_GESTURE_RANGE_ATTACK, ACT_HL2MP_GESTURE_RANGE_ATTACK_PISTOL, false },
	{ ACT_HL2MP_GESTURE_RELOAD,       ACT_HL2MP_GESTURE_RELOAD_PISTOL,       false },
	{ ACT_HL2MP_JUMP,                 ACT_HL2MP_JUMP_PISTOL,                 false },
	{ ACT_RANGE_ATTACK1,              ACT_RANGE_ATTACK_PISTOL,               false },
};

IMPLEMENT_ACTTABLE( CWeaponDuel );
#endif

void CWeaponDuel::Precache()
{
	BaseClass::Precache();

#ifndef CLIENT_DLL
	UTIL_PrecacheOther( "honor_duel" );
#endif
}

void CWeaponDuel::PrimaryAttack()
{
	m_flNextPrimaryAttack = gpGlobals->curtime + 0.5f;

#ifndef CLIENT_DLL
	if ( CBasePlayer *pOwner = ToBasePlayer( GetOwner() ) )
		HonorDuel_OpenMenu( pOwner );
#endif
}

void CWeaponDuel::ItemPostFrame()
{
	// The base version treats a weapon without ammo as empty and never calls PrimaryAttack.
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( !pOwner )
		return;

	if ( ( pOwner->m_nButtons & IN_ATTACK ) && m_flNextPrimaryAttack <= gpGlobals->curtime )
		PrimaryAttack();
	else
		WeaponIdle();
}
