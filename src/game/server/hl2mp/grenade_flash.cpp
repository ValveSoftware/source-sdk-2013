/**
 * @file grenade_flash.cpp
 * @brief Grenades that affect every player who sees them go off: the flashbang, the flash mob,
 * and the psychosis grenade.
 *
 * Fuse and bounce physics are adapted from Valve's frag grenade (server/hl2/grenade_frag.cpp).
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "grenade_flash.h"
#include "hl2mp_psychosis.h"
#include "engine/IEngineSound.h"
#include "rhythm_minigame.h"
#include "shake.h"

#include <algorithm>
#include <array>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar rhythm_flashmob_freeze( "rhythm_flashmob_freeze", "0", FCVAR_NONE,
	"1 = the flash mob freezes its victims and blocks their input. 0 = they can still move and look around while playing." );

namespace
{
	constexpr const char *FLASH_MODEL = "models/Weapons/w_grenade.mdl";

	constexpr float FUSE_TIME         = 1.5f;
	constexpr float BLIP_FREQUENCY    = 1.0f;  // same as the frag
	constexpr float PICKUP_GRACE_TIME = 1.5f;  // same as the frag
	constexpr float RESTITUTION       = 0.2f;  // same as the frag

	// Who counts as seeing it, and how hard it hits them.
	constexpr float FULL_STRENGTH_DISTANCE = 400.0f;
	constexpr float MAX_DISTANCE           = 1500.0f;
	constexpr float FULL_STRENGTH_DOT      = 0.75f;  // within ~40 degrees of where they're looking
	constexpr float SIDE_STRENGTH          = 0.25f;  // strength when it's 90 degrees off to the side

	// Flashbang
	constexpr float MAX_BLIND_TIME  = 5.0f;
	constexpr float BLIND_HOLD_PART = 0.4f;  // fully white for this part of the time, then fades back

	// Psychosis grenade: a short green flash, between these alphas depending on how well it was seen.
	// Never fully opaque: it's a warning, not a flashbang.
	constexpr int PSYCHOSIS_FLASH_MIN_ALPHA = 90;
	constexpr int PSYCHOSIS_FLASH_MAX_ALPHA = 190;
	constexpr float PSYCHOSIS_FLASH_HOLD_TIME = 0.1f;
	constexpr float PSYCHOSIS_FLASH_FADE_TIME = 0.9f;

	// Flash mob
	constexpr float FLASH_MOB_DURATION = 15.0f;
	constexpr const char *FLASH_MOB_DIFFICULTY = "Easy";

	/// Same as the frag grenade's filter: things this grenade's collision group passes
	/// through but a normal object would hit (players, NPCs).
	class CTraceFilterCollisionGroupDelta : public CTraceFilterEntitiesOnly
	{
	public:
		DECLARE_CLASS_NOBASE( CTraceFilterCollisionGroupDelta );

		CTraceFilterCollisionGroupDelta( const IHandleEntity *pPassEnt, int collisionGroupAlreadyChecked, int newCollisionGroup )
			: m_pPassEnt( pPassEnt ), m_collisionGroupAlreadyChecked( collisionGroupAlreadyChecked ), m_newCollisionGroup( newCollisionGroup )
		{
		}

		bool ShouldHitEntity( IHandleEntity *pHandleEntity, int contentsMask ) override
		{
			if ( !PassServerEntityFilter( pHandleEntity, m_pPassEnt ) )
				return false;

			CBaseEntity *pEntity = EntityFromEntityHandle( pHandleEntity );
			if ( !pEntity )
				return false;

			if ( g_pGameRules->ShouldCollide( m_collisionGroupAlreadyChecked, pEntity->GetCollisionGroup() ) )
				return false;

			return g_pGameRules->ShouldCollide( m_newCollisionGroup, pEntity->GetCollisionGroup() );
		}

	private:
		const IHandleEntity *m_pPassEnt;
		int m_collisionGroupAlreadyChecked;
		int m_newCollisionGroup;
	};

	template <typename T>
	CBaseGrenade *CreateFlashGrenade( const char *pszClassname, const Vector &vecPos, const QAngle &angles,
	                                  const Vector &vecVelocity, const AngularImpulse &angVelocity, CBaseEntity *pOwner )
	{
		auto *pGrenade = static_cast<T *>( CBaseEntity::Create( pszClassname, vecPos, angles, pOwner ) );

		pGrenade->SetTimer( FUSE_TIME );
		pGrenade->SetVelocity( vecVelocity, angVelocity );
		pGrenade->SetThrower( ToBaseCombatCharacter( pOwner ) );
		pGrenade->m_takedamage = DAMAGE_EVENTS_ONLY;

		return pGrenade;
	}
}

//-----------------------------------------------------------------------------
// CBaseFlashGrenade
//-----------------------------------------------------------------------------

BEGIN_DATADESC( CBaseFlashGrenade )
	DEFINE_FIELD( m_flNextBlipTime, FIELD_TIME ),
	DEFINE_FIELD( m_bInSolid, FIELD_BOOLEAN ),
	DEFINE_THINKFUNC( DelayThink ),
END_DATADESC()

void CBaseFlashGrenade::Spawn()
{
	Precache();

	SetModel( FLASH_MODEL );

	m_takedamage = DAMAGE_YES;
	m_iHealth = 1;

	SetSize( -Vector( 4, 4, 4 ), Vector( 4, 4, 4 ) );
	SetCollisionGroup( COLLISION_GROUP_WEAPON );
	CreateVPhysics();

	EmitSound( "Grenade.Blip" );
	m_flNextBlipTime = gpGlobals->curtime + BLIP_FREQUENCY;

	AddSolidFlags( FSOLID_NOT_STANDABLE );

	BaseClass::Spawn();
}

void CBaseFlashGrenade::Precache()
{
	PrecacheModel( FLASH_MODEL );
	PrecacheScriptSound( "Grenade.Blip" );

	BaseClass::Precache();
}

bool CBaseFlashGrenade::CreateVPhysics()
{
	VPhysicsInitNormal( SOLID_BBOX, 0, false );
	return true;
}

void CBaseFlashGrenade::SetTimer( float flDetonateDelay )
{
	m_flDetonateTime = gpGlobals->curtime + flDetonateDelay;
	SetThink( &CBaseFlashGrenade::DelayThink );
	SetNextThink( gpGlobals->curtime );
}

void CBaseFlashGrenade::SetVelocity( const Vector &vecVelocity, const AngularImpulse &angVelocity )
{
	if ( IPhysicsObject *pPhysicsObject = VPhysicsGetObject() )
		pPhysicsObject->AddVelocity( &vecVelocity, &angVelocity );
}

void CBaseFlashGrenade::DelayThink()
{
	if ( gpGlobals->curtime > m_flDetonateTime )
	{
		Detonate();
		return;
	}

	if ( gpGlobals->curtime > m_flNextBlipTime )
	{
		EmitSound( "Grenade.Blip" );
		m_flNextBlipTime = gpGlobals->curtime + BLIP_FREQUENCY;
	}

	SetNextThink( gpGlobals->curtime + 0.1f );
}

// COLLISION_GROUP_WEAPON passes through players and NPCs, so like the frag we
// ray-cast ahead and bounce off them.
void CBaseFlashGrenade::VPhysicsUpdate( IPhysicsObject *pPhysics )
{
	BaseClass::VPhysicsUpdate( pPhysics );

	Vector vecVel;
	AngularImpulse angVel;
	pPhysics->GetVelocity( &vecVel, &angVel );

	const Vector vecStart = GetAbsOrigin();
	CTraceFilterCollisionGroupDelta filter( this, GetCollisionGroup(), COLLISION_GROUP_NONE );
	trace_t tr;
	UTIL_TraceLine( vecStart, vecStart + vecVel * gpGlobals->frametime, CONTENTS_HITBOX | CONTENTS_MONSTER | CONTENTS_SOLID, &filter, &tr );

	if ( tr.startsolid )
	{
		if ( !m_bInSolid )
		{
			vecVel *= -RESTITUTION; // bounce backwards
			pPhysics->SetVelocity( &vecVel, nullptr );
		}
		m_bInSolid = true;
		return;
	}
	m_bInSolid = false;

	if ( tr.DidHit() )
	{
		// A tiny bit of damage so whoever got bonked reacts.
		CTakeDamageInfo info( this, GetThrower(), pPhysics->GetMass() * vecVel, GetAbsOrigin(), 0.1f, DMG_CRUSH );
		tr.m_pEnt->TakeDamage( info );

		// Reflect around the hit normal and lose most of the speed.
		vecVel = -2.0f * tr.plane.normal * DotProduct( vecVel, tr.plane.normal ) + vecVel;
		vecVel *= RESTITUTION;
		angVel *= -0.5f;
		pPhysics->SetVelocity( &vecVel, &angVel );
	}
}

int CBaseFlashGrenade::OnTakeDamage( const CTakeDamageInfo &inputInfo )
{
	// Shooting the grenade knocks it around.
	VPhysicsTakeDamage( inputInfo );

	if ( !( inputInfo.GetDamageType() & ( DMG_BLAST | DMG_BURN ) ) )
		return 0;

	return BaseClass::OnTakeDamage( inputInfo );
}

void CBaseFlashGrenade::OnPhysGunPickup( CBasePlayer *pPhysGunUser, PhysGunPickup_t reason )
{
	// Same as the frag in HL2MP: the gravity gun user owns it and gets a short fuse.
	SetThrower( pPhysGunUser );
	SetTimer( PICKUP_GRACE_TIME );

	BaseClass::OnPhysGunPickup( pPhysGunUser, reason );
}

bool CBaseFlashGrenade::GetFlashStrength( CBasePlayer *pPlayer, const Vector &vecOrigin, float &flStrength ) const
{
	const Vector vecEye = pPlayer->EyePosition();
	Vector vecToFlash = vecOrigin - vecEye;
	const float flDistance = VectorNormalize( vecToFlash );
	if ( flDistance > MAX_DISTANCE )
		return false;

	Vector vecForward;
	pPlayer->EyeVectors( &vecForward );
	const float flDot = DotProduct( vecForward, vecToFlash );
	if ( flDot <= 0.0f )
		return false; // behind them

	trace_t tr;
	CTraceFilterSkipTwoEntities filter( this, pPlayer, COLLISION_GROUP_NONE );
	UTIL_TraceLine( vecOrigin, vecEye, MASK_OPAQUE, &filter, &tr );
	if ( tr.fraction < 1.0f )
		return false; // something's in the way

	const float flDistanceScale = RemapValClamped( flDistance, FULL_STRENGTH_DISTANCE, MAX_DISTANCE, 1.0f, 0.0f );
	const float flAngleScale = RemapValClamped( flDot, 0.0f, FULL_STRENGTH_DOT, SIDE_STRENGTH, 1.0f );
	flStrength = flDistanceScale * flAngleScale;
	return true;
}

void CBaseFlashGrenade::Detonate()
{
	SetThink( nullptr );

	const Vector vecOrigin = GetAbsOrigin();

	// Played at a world position because the grenade removes itself right after.
	CPASAttenuationFilter soundFilter( this, GetDetonateSound() );
	EmitSound( soundFilter, SOUND_FROM_WORLD, GetDetonateSound(), &vecOrigin );

	for ( int i = 1; i <= gpGlobals->maxClients; ++i )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || !pPlayer->IsAlive() )
			continue;

		float flStrength = 0.0f;
		if ( GetFlashStrength( pPlayer, vecOrigin, flStrength ) )
			AffectPlayer( pPlayer, flStrength );
	}

	UTIL_Remove( this );
}

//-----------------------------------------------------------------------------
// CFlashbangGrenade
//-----------------------------------------------------------------------------

LINK_ENTITY_TO_CLASS( npc_flashbang, CFlashbangGrenade );

void CFlashbangGrenade::Precache()
{
	PrecacheScriptSound( GetDetonateSound() );
	BaseClass::Precache();
}

void CFlashbangGrenade::AffectPlayer( CBasePlayer *pPlayer, float flStrength )
{
	const float flBlindTime = MAX_BLIND_TIME * flStrength;
	if ( flBlindTime <= 0.0f )
		return;

	const color32 white = { 255, 255, 255, 255 };
	UTIL_ScreenFade( pPlayer, white, flBlindTime * ( 1.0f - BLIND_HOLD_PART ), flBlindTime * BLIND_HOLD_PART, FFADE_IN | FFADE_PURGE );
}

CBaseGrenade *Flashbang_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                const AngularImpulse &angVelocity, CBaseEntity *pOwner )
{
	return CreateFlashGrenade<CFlashbangGrenade>( "npc_flashbang", vecPos, angles, vecVelocity, angVelocity, pOwner );
}

//-----------------------------------------------------------------------------
// CFlashMobGrenade
//-----------------------------------------------------------------------------

LINK_ENTITY_TO_CLASS( npc_flashmob, CFlashMobGrenade );

void CFlashMobGrenade::Precache()
{
	PrecacheScriptSound( GetDetonateSound() );
	PrecacheScriptSound( "FlashMob.Dance" );
	BaseClass::Precache();
}

void CFlashMobGrenade::AffectPlayer( CBasePlayer *pPlayer, float flStrength )
{
	// Only the players it catches hear this.
	CSingleUserRecipientFilter filter( pPlayer );
	filter.MakeReliable();
	EmitSound( filter, 0, "FlashMob.Dance" );

	// Anyone who sees it at all gets pulled in.
	RhythmMinigameOptions options;
	options.flDuration = FLASH_MOB_DURATION;
	options.bLocked = true;
	options.bFlashIn = true;
	options.bFreeze = rhythm_flashmob_freeze.GetBool();
	options.pszPenaltyLabel = "FLASH MOB";	// team gets (score% - 100) points when it ends
	StartRhythmMinigame( pPlayer, "", FLASH_MOB_DIFFICULTY, options );
}

CBaseGrenade *FlashMob_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                               const AngularImpulse &angVelocity, CBaseEntity *pOwner )
{
	return CreateFlashGrenade<CFlashMobGrenade>( "npc_flashmob", vecPos, angles, vecVelocity, angVelocity, pOwner );
}

//-----------------------------------------------------------------------------
// CPsychosisGrenade
//-----------------------------------------------------------------------------

LINK_ENTITY_TO_CLASS( npc_psychosis, CPsychosisGrenade );

void CPsychosisGrenade::Precache()
{
	PrecacheScriptSound( GetDetonateSound() );
	for ( const HL2MPPsychosis::PhantomType &phantom : HL2MPPsychosis::PHANTOMS )
		PrecacheModel( phantom.pszModel );
	// Raw .wav files, not sound script entries, so precache them with the engine directly.
	HL2MPPsychosis::ForEachSound( []( const char *pszSound ) { enginesound->PrecacheSound( pszSound, true ); } );
	BaseClass::Precache();
}

namespace
{
	/// User ID of the player in each slot who is in psychosis, or -1. The user ID tells a
	/// new player in the same slot from the one who was hit.
	std::array<int, MAX_PLAYERS + 1> s_PsychosisUserIDs = []
	{
		std::array<int, MAX_PLAYERS + 1> ids;
		ids.fill( -1 );
		return ids;
	}();

	/// Clients drop psychosis on a map change, so the server forgets it too.
	class CPsychosisTracker : public CAutoGameSystem
	{
	public:
		CPsychosisTracker() : CAutoGameSystem( "CPsychosisTracker" ) {}
		void LevelInitPreEntity() override { s_PsychosisUserIDs.fill( -1 ); }
	};
	CPsychosisTracker g_PsychosisTracker;
}

bool Psychosis_IsAffected( CBasePlayer *pPlayer )
{
	return s_PsychosisUserIDs[pPlayer->entindex()] == pPlayer->GetUserID();
}

void Psychosis_CureAll()
{
	if ( std::all_of( s_PsychosisUserIDs.begin(), s_PsychosisUserIDs.end(), []( int id ) { return id == -1; } ) )
		return;

	s_PsychosisUserIDs.fill( -1 );

	CReliableBroadcastRecipientFilter filter;
	UserMessageBegin( filter, HL2MPPsychosis::CURE_MESSAGE );
	MessageEnd();
}

void CPsychosisGrenade::AffectPlayer( CBasePlayer *pPlayer, float flStrength )
{
	// A brief green flash, stronger the better they saw it, so they know it got them.
	const color32 green = { 40, 255, 60, static_cast<byte>( Lerp( flStrength, PSYCHOSIS_FLASH_MIN_ALPHA, PSYCHOSIS_FLASH_MAX_ALPHA ) ) };
	UTIL_ScreenFade( pPlayer, green, PSYCHOSIS_FLASH_FADE_TIME, PSYCHOSIS_FLASH_HOLD_TIME, FFADE_IN | FFADE_PURGE );

	// Anyone who sees it at all is affected. The client handles the rest.
	s_PsychosisUserIDs[pPlayer->entindex()] = pPlayer->GetUserID();

	CSingleUserRecipientFilter filter( pPlayer );
	filter.MakeReliable();
	UserMessageBegin( filter, HL2MPPsychosis::MESSAGE );
	MessageEnd();
}

CBaseGrenade *Psychosis_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                const AngularImpulse &angVelocity, CBaseEntity *pOwner )
{
	return CreateFlashGrenade<CPsychosisGrenade>( "npc_psychosis", vecPos, angles, vecVelocity, angVelocity, pOwner );
}
