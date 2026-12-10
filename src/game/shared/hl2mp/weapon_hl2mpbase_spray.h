/**
 * @file weapon_hl2mpbase_spray.h
 * @brief Automatic weapon that fires along a fixed spray pattern from its script (see hl2mp_spray.h).
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef WEAPON_HL2MPBASE_SPRAY_H
#define WEAPON_HL2MPBASE_SPRAY_H
#ifdef _WIN32
#pragma once
#endif

#include "weapon_hl2mpbase_machinegun.h"

#ifdef CLIENT_DLL
	#define CWeaponHL2MPSprayBase C_WeaponHL2MPSprayBase
#endif

class CHL2MP_Player;

class CWeaponHL2MPSprayBase : public CHL2MPMachineGun
{
public:
	DECLARE_CLASS( CWeaponHL2MPSprayBase, CHL2MPMachineGun );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponHL2MPSprayBase();

	void PrimaryAttack() override;
	bool Deploy() override;
	float GetFireRate() override;

private:
	void FireSprayShot( CHL2MP_Player *pPlayer, float flShotTime );

	CNetworkVar( float, m_flRecoilIndex );  ///< Spray position after the last shot (shots into the pattern).
	CNetworkVar( float, m_flLastShotTime );

	CWeaponHL2MPSprayBase( const CWeaponHL2MPSprayBase & );
};

#endif // WEAPON_HL2MPBASE_SPRAY_H
