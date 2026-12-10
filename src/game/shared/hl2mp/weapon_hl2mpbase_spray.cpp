/**
 * @file weapon_hl2mpbase_spray.cpp
 * @brief Automatic weapon that fires along a fixed spray pattern from its script (see hl2mp_spray.h).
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
#include "hl2mp_spray.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponHL2MPSprayBase, DT_WeaponHL2MPSprayBase )

BEGIN_NETWORK_TABLE( CWeaponHL2MPSprayBase, DT_WeaponHL2MPSprayBase )
#ifdef CLIENT_DLL
	RecvPropFloat( RECVINFO( m_flRecoilIndex ) ),
	RecvPropTime( RECVINFO( m_flLastShotTime ) ),
#else
	SendPropFloat( SENDINFO( m_flRecoilIndex ), 0, SPROP_NOSCALE ),
	SendPropTime( SENDINFO( m_flLastShotTime ) ),
#endif
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponHL2MPSprayBase )
#ifdef CLIENT_DLL
	DEFINE_PRED_FIELD( m_flRecoilIndex, FIELD_FLOAT, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD_TOL( m_flLastShotTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE, TD_MSECTOLERANCE ),
#endif
END_PREDICTION_DATA()

CWeaponHL2MPSprayBase::CWeaponHL2MPSprayBase()
{
	m_flRecoilIndex = 0.0f;
	m_flLastShotTime = 0.0f;
}

bool CWeaponHL2MPSprayBase::Deploy()
{
	m_flRecoilIndex = 0.0f;
	return BaseClass::Deploy();
}

float CWeaponHL2MPSprayBase::GetFireRate()
{
	return GetHL2MPWpnData().m_Spray.cycleTime;
}

void CWeaponHL2MPSprayBase::PrimaryAttack()
{
	CHL2MP_Player *pPlayer = ToHL2MPPlayer( GetOwner() );
	if ( !pPlayer || m_iClip1 <= 0 )
		return;

	pPlayer->DoMuzzleFlash();

	// Fire every shot that came due this frame, each at its own point in the pattern.
	while ( m_flNextPrimaryAttack <= gpGlobals->curtime && m_iClip1 > 0 )
	{
		const float flShotTime = m_flNextPrimaryAttack;
		WeaponSound( SINGLE, flShotTime );
		FireSprayShot( pPlayer, flShotTime );
		m_iClip1 -= 1;
		m_flNextPrimaryAttack = flShotTime + GetFireRate();
	}

	SendWeaponAnim( GetPrimaryAttackActivity() );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );
}

void CWeaponHL2MPSprayBase::FireSprayShot( CHL2MP_Player *pPlayer, float flShotTime )
{
	const HL2MPSpray::SprayData &spray = GetHL2MPWpnData().m_Spray;
	const float flIndex = HL2MPSpray::RecoilIndexAt( spray, m_flRecoilIndex, m_flLastShotTime, flShotTime );

	Vector vecDir;
	AngleVectors( pPlayer->EyeAngles() + HL2MPSpray::PatternOffset( spray, flIndex ), &vecDir );

	const float flSpeedFraction = pPlayer->GetAbsVelocity().Length2D() / GetHL2MPWpnData().m_flMaxPlayerSpeed;
	const bool bOnGround = ( pPlayer->GetFlags() & FL_ONGROUND ) != 0;
	const bool bDucking = ( pPlayer->GetFlags() & FL_DUCKING ) != 0;
	const float flCone = HL2MPSpray::Inaccuracy( spray, flSpeedFraction, bOnGround, bDucking, flIndex );
	const float flSpread = sinf( DEG2RAD( flCone * 0.5f ) );

	FireBulletsInfo_t info;
	info.m_iShots = 1;
	info.m_vecSrc = pPlayer->Weapon_ShootPosition();
	info.m_vecDirShooting = vecDir;
	info.m_vecSpread = Vector( flSpread, flSpread, flSpread );
	info.m_flDistance = MAX_TRACE_LENGTH;
	info.m_iAmmoType = m_iPrimaryAmmoType;
	info.m_iTracerFreq = 2;
	FireBullets( info );

	m_flRecoilIndex = flIndex + 1.0f;
	m_flLastShotTime = flShotTime;

	// The view follows part of the pattern; the punch spring brings it back when firing stops.
	pPlayer->SetPunchAngle( HL2MPSpray::PatternOffset( spray, m_flRecoilIndex ) * spray.viewKick );
	pPlayer->m_Local.m_vecPunchAngleVel = vec3_angle;
}
