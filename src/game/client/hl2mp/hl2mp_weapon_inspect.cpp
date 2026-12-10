/**
 * @file hl2mp_weapon_inspect.cpp
 * @brief Client-side weapon inspect. See hl2mp_weapon_inspect.h.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_weapon_inspect.h"
#include "c_basecombatweapon.h"
#include "c_baseplayer.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	bool IsBusy( C_BaseCombatWeapon *pWeapon )
	{
		return pWeapon->m_bInReload || pWeapon->m_flNextPrimaryAttack > gpGlobals->curtime;
	}
}

void CWeaponInspect::Start( C_BaseCombatWeapon *pWeapon )
{
	if ( !IsBusy( pWeapon ) )
		m_flStart = gpGlobals->curtime;
}

void CWeaponInspect::Apply( C_BaseCombatWeapon *pWeapon, Vector &origin, QAngle &angles )
{
	if ( m_flStart < 0.0f )
		return;

	const float flTime = gpGlobals->curtime - m_flStart;
	if ( flTime >= m_pKeys[m_nKeys - 1].flTime || IsBusy( pWeapon ) )
	{
		m_flStart = -1.0f;
		return;
	}

	// Find the two keys around this time and ease between them.
	size_t i = 1;
	while ( i + 1 < m_nKeys && m_pKeys[i].flTime <= flTime )
		++i;

	const InspectKey &from = m_pKeys[i - 1];
	const InspectKey &to = m_pKeys[i];
	const float t = SimpleSpline( clamp( ( flTime - from.flTime ) / ( to.flTime - from.flTime ), 0.0f, 1.0f ) );
	const Vector vecOffset = Lerp( t, from.vecOffset, to.vecOffset );
	const QAngle angRotation = Lerp( t, from.angRotation, to.angRotation );

	// Rotate the viewmodel about the hand instead of about the camera.
	matrix3x4_t matView, matInspect, matResult;
	AngleMatrix( angles, matView );
	AngleMatrix( angRotation, matInspect );
	ConcatTransforms( matView, matInspect, matResult );

	Vector vecRotatedPivot;
	VectorRotate( m_vecPivot, matInspect, vecRotatedPivot );
	Vector vecShift;
	VectorRotate( m_vecPivot - vecRotatedPivot + vecOffset, matView, vecShift );

	origin += vecShift;
	MatrixAngles( matResult, angles );
}

CON_COMMAND_F( inspect, "Inspect the weapon in your hands.", FCVAR_CLIENTCMD_CAN_EXECUTE )
{
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() )
		return;

	if ( auto *pWeapon = dynamic_cast<IInspectableWeapon *>( pPlayer->GetActiveWeapon() ) )
		pWeapon->StartInspect();
}
