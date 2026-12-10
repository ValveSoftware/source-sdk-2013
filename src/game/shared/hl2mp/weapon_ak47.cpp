/**
 * @file weapon_ak47.cpp
 * @brief AK-47. Fires along the spray pattern in scripts/weapon_ak47.txt.
 *
 * Uses the AR2's models and player animations until it has its own.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"

#ifdef CLIENT_DLL
	#include "c_hl2mp_player.h"
#else
	#include "hl2mp_player.h"
#endif

#include "weapon_hl2mpbase_spray.h"

#ifdef CLIENT_DLL
	#include "hl2mp_weapon_inspect.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
	#define CWeaponAK47 C_WeaponAK47

namespace
{
	/// Inspect (G): tilt the rifle to show its left side, then roll it to show the right.
	const InspectKey AK_INSPECT_KEYS[] =
	{
		{ 0.00f, Vector( 0, 0, 0 ), QAngle( 0, 0, 0 ) },
		{ 0.50f, Vector( -2, 3, 3 ), QAngle( -8, 25, -35 ) },
		{ 1.40f, Vector( -2, 3, 3 ), QAngle( -10, 30, -38 ) },
		{ 1.90f, Vector( 2, 2, 2 ), QAngle( -6, -15, 30 ) },
		{ 2.80f, Vector( 2, 2, 2 ), QAngle( -8, -18, 33 ) },
		{ 3.30f, Vector( 0, 0, 0 ), QAngle( 0, 0, 0 ) },
	};

	/// Where the hand holds the rifle in viewmodel space.
	const Vector AK_INSPECT_PIVOT( 24.0f, -8.0f, -12.0f );
}
#endif

class CWeaponAK47 : public CWeaponHL2MPSprayBase
#ifdef CLIENT_DLL
	, public IInspectableWeapon
#endif
{
public:
	DECLARE_CLASS( CWeaponAK47, CWeaponHL2MPSprayBase );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif

	CWeaponAK47() = default;

#ifdef CLIENT_DLL
	void AddViewmodelBob( CBaseViewModel *viewmodel, Vector &origin, QAngle &angles ) override
	{
		BaseClass::AddViewmodelBob( viewmodel, origin, angles );
		m_Inspect.Apply( this, origin, angles );
	}

	void StartInspect() override { m_Inspect.Start( this ); }
#endif

private:
#ifdef CLIENT_DLL
	CWeaponInspect m_Inspect{ AK_INSPECT_KEYS, AK_INSPECT_PIVOT };
#endif

	CWeaponAK47( const CWeaponAK47 & );
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponAK47, DT_WeaponAK47 )

BEGIN_NETWORK_TABLE( CWeaponAK47, DT_WeaponAK47 )
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponAK47 )
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_ak47, CWeaponAK47 );
PRECACHE_WEAPON_REGISTER( weapon_ak47 );

#ifndef CLIENT_DLL
acttable_t CWeaponAK47::m_acttable[] =
{
	{ ACT_HL2MP_IDLE,					ACT_HL2MP_IDLE_AR2,					false },
	{ ACT_HL2MP_RUN,					ACT_HL2MP_RUN_AR2,					false },
	{ ACT_HL2MP_IDLE_CROUCH,			ACT_HL2MP_IDLE_CROUCH_AR2,			false },
	{ ACT_HL2MP_WALK_CROUCH,			ACT_HL2MP_WALK_CROUCH_AR2,			false },
	{ ACT_HL2MP_GESTURE_RANGE_ATTACK,	ACT_HL2MP_GESTURE_RANGE_ATTACK_AR2,	false },
	{ ACT_HL2MP_GESTURE_RELOAD,			ACT_HL2MP_GESTURE_RELOAD_AR2,		false },
	{ ACT_HL2MP_JUMP,					ACT_HL2MP_JUMP_AR2,					false },
	{ ACT_RANGE_ATTACK1,				ACT_RANGE_ATTACK_AR2,				false },
};

IMPLEMENT_ACTTABLE( CWeaponAK47 );
#endif
