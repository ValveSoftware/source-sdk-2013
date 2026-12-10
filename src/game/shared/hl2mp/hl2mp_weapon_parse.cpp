//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
//=============================================================================//

#include "cbase.h"
#include <KeyValues.h>
#include "hl2mp_weapon_parse.h"
#include "ammodef.h"
#include "hl2mp_movement.h"

FileWeaponInfo_t* CreateWeaponInfo()
{
	return new CHL2MPSWeaponInfo;
}



CHL2MPSWeaponInfo::CHL2MPSWeaponInfo()
{
	m_iPlayerDamage = 0;
	m_flMaxPlayerSpeed = HL2MPMovement::DEFAULT_RUN_SPEED;
}


void CHL2MPSWeaponInfo::Parse( KeyValues *pKeyValuesData, const char *szWeaponName )
{
	BaseClass::Parse( pKeyValuesData, szWeaponName );

	m_iPlayerDamage = pKeyValuesData->GetInt( "damage", 0 );
	m_flMaxPlayerSpeed = pKeyValuesData->GetFloat( "max_player_speed", HL2MPMovement::DEFAULT_RUN_SPEED ); // Mod
	m_Spray.Parse( pKeyValuesData->FindKey( "Spray" ) ); // Mod
}


