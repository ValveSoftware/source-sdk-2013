/**
 * @file weapon_flashgrenades.cpp
 * @brief The flashbang (weapon_flashbang), flash mob (weapon_flashmob), and psychosis
 * (weapon_psychosis) grenade weapons, and the chaser grenade (weapon_chaser).
 *
 * Both throw exactly like the frag grenade (shared/hl2mp/weapon_frag.cpp), which this is
 * adapted from: primary throws, secondary lobs, secondary while crouched rolls.
 * They only differ in which grenade they create.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "npcevent.h"
#include "in_buttons.h"

#ifdef CLIENT_DLL
	#include "c_hl2mp_player.h"
#else
	#include "hl2mp_player.h"
	#include "grenade_flash.h"
	#include "hl2mp_chaser.h"
#endif

#include "weapon_hl2mpbasehlmpcombatweapon.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef CLIENT_DLL
	#define CWeaponFlashGrenadeBase C_WeaponFlashGrenadeBase
	#define CWeaponFlashbang C_WeaponFlashbang
	#define CWeaponFlashMob C_WeaponFlashMob
	#define CWeaponPsychosis C_WeaponPsychosis
	#define CWeaponChaser C_WeaponChaser
#endif

namespace
{
	enum GrenadePause
	{
		GRENADE_PAUSED_NO,
		GRENADE_PAUSED_PRIMARY,
		GRENADE_PAUSED_SECONDARY,
	};

	constexpr float GRENADE_RADIUS = 4.0f;  // inches
	constexpr float RETHROW_DELAY  = 0.5f;
}

//-----------------------------------------------------------------------------
// Frag-style throwing. Subclasses pick the grenade.
//-----------------------------------------------------------------------------
class CWeaponFlashGrenadeBase : public CBaseHL2MPCombatWeapon
{
	DECLARE_CLASS( CWeaponFlashGrenadeBase, CBaseHL2MPCombatWeapon );

public:
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponFlashGrenadeBase();

	void Precache() override;
	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void ItemPostFrame() override;
	bool Deploy() override;
	bool Holster( CBaseCombatWeapon *pSwitchingTo = nullptr ) override;
	bool Reload() override;

#ifndef CLIENT_DLL
	void Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator ) override;
#endif

protected:
#ifndef CLIENT_DLL
	virtual const char *GetGrenadeClassname() const = 0;
	virtual CBaseGrenade *CreateGrenade( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
	                                     const AngularImpulse &angVelocity, CBasePlayer *pPlayer ) = 0;
#endif

private:
	void ThrowGrenade( CBasePlayer *pPlayer );
	void LobGrenade( CBasePlayer *pPlayer );
	void RollGrenade( CBasePlayer *pPlayer );
	void DecrementAmmo( CBaseCombatCharacter *pOwner );

	/// If a throw from vecSrc would start inside something, moves it back toward vecEye.
	void CheckThrowPosition( CBasePlayer *pPlayer, const Vector &vecEye, Vector &vecSrc );

	CNetworkVar( bool, m_bRedraw );            ///< Draw the weapon again after throwing
	CNetworkVar( int, m_AttackPaused );
	CNetworkVar( bool, m_fDrawbackFinished );

	CWeaponFlashGrenadeBase( const CWeaponFlashGrenadeBase & ) = delete;

#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif
};

#ifndef CLIENT_DLL
acttable_t CWeaponFlashGrenadeBase::m_acttable[] =
{
	{ ACT_HL2MP_IDLE,                 ACT_HL2MP_IDLE_GRENADE,                 false },
	{ ACT_HL2MP_RUN,                  ACT_HL2MP_RUN_GRENADE,                  false },
	{ ACT_HL2MP_IDLE_CROUCH,          ACT_HL2MP_IDLE_CROUCH_GRENADE,          false },
	{ ACT_HL2MP_WALK_CROUCH,          ACT_HL2MP_WALK_CROUCH_GRENADE,          false },
	{ ACT_HL2MP_GESTURE_RANGE_ATTACK, ACT_HL2MP_GESTURE_RANGE_ATTACK_GRENADE, false },
	{ ACT_HL2MP_GESTURE_RELOAD,       ACT_HL2MP_GESTURE_RELOAD_GRENADE,       false },
	{ ACT_HL2MP_JUMP,                 ACT_HL2MP_JUMP_GRENADE,                 false },
};

IMPLEMENT_ACTTABLE( CWeaponFlashGrenadeBase );
#endif

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponFlashGrenadeBase, DT_WeaponFlashGrenadeBase )

BEGIN_NETWORK_TABLE( CWeaponFlashGrenadeBase, DT_WeaponFlashGrenadeBase )
#ifdef CLIENT_DLL
	RecvPropBool( RECVINFO( m_bRedraw ) ),
	RecvPropBool( RECVINFO( m_fDrawbackFinished ) ),
	RecvPropInt( RECVINFO( m_AttackPaused ) ),
#else
	SendPropBool( SENDINFO( m_bRedraw ) ),
	SendPropBool( SENDINFO( m_fDrawbackFinished ) ),
	SendPropInt( SENDINFO( m_AttackPaused ) ),
#endif
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponFlashGrenadeBase )
	DEFINE_PRED_FIELD( m_bRedraw, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_fDrawbackFinished, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
	DEFINE_PRED_FIELD( m_AttackPaused, FIELD_INTEGER, FTYPEDESC_INSENDTABLE | FTYPEDESC_NOERRORCHECK ),
END_PREDICTION_DATA()
#endif

CWeaponFlashGrenadeBase::CWeaponFlashGrenadeBase()
{
	m_bRedraw = false;
	m_AttackPaused = GRENADE_PAUSED_NO;
	m_fDrawbackFinished = false;
}

void CWeaponFlashGrenadeBase::Precache()
{
	BaseClass::Precache();

#ifndef CLIENT_DLL
	UTIL_PrecacheOther( GetGrenadeClassname() );
#endif

	PrecacheScriptSound( "WeaponFrag.Throw" );
	PrecacheScriptSound( "WeaponFrag.Roll" );
}

#ifndef CLIENT_DLL
void CWeaponFlashGrenadeBase::Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	bool bThrewGrenade = false;

	switch ( pEvent->event )
	{
	case EVENT_WEAPON_SEQUENCE_FINISHED:
		m_fDrawbackFinished = true;
		break;

	case EVENT_WEAPON_THROW:
		ThrowGrenade( pOwner );
		DecrementAmmo( pOwner );
		bThrewGrenade = true;
		break;

	case EVENT_WEAPON_THROW2:
		RollGrenade( pOwner );
		DecrementAmmo( pOwner );
		bThrewGrenade = true;
		break;

	case EVENT_WEAPON_THROW3:
		LobGrenade( pOwner );
		DecrementAmmo( pOwner );
		bThrewGrenade = true;
		break;

	default:
		BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
		break;
	}

	if ( bThrewGrenade )
	{
		m_flNextPrimaryAttack = gpGlobals->curtime + RETHROW_DELAY;
		m_flNextSecondaryAttack = gpGlobals->curtime + RETHROW_DELAY;
		m_flTimeWeaponIdle = FLT_MAX; // set once the animation has finished
	}
}
#endif

bool CWeaponFlashGrenadeBase::Deploy()
{
	m_bRedraw = false;
	m_fDrawbackFinished = false;

	return BaseClass::Deploy();
}

bool CWeaponFlashGrenadeBase::Holster( CBaseCombatWeapon *pSwitchingTo )
{
	m_bRedraw = false;
	m_fDrawbackFinished = false;

	return BaseClass::Holster( pSwitchingTo );
}

bool CWeaponFlashGrenadeBase::Reload()
{
	if ( !HasPrimaryAmmo() )
		return false;

	if ( m_bRedraw && m_flNextPrimaryAttack <= gpGlobals->curtime && m_flNextSecondaryAttack <= gpGlobals->curtime )
	{
		SendWeaponAnim( ACT_VM_DRAW );

		m_flNextPrimaryAttack = gpGlobals->curtime + SequenceDuration();
		m_flNextSecondaryAttack = gpGlobals->curtime + SequenceDuration();
		m_flTimeWeaponIdle = gpGlobals->curtime + SequenceDuration();

		m_bRedraw = false;
	}

	return true;
}

void CWeaponFlashGrenadeBase::SecondaryAttack()
{
	if ( m_bRedraw || !HasPrimaryAmmo() )
		return;

	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
		return;

	// Wind up; the throw happens when the button is let go (see ItemPostFrame).
	m_AttackPaused = GRENADE_PAUSED_SECONDARY;
	SendWeaponAnim( ACT_VM_PULLBACK_LOW );

	// Don't let weapon idle interfere in the middle of a throw.
	m_flTimeWeaponIdle = FLT_MAX;
	m_flNextSecondaryAttack = FLT_MAX;

	if ( !HasPrimaryAmmo() )
		pPlayer->SwitchToNextBestWeapon( this );
}

void CWeaponFlashGrenadeBase::PrimaryAttack()
{
	if ( m_bRedraw )
		return;

	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
		return;

	// Wind up; the throw happens when the button is let go (see ItemPostFrame).
	m_AttackPaused = GRENADE_PAUSED_PRIMARY;
	SendWeaponAnim( ACT_VM_PULLBACK_HIGH );

	// We don't know how long the player will hold the grenade.
	m_flTimeWeaponIdle = FLT_MAX;
	m_flNextPrimaryAttack = FLT_MAX;

	if ( !HasPrimaryAmmo() )
		pPlayer->SwitchToNextBestWeapon( this );
}

void CWeaponFlashGrenadeBase::DecrementAmmo( CBaseCombatCharacter *pOwner )
{
	pOwner->RemoveAmmo( 1, m_iPrimaryAmmoType );
}

void CWeaponFlashGrenadeBase::ItemPostFrame()
{
	if ( m_fDrawbackFinished )
	{
		if ( CBasePlayer *pOwner = ToBasePlayer( GetOwner() ) )
		{
			switch ( m_AttackPaused )
			{
			case GRENADE_PAUSED_PRIMARY:
				if ( !( pOwner->m_nButtons & IN_ATTACK ) )
				{
					SendWeaponAnim( ACT_VM_THROW );
					m_fDrawbackFinished = false;
				}
				break;

			case GRENADE_PAUSED_SECONDARY:
				if ( !( pOwner->m_nButtons & IN_ATTACK2 ) )
				{
					// Crouching rolls it, standing lobs it.
					SendWeaponAnim( ( pOwner->m_nButtons & IN_DUCK ) ? ACT_VM_SECONDARYATTACK : ACT_VM_HAULBACK );
					m_fDrawbackFinished = false;
				}
				break;

			default:
				break;
			}
		}
	}

	BaseClass::ItemPostFrame();

	if ( m_bRedraw && IsViewModelSequenceFinished() )
		Reload();
}

void CWeaponFlashGrenadeBase::CheckThrowPosition( CBasePlayer *pPlayer, const Vector &vecEye, Vector &vecSrc )
{
	const Vector vecExtents( GRENADE_RADIUS + 2, GRENADE_RADIUS + 2, GRENADE_RADIUS + 2 );

	trace_t tr;
	UTIL_TraceHull( vecEye, vecSrc, -vecExtents, vecExtents, pPlayer->PhysicsSolidMaskForEntity(), pPlayer, pPlayer->GetCollisionGroup(), &tr );

	if ( tr.DidHit() )
		vecSrc = tr.endpos;
}

void CWeaponFlashGrenadeBase::ThrowGrenade( CBasePlayer *pPlayer )
{
#ifndef CLIENT_DLL
	const Vector vecEye = pPlayer->EyePosition();
	Vector vecForward, vecRight;
	pPlayer->EyeVectors( &vecForward, &vecRight, nullptr );

	Vector vecSrc = vecEye + vecForward * 18.0f + vecRight * 8.0f;
	CheckThrowPosition( pPlayer, vecEye, vecSrc );
	vecForward.z += 0.1f;

	Vector vecThrow;
	pPlayer->GetVelocity( &vecThrow, nullptr );
	vecThrow += vecForward * 1200;

	CBaseGrenade *pGrenade = CreateGrenade( vecSrc, vec3_angle, vecThrow, AngularImpulse( 600, random->RandomInt( -1200, 1200 ), 0 ), pPlayer );

	// A grenade dropped by a dead player just falls with their velocity.
	if ( pGrenade && pPlayer->m_lifeState != LIFE_ALIVE )
	{
		pPlayer->GetVelocity( &vecThrow, nullptr );
		if ( IPhysicsObject *pPhysicsObject = pGrenade->VPhysicsGetObject() )
			pPhysicsObject->SetVelocity( &vecThrow, nullptr );
	}
#endif

	m_bRedraw = true;

	WeaponSound( SINGLE );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

#ifdef GAME_DLL
	pPlayer->OnMyWeaponFired( this );
#endif
}

void CWeaponFlashGrenadeBase::LobGrenade( CBasePlayer *pPlayer )
{
#ifndef CLIENT_DLL
	const Vector vecEye = pPlayer->EyePosition();
	Vector vecForward, vecRight;
	pPlayer->EyeVectors( &vecForward, &vecRight, nullptr );

	Vector vecSrc = vecEye + vecForward * 18.0f + vecRight * 8.0f + Vector( 0, 0, -8 );
	CheckThrowPosition( pPlayer, vecEye, vecSrc );

	Vector vecThrow;
	pPlayer->GetVelocity( &vecThrow, nullptr );
	vecThrow += vecForward * 350 + Vector( 0, 0, 50 );

	CreateGrenade( vecSrc, vec3_angle, vecThrow, AngularImpulse( 200, random->RandomInt( -600, 600 ), 0 ), pPlayer );
#endif

	WeaponSound( WPN_DOUBLE );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

	m_bRedraw = true;
}

void CWeaponFlashGrenadeBase::RollGrenade( CBasePlayer *pPlayer )
{
#ifndef CLIENT_DLL
	Vector vecSrc;
	pPlayer->CollisionProp()->NormalizedToWorldSpace( Vector( 0.5f, 0.5f, 0.0f ), &vecSrc );
	vecSrc.z += GRENADE_RADIUS;

	Vector vecFacing = pPlayer->BodyDirection2D();
	vecFacing.z = 0;
	VectorNormalize( vecFacing );

	// Roll along the floor's slope.
	trace_t tr;
	UTIL_TraceLine( vecSrc, vecSrc - Vector( 0, 0, 16 ), MASK_PLAYERSOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1.0f )
	{
		Vector vecTangent;
		CrossProduct( vecFacing, tr.plane.normal, vecTangent );
		CrossProduct( tr.plane.normal, vecTangent, vecFacing );
	}
	vecSrc += vecFacing * 18.0f;
	CheckThrowPosition( pPlayer, pPlayer->WorldSpaceCenter(), vecSrc );

	Vector vecThrow;
	pPlayer->GetVelocity( &vecThrow, nullptr );
	vecThrow += vecFacing * 700;

	// On its side, spinning.
	const QAngle orientation( 0, pPlayer->GetLocalAngles().y, -90 );
	CreateGrenade( vecSrc, orientation, vecThrow, AngularImpulse( 0, 0, 720 ), pPlayer );
#endif

	WeaponSound( SPECIAL1 );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

	m_bRedraw = true;
}

//-----------------------------------------------------------------------------
// weapon_flashbang
//-----------------------------------------------------------------------------
class CWeaponFlashbang : public CWeaponFlashGrenadeBase
{
	DECLARE_CLASS( CWeaponFlashbang, CWeaponFlashGrenadeBase );

public:
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

protected:
#ifndef CLIENT_DLL
	const char *GetGrenadeClassname() const override { return "npc_flashbang"; }

	CBaseGrenade *CreateGrenade( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
	                             const AngularImpulse &angVelocity, CBasePlayer *pPlayer ) override
	{
		return Flashbang_Create( vecPos, angles, vecVelocity, angVelocity, pPlayer );
	}
#endif
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponFlashbang, DT_WeaponFlashbang )

BEGIN_NETWORK_TABLE( CWeaponFlashbang, DT_WeaponFlashbang )
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponFlashbang )
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_flashbang, CWeaponFlashbang );
PRECACHE_WEAPON_REGISTER( weapon_flashbang );

//-----------------------------------------------------------------------------
// weapon_flashmob
//-----------------------------------------------------------------------------
class CWeaponFlashMob : public CWeaponFlashGrenadeBase
{
	DECLARE_CLASS( CWeaponFlashMob, CWeaponFlashGrenadeBase );

public:
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

protected:
#ifndef CLIENT_DLL
	const char *GetGrenadeClassname() const override { return "npc_flashmob"; }

	CBaseGrenade *CreateGrenade( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
	                             const AngularImpulse &angVelocity, CBasePlayer *pPlayer ) override
	{
		return FlashMob_Create( vecPos, angles, vecVelocity, angVelocity, pPlayer );
	}
#endif
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponFlashMob, DT_WeaponFlashMob )

BEGIN_NETWORK_TABLE( CWeaponFlashMob, DT_WeaponFlashMob )
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponFlashMob )
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_flashmob, CWeaponFlashMob );
PRECACHE_WEAPON_REGISTER( weapon_flashmob );

//-----------------------------------------------------------------------------
// weapon_psychosis
//-----------------------------------------------------------------------------
class CWeaponPsychosis : public CWeaponFlashGrenadeBase
{
	DECLARE_CLASS( CWeaponPsychosis, CWeaponFlashGrenadeBase );

public:
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

protected:
#ifndef CLIENT_DLL
	const char *GetGrenadeClassname() const override { return "npc_psychosis"; }

	CBaseGrenade *CreateGrenade( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
	                             const AngularImpulse &angVelocity, CBasePlayer *pPlayer ) override
	{
		return Psychosis_Create( vecPos, angles, vecVelocity, angVelocity, pPlayer );
	}
#endif
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponPsychosis, DT_WeaponPsychosis )

BEGIN_NETWORK_TABLE( CWeaponPsychosis, DT_WeaponPsychosis )
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponPsychosis )
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_psychosis, CWeaponPsychosis );
PRECACHE_WEAPON_REGISTER( weapon_psychosis );

//-----------------------------------------------------------------------------
// weapon_chaser
//-----------------------------------------------------------------------------
class CWeaponChaser : public CWeaponFlashGrenadeBase
{
	DECLARE_CLASS( CWeaponChaser, CWeaponFlashGrenadeBase );

public:
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

protected:
#ifndef CLIENT_DLL
	const char *GetGrenadeClassname() const override { return "npc_chaser_grenade"; }

	CBaseGrenade *CreateGrenade( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
	                             const AngularImpulse &angVelocity, CBasePlayer *pPlayer ) override
	{
		return ChaserGrenade_Create( vecPos, angles, vecVelocity, angVelocity, pPlayer );
	}
#endif
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponChaser, DT_WeaponChaser )

BEGIN_NETWORK_TABLE( CWeaponChaser, DT_WeaponChaser )
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponChaser )
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_chaser, CWeaponChaser );
PRECACHE_WEAPON_REGISTER( weapon_chaser );
