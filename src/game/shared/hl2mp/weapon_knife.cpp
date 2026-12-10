/**
 * @file weapon_knife.cpp
 * @brief CS-style knife (weapon_knife): fast slash on primary, heavy stab on
 * secondary, and a stab in the back kills.
 *
 * Uses the crowbar's models and sounds until it has its own. The "inspect"
 * command (G) plays an inspect animation by moving the viewmodel in code.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "weapon_hl2mpbasebasebludgeon.h"

#include <algorithm>
#include <iterator>

#ifdef CLIENT_DLL
	#include "c_hl2mp_player.h"
#else
	#include "hl2mp_player.h"
	#include "ilagcompensationmanager.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
	#define CWeaponKnife C_WeaponKnife
#endif

namespace
{
	/// Tuning for one kind of attack.
	struct KnifeAttack
	{
		float flRange;			///< Reach from the eyes.
		float flDamage;			///< Damage from the front or side.
		float flBackstabDamage;	///< Damage from behind.
		float flRefireMiss;		///< Seconds until the next attack after a miss.
		float flRefireHit;		///< Seconds until the next attack after a hit.
	};

	// CS:S knife values. The stab's backstab is high enough to kill through full armor.
	constexpr KnifeAttack SLASH = { 48.0f, 20.0f, 90.0f, 0.4f, 0.5f };
	constexpr KnifeAttack STAB = { 32.0f, 65.0f, 1000.0f, 1.0f, 1.1f };

	/// Hits count as backstabs when the attacker is within about 60 degrees of straight behind the victim.
	constexpr float BACKSTAB_DOT = 0.5f;

	/// Half-size of the box swept when the straight line misses, so near misses still connect.
	constexpr float HULL_HALF_SIZE = 16.0f;

	bool IsBackstab( CBaseEntity *pAttacker, CBaseEntity *pVictim )
	{
		if ( !pVictim->MyCombatCharacterPointer() )
			return false;

		Vector2D vecToVictim = ( pVictim->GetAbsOrigin() - pAttacker->GetAbsOrigin() ).AsVector2D();
		Vector2DNormalize( vecToVictim );

		Vector vecVictimForward;
		AngleVectors( QAngle( 0.0f, pVictim->GetAbsAngles()[YAW], 0.0f ), &vecVictimForward );
		return DotProduct2D( vecToVictim, vecVictimForward.AsVector2D() ) > BACKSTAB_DOT;
	}

#ifdef CLIENT_DLL
	/// One pose of the inspect animation, relative to the normal viewmodel position.
	struct InspectKey
	{
		float flTime;
		Vector vecOffset;	///< x forward, y left, z up
		QAngle angRotation;	///< rotation about the hand
	};

	constexpr float INSPECT_DURATION = 3.2f;

	const InspectKey INSPECT_KEYS[] =
	{
		{ 0.00f, Vector( 0, 0, 0 ), QAngle( 0, 0, 0 ) },
		{ 0.45f, Vector( 0, 2, 6 ), QAngle( -10, 40, -30 ) },	// raise, tilt toward the middle, and turn the side toward the camera
		{ 1.30f, Vector( 0, 2, 6 ), QAngle( -12, 50, -32 ) },	// slow drift while looking at it
		{ 1.75f, Vector( 0, 2, 6 ), QAngle( -10, -30, -25 ) },	// turn it to show the other side
		{ 2.60f, Vector( 0, 2, 6 ), QAngle( -12, -38, -28 ) },
		{ INSPECT_DURATION, Vector( 0, 0, 0 ), QAngle( 0, 0, 0 ) },
	};

	/// Where the hand holds the knife in viewmodel space; inspect rotations pivot here.
	const Vector INSPECT_PIVOT( 32.0f, -10.0f, -16.0f );
#endif
}

class CWeaponKnife : public CBaseHL2MPBludgeonWeapon
{
public:
	DECLARE_CLASS( CWeaponKnife, CBaseHL2MPBludgeonWeapon );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif

	CWeaponKnife() = default;
	CWeaponKnife( const CWeaponKnife & ) = delete;

	void PrimaryAttack() override;
	void SecondaryAttack() override;
	bool Deploy() override;
	bool Holster( CBaseCombatWeapon *pSwitchingTo = nullptr ) override;

#ifdef CLIENT_DLL
	void AddViewmodelBob( CBaseViewModel *viewmodel, Vector &origin, QAngle &angles ) override;
	void StartInspect();
#endif

private:
	void Attack( const KnifeAttack &attack, bool bStab );
	bool TraceSwing( CBasePlayer *pOwner, float flRange, trace_t &tr );

#ifdef CLIENT_DLL
	void ApplyInspect( Vector &origin, QAngle &angles ) const;

	float m_flInspectStart = -1.0f;
#endif
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponKnife, DT_WeaponKnife )

BEGIN_NETWORK_TABLE( CWeaponKnife, DT_WeaponKnife )
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponKnife )
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_knife, CWeaponKnife );
PRECACHE_WEAPON_REGISTER( weapon_knife );

#ifndef CLIENT_DLL
acttable_t CWeaponKnife::m_acttable[] =
{
	{ ACT_RANGE_ATTACK1,				ACT_RANGE_ATTACK_SLAM,					true },
	{ ACT_HL2MP_IDLE,					ACT_HL2MP_IDLE_MELEE,					false },
	{ ACT_HL2MP_RUN,					ACT_HL2MP_RUN_MELEE,					false },
	{ ACT_HL2MP_IDLE_CROUCH,			ACT_HL2MP_IDLE_CROUCH_MELEE,			false },
	{ ACT_HL2MP_WALK_CROUCH,			ACT_HL2MP_WALK_CROUCH_MELEE,			false },
	{ ACT_HL2MP_GESTURE_RANGE_ATTACK,	ACT_HL2MP_GESTURE_RANGE_ATTACK_MELEE,	false },
	{ ACT_HL2MP_GESTURE_RELOAD,			ACT_HL2MP_GESTURE_RELOAD_MELEE,			false },
	{ ACT_HL2MP_JUMP,					ACT_HL2MP_JUMP_MELEE,					false },
};

IMPLEMENT_ACTTABLE( CWeaponKnife );
#endif

void CWeaponKnife::PrimaryAttack()
{
	Attack( SLASH, false );
}

void CWeaponKnife::SecondaryAttack()
{
	Attack( STAB, true );
}

bool CWeaponKnife::Deploy()
{
#ifdef CLIENT_DLL
	m_flInspectStart = -1.0f;
#endif
	return BaseClass::Deploy();
}

bool CWeaponKnife::Holster( CBaseCombatWeapon *pSwitchingTo )
{
#ifdef CLIENT_DLL
	m_flInspectStart = -1.0f;
#endif
	return BaseClass::Holster( pSwitchingTo );
}

// Traces a swing like the crowbar: a line first, then a box for near misses the player is roughly facing.
bool CWeaponKnife::TraceSwing( CBasePlayer *pOwner, float flRange, trace_t &tr )
{
	const Vector vecStart = pOwner->Weapon_ShootPosition();
	Vector vecForward;
	pOwner->EyeVectors( &vecForward );

	UTIL_TraceLine( vecStart, vecStart + vecForward * flRange, MASK_SHOT_HULL, pOwner, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction < 1.0f )
		return true;

	// Back off by the box's corner distance so it doesn't reach further than the line.
	const Vector vecHull( HULL_HALF_SIZE, HULL_HALF_SIZE, HULL_HALF_SIZE );
	const Vector vecEnd = vecStart + vecForward * ( flRange - 1.732f * HULL_HALF_SIZE );
	UTIL_TraceHull( vecStart, vecEnd, -vecHull, vecHull, MASK_SHOT_HULL, pOwner, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction == 1.0f || !tr.m_pEnt )
		return false;

	Vector vecToTarget = tr.m_pEnt->GetAbsOrigin() - vecStart;
	VectorNormalize( vecToTarget );
	return vecToTarget.Dot( vecForward ) >= 0.70721f;
}

void CWeaponKnife::Attack( const KnifeAttack &attack, bool bStab )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( !pOwner )
		return;

#ifdef CLIENT_DLL
	m_flInspectStart = -1.0f;
#else
	lagcompensation->StartLagCompensation( pOwner, pOwner->GetCurrentCommand() );
#endif

	trace_t tr;
	const bool bHit = TraceSwing( pOwner, attack.flRange, tr );

	WeaponSound( SINGLE );

	if ( bHit )
	{
		CBaseEntity *pVictim = tr.m_pEnt;
		if ( pVictim )
		{
#ifndef CLIENT_DLL
			Vector vecDir;
			pOwner->EyeVectors( &vecDir );

			const float flDamage = IsBackstab( pOwner, pVictim ) ? attack.flBackstabDamage : attack.flDamage;

			// Push ragdolls no harder than a normal stab, even when a backstab does huge damage.
			CTakeDamageInfo info( pOwner, pOwner, std::min( flDamage, STAB.flDamage ), DMG_SLASH );
			CalculateMeleeDamageForce( &info, vecDir, tr.endpos );
			info.SetDamage( flDamage );

			pVictim->DispatchTraceAttack( info, vecDir, &tr );
			ApplyMultiDamage();
			TraceAttackToTriggers( info, tr.startpos, tr.endpos, vecDir );
#endif
			if ( pVictim->MyCombatCharacterPointer() )
				WeaponSound( MELEE_HIT );
		}
		ImpactEffect( tr );
	}

	// The crowbar viewmodel may not have the secondary animations; fall back to the primary ones.
	const Activity actPrimary = bHit ? ACT_VM_HITCENTER : ACT_VM_MISSCENTER;
	const Activity actSecondary = bHit ? ACT_VM_HITCENTER2 : ACT_VM_MISSCENTER2;
	if ( !bStab || !SendWeaponAnim( actSecondary ) )
		SendWeaponAnim( actPrimary );

	pOwner->SetAnimation( PLAYER_ATTACK1 );

	const float flNext = gpGlobals->curtime + ( bHit ? attack.flRefireHit : attack.flRefireMiss );
	m_flNextPrimaryAttack = flNext;
	m_flNextSecondaryAttack = flNext;

#ifndef CLIENT_DLL
	lagcompensation->FinishLagCompensation( pOwner );
	ToHL2MPPlayer( pOwner )->OnMyWeaponFired( this );
#endif
}

#ifdef CLIENT_DLL
void CWeaponKnife::StartInspect()
{
	if ( m_flNextPrimaryAttack > gpGlobals->curtime )
		return;

	m_flInspectStart = gpGlobals->curtime;
}

void CWeaponKnife::AddViewmodelBob( CBaseViewModel *viewmodel, Vector &origin, QAngle &angles )
{
	BaseClass::AddViewmodelBob( viewmodel, origin, angles );
	ApplyInspect( origin, angles );
}

void CWeaponKnife::ApplyInspect( Vector &origin, QAngle &angles ) const
{
	if ( m_flInspectStart < 0.0f )
		return;

	const float flTime = gpGlobals->curtime - m_flInspectStart;
	if ( flTime >= INSPECT_DURATION )
		return;

	// Find the two keys around this time and ease between them.
	size_t i = 1;
	while ( i + 1 < std::size( INSPECT_KEYS ) && INSPECT_KEYS[i].flTime <= flTime )
		++i;
	const InspectKey &from = INSPECT_KEYS[i - 1];
	const InspectKey &to = INSPECT_KEYS[i];
	const float t = SimpleSpline( clamp( ( flTime - from.flTime ) / ( to.flTime - from.flTime ), 0.0f, 1.0f ) );

	const Vector vecOffset = Lerp( t, from.vecOffset, to.vecOffset );
	const QAngle angRotation = Lerp( t, from.angRotation, to.angRotation );

	// Rotate the viewmodel about the hand instead of about the camera.
	matrix3x4_t matView, matInspect, matResult;
	AngleMatrix( angles, matView );
	AngleMatrix( angRotation, matInspect );
	ConcatTransforms( matView, matInspect, matResult );

	Vector vecRotatedPivot;
	VectorRotate( INSPECT_PIVOT, matInspect, vecRotatedPivot );
	Vector vecShift;
	VectorRotate( INSPECT_PIVOT - vecRotatedPivot + vecOffset, matView, vecShift );

	origin += vecShift;
	MatrixAngles( matResult, angles );
}

CON_COMMAND_F( inspect, "Inspect the weapon in your hands.", FCVAR_CLIENTCMD_CAN_EXECUTE )
{
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() )
		return;

	if ( auto *pKnife = dynamic_cast<C_WeaponKnife *>( pPlayer->GetActiveWeapon() ) )
		pKnife->StartInspect();
}
#endif
