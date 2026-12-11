/**
 * @file weapon_awp.cpp
 * @brief AWP-style bolt-action sniper rifle, with the CS:S AWP's handling:
 * - Right click steps through two zoom levels (40 and 10 degrees) and back out.
 * - The scope covers the screen and the viewmodel and crosshair are hidden.
 * - Firing drops the scope; it comes back for the next shot once the bolt is cycled.
 * - Accurate only while scoped (and fully zoomed in), standing still or walking slowly.
 * - Slower to run with, and slower again while scoped.
 *
 * Uses the crossbow's models and the .357's shot sound until it has its own.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "in_buttons.h"

#ifdef CLIENT_DLL
	#include "c_hl2mp_player.h"
#else
	#include "hl2mp_player.h"
#endif

#include "weapon_hl2mpbasehlmpcombatweapon.h"
#include "hl2mp_scope.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
	#define CWeaponAWP C_WeaponAWP
#endif

namespace
{
	// Zoom, from the CS:S AWP. Level 0 is unzoomed.
	constexpr int ZOOM_LEVELS = 3;
	constexpr int ZOOM_FOV[ZOOM_LEVELS] = { 0, 40, 10 };			///< 0 = the player's normal FOV.
	constexpr float ZOOM_TIME[ZOOM_LEVELS] = { 0.1f, 0.15f, 0.08f };	///< Seconds to reach each level.
	constexpr float ZOOM_DELAY = 0.3f;		///< Between right clicks.
	constexpr float RESUME_ZOOM_TIME = 0.05f;	///< Scoping back in after a shot.

	constexpr float CYCLE_TIME = 1.5f;		///< Between shots (bolt action).
	constexpr float PUNCH_PITCH = -2.0f;	///< View kick per shot.
	constexpr float SCOPED_RUN_SPEED = 165.0f;	///< CS:S 150, +10% like the other run speeds.

	// Spread, from the CS:S AWP. Speeds are CS:S +10% to match this mod's movement.
	constexpr float SPREAD_AIR = 0.85f;
	constexpr float SPREAD_RUN = 0.25f;		///< Faster than RUN_SPEED_THRESHOLD.
	constexpr float SPREAD_MOVE = 0.1f;		///< Faster than MOVE_SPEED_THRESHOLD.
	constexpr float SPREAD_CROUCH = 0.0f;
	constexpr float SPREAD_STAND = 0.001f;
	constexpr float SPREAD_UNSCOPED = 0.08f;	///< Added when not fully zoomed in.
	constexpr float RUN_SPEED_THRESHOLD = 154.0f;
	constexpr float MOVE_SPEED_THRESHOLD = 11.0f;
}

class CWeaponAWP : public CBaseHL2MPCombatWeapon, public IHL2MPScopedWeapon
{
public:
	DECLARE_CLASS( CWeaponAWP, CBaseHL2MPCombatWeapon );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif

	CWeaponAWP() = default;

	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void ItemPostFrame() override;
	bool Reload() override;
	bool Holster( CBaseCombatWeapon *pSwitchingTo ) override;
	void Drop( const Vector &vecVelocity ) override;

	bool IsWeaponZoomed() override { return m_iZoomLevel > 0; }
	float GetMaxPlayerSpeed() const override;

	bool IsScoped() const override { return m_iZoomLevel > 0; }

#ifdef CLIENT_DLL
	bool ShouldDrawCrosshair() override { return false; }	// snipers have no crosshair, like CS:S

	// Hide the viewmodel while scoped.
	bool IsOverridingViewmodel() override { return IsScoped(); }
	int DrawOverriddenViewmodel( C_BaseViewModel *pViewmodel, int flags ) override { return 0; }
#endif

private:
	void SetZoomLevel( int iLevel, float flTime );
	float GetSpread( CBasePlayer *pPlayer ) const;

	CNetworkVar( int, m_iZoomLevel );
	CNetworkVar( int, m_iResumeZoomLevel );			///< Scope back in to this after the bolt cycles; 0 = don't.
	CNetworkVar( float, m_flZoomFullyActiveTime );	///< Scoped accuracy only once the zoom has settled.

	CWeaponAWP( const CWeaponAWP & );
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponAWP, DT_WeaponAWP )

BEGIN_NETWORK_TABLE( CWeaponAWP, DT_WeaponAWP )
#ifdef CLIENT_DLL
	RecvPropInt( RECVINFO( m_iZoomLevel ) ),
	RecvPropInt( RECVINFO( m_iResumeZoomLevel ) ),
	RecvPropTime( RECVINFO( m_flZoomFullyActiveTime ) ),
#else
	SendPropInt( SENDINFO( m_iZoomLevel ), 2, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_iResumeZoomLevel ), 2, SPROP_UNSIGNED ),
	SendPropTime( SENDINFO( m_flZoomFullyActiveTime ) ),
#endif
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponAWP )
#ifdef CLIENT_DLL
	DEFINE_PRED_FIELD( m_iZoomLevel, FIELD_INTEGER, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_iResumeZoomLevel, FIELD_INTEGER, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD_TOL( m_flZoomFullyActiveTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE, TD_MSECTOLERANCE ),
#endif
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_awp, CWeaponAWP );
PRECACHE_WEAPON_REGISTER( weapon_awp );

#ifndef CLIENT_DLL
acttable_t CWeaponAWP::m_acttable[] =
{
	{ ACT_HL2MP_IDLE,					ACT_HL2MP_IDLE_CROSSBOW,					false },
	{ ACT_HL2MP_RUN,					ACT_HL2MP_RUN_CROSSBOW,						false },
	{ ACT_HL2MP_IDLE_CROUCH,			ACT_HL2MP_IDLE_CROUCH_CROSSBOW,				false },
	{ ACT_HL2MP_WALK_CROUCH,			ACT_HL2MP_WALK_CROUCH_CROSSBOW,				false },
	{ ACT_HL2MP_GESTURE_RANGE_ATTACK,	ACT_HL2MP_GESTURE_RANGE_ATTACK_CROSSBOW,	false },
	{ ACT_HL2MP_GESTURE_RELOAD,			ACT_HL2MP_GESTURE_RELOAD_CROSSBOW,			false },
	{ ACT_HL2MP_JUMP,					ACT_HL2MP_JUMP_CROSSBOW,					false },
};

IMPLEMENT_ACTTABLE( CWeaponAWP );
#endif

void CWeaponAWP::SetZoomLevel( int iLevel, float flTime )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( pPlayer )
		pPlayer->SetFOV( this, ZOOM_FOV[iLevel], flTime );

	m_iZoomLevel = iLevel;
	m_flZoomFullyActiveTime = gpGlobals->curtime + flTime;
}

float CWeaponAWP::GetMaxPlayerSpeed() const
{
	return m_iZoomLevel > 0 ? SCOPED_RUN_SPEED : BaseClass::GetMaxPlayerSpeed();
}

float CWeaponAWP::GetSpread( CBasePlayer *pPlayer ) const
{
	const float flSpeed = pPlayer->GetAbsVelocity().Length2D();

	float flSpread;
	if ( !( pPlayer->GetFlags() & FL_ONGROUND ) )
		flSpread = SPREAD_AIR;
	else if ( flSpeed > RUN_SPEED_THRESHOLD )
		flSpread = SPREAD_RUN;
	else if ( flSpeed > MOVE_SPEED_THRESHOLD )
		flSpread = SPREAD_MOVE;
	else if ( pPlayer->GetFlags() & FL_DUCKING )
		flSpread = SPREAD_CROUCH;
	else
		flSpread = SPREAD_STAND;

	// Not scoped, or still zooming in (no quick-scoping).
	if ( m_iZoomLevel == 0 || gpGlobals->curtime < m_flZoomFullyActiveTime )
		flSpread += SPREAD_UNSCOPED;

	return flSpread;
}

void CWeaponAWP::PrimaryAttack()
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
		return;

	if ( m_iClip1 <= 0 )
	{
		if ( !m_bFireOnEmpty )
		{
			Reload();
		}
		else
		{
			WeaponSound( EMPTY );
			m_flNextPrimaryAttack = gpGlobals->curtime + 0.2f;
		}
		return;
	}

	// The spread is worked out before the shot drops the scope.
	const float flSpread = GetSpread( pPlayer );

	WeaponSound( SINGLE );
	pPlayer->DoMuzzleFlash();
	SendWeaponAnim( ACT_VM_PRIMARYATTACK );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

	FireBulletsInfo_t info;
	info.m_iShots = 1;
	info.m_vecSrc = pPlayer->Weapon_ShootPosition();
	info.m_vecDirShooting = pPlayer->GetAutoaimVector( AUTOAIM_SCALE_DEFAULT );
	info.m_vecSpread = Vector( flSpread, flSpread, flSpread );
	info.m_flDistance = MAX_TRACE_LENGTH;
	info.m_iAmmoType = m_iPrimaryAmmoType;
	info.m_iTracerFreq = 1;
	info.m_pAttacker = pPlayer;
	pPlayer->FireBullets( info );	// through the player: skips the shooter, lag compensated, script damage

	m_iClip1 -= 1;
	m_flNextPrimaryAttack = gpGlobals->curtime + CYCLE_TIME;
	m_flNextSecondaryAttack = gpGlobals->curtime + CYCLE_TIME;

	QAngle angPunch = pPlayer->GetPunchAngle();
	angPunch.x += PUNCH_PITCH;
	pPlayer->SetPunchAngle( angPunch );

	// Drop the scope for the bolt; it comes back in ItemPostFrame.
	if ( m_iZoomLevel > 0 )
	{
		m_iResumeZoomLevel = m_iZoomLevel;
		SetZoomLevel( 0, ZOOM_TIME[0] );
	}

	if ( m_iClip1 == 0 && pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0 )
		pPlayer->SetSuitUpdate( "!HEV_AMO0", FALSE, 0 );
}

void CWeaponAWP::SecondaryAttack()
{
	const int iNextLevel = ( m_iZoomLevel + 1 ) % ZOOM_LEVELS;
	SetZoomLevel( iNextLevel, ZOOM_TIME[iNextLevel] );
	WeaponSound( iNextLevel > 0 ? SPECIAL1 : SPECIAL2 );

	m_iResumeZoomLevel = 0;
	m_flNextSecondaryAttack = gpGlobals->curtime + ZOOM_DELAY;
}

void CWeaponAWP::ItemPostFrame()
{
	// Scope back in once the bolt has cycled, unless there's nothing left to shoot.
	if ( m_iResumeZoomLevel > 0 && gpGlobals->curtime >= m_flNextPrimaryAttack )
	{
		if ( m_iClip1 > 0 )
			SetZoomLevel( m_iResumeZoomLevel, RESUME_ZOOM_TIME );
		m_iResumeZoomLevel = 0;
	}

	BaseClass::ItemPostFrame();
}

bool CWeaponAWP::Reload()
{
	if ( !DefaultReload( GetMaxClip1(), GetMaxClip2(), ACT_VM_RELOAD ) )
		return false;

	if ( m_iZoomLevel > 0 )
		SetZoomLevel( 0, ZOOM_TIME[0] );
	m_iResumeZoomLevel = 0;
	return true;
}

bool CWeaponAWP::Holster( CBaseCombatWeapon *pSwitchingTo )
{
	if ( m_iZoomLevel > 0 )
		SetZoomLevel( 0, 0.0f );
	m_iResumeZoomLevel = 0;
	return BaseClass::Holster( pSwitchingTo );
}

void CWeaponAWP::Drop( const Vector &vecVelocity )
{
	if ( m_iZoomLevel > 0 )
		SetZoomLevel( 0, 0.0f );
	m_iResumeZoomLevel = 0;
	BaseClass::Drop( vecVelocity );
}
