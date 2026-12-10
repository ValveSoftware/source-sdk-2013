/**
 * @file grenade_antbomb.cpp
 * @brief Impact grenade that bursts into a swarm of antlions where it lands.
 *
 * Physics behaviour is adapted from Valve's frag grenade (server/hl2/grenade_frag.cpp),
 * but instead of a fuse it goes off the first time it hits something.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "grenade_antbomb.h"
#include "ai_basenpc.h"
#include "engine/IEngineSound.h"
#include "physics.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	constexpr const char *ANTBOMB_MODEL = "models/Weapons/w_grenade.mdl";

	constexpr int   ANTBOMB_NUM_ANTLIONS      = 5;
	constexpr float ANTBOMB_SPAWN_RADIUS      = 56.0f;  // antlions are ~32 units wide
	constexpr float ANTBOMB_SAFETY_FUSE       = 10.0f;  // detonate anyway if it somehow never hits anything
	constexpr float ANTBOMB_RESTITUTION       = 0.2f;   // matches the frag grenade's bounce damping

	/// Finds entities this grenade's collision group passes through but a normal
	/// object would hit (players, NPCs). Same idea as the frag grenade's filter.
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

	/// Spawns one antlion at vecPos, regardless of what's there.
	CAI_BaseNPC *SpawnAntlion( const Vector &vecPos, CBaseEntity *pSummoner )
	{
		auto *pAntlion = dynamic_cast<CAI_BaseNPC *>( CreateEntityByName( "npc_antlion" ) );
		if ( !pAntlion )
			return nullptr;

		DispatchSpawn( pAntlion );

		Vector vecStart = vecPos + Vector( 0, 0, 12 );
		const QAngle angFacing( 0, random->RandomFloat( 0.0f, 360.0f ), 0 );
		pAntlion->Teleport( &vecStart, &angFacing, nullptr );
		UTIL_DropToFloor( pAntlion, MASK_NPCSOLID );

		pAntlion->Activate();

		// Don't attack whoever threw the bomb (they still attack everyone else).
		if ( pSummoner )
			pAntlion->AddEntityRelationship( pSummoner, D_LI, 99 );

		return pAntlion;
	}
}

LINK_ENTITY_TO_CLASS( npc_antbomb, CAntbombGrenade );

BEGIN_DATADESC( CAntbombGrenade )
	DEFINE_FIELD( m_bImpacted, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_bInSolid, FIELD_BOOLEAN ),
	DEFINE_THINKFUNC( DelayThink ),
END_DATADESC()

void CAntbombGrenade::Spawn()
{
	Precache();

	SetModel( ANTBOMB_MODEL );

	m_takedamage = DAMAGE_YES;
	m_iHealth = 1;

	SetSize( -Vector( 4, 4, 4 ), Vector( 4, 4, 4 ) );
	SetCollisionGroup( COLLISION_GROUP_WEAPON );
	CreateVPhysics();

	AddSolidFlags( FSOLID_NOT_STANDABLE );

	BaseClass::Spawn();
}

void CAntbombGrenade::Precache()
{
	PrecacheModel( ANTBOMB_MODEL );
	PrecacheScriptSound( "antbombGrenade.Toss" );
	UTIL_PrecacheOther( "npc_antlion" );

	BaseClass::Precache();
}

bool CAntbombGrenade::CreateVPhysics()
{
	VPhysicsInitNormal( SOLID_BBOX, 0, false );
	return true;
}

void CAntbombGrenade::SetTimer( float flDetonateDelay )
{
	m_flDetonateTime = gpGlobals->curtime + flDetonateDelay;
	SetThink( &CAntbombGrenade::DelayThink );
	SetNextThink( gpGlobals->curtime );
}

void CAntbombGrenade::SetVelocity( const Vector &vecVelocity, const AngularImpulse &angVelocity )
{
	if ( IPhysicsObject *pPhysicsObject = VPhysicsGetObject() )
		pPhysicsObject->AddVelocity( &vecVelocity, &angVelocity );
}

void CAntbombGrenade::DelayThink()
{
	if ( m_bImpacted || gpGlobals->curtime > m_flDetonateTime )
	{
		Detonate();
		return;
	}

	SetNextThink( gpGlobals->curtime + 0.1f );
}

void CAntbombGrenade::TriggerImpact()
{
	if ( m_bImpacted )
		return;

	m_bImpacted = true;

	// Played at a world position rather than on the grenade, because the grenade
	// removes itself right after and would cut the sound off.
	const Vector vecOrigin = GetAbsOrigin();
	CPASAttenuationFilter filter( this, "antbombGrenade.Toss" );
	EmitSound( filter, SOUND_FROM_WORLD, "antbombGrenade.Toss", &vecOrigin );

	SetThink( &CAntbombGrenade::DelayThink );
	SetNextThink( gpGlobals->curtime );
}

// Hits against the world and physics props.
void CAntbombGrenade::VPhysicsCollision( int index, gamevcollisionevent_t *pEvent )
{
	BaseClass::VPhysicsCollision( index, pEvent );

	TriggerImpact();
}

// Hits against players and NPCs. COLLISION_GROUP_WEAPON passes through them
// physically, so like the frag grenade we ray-cast ahead to catch them.
void CAntbombGrenade::VPhysicsUpdate( IPhysicsObject *pPhysics )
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
			vecVel *= -ANTBOMB_RESTITUTION; // bounce backwards
			pPhysics->SetVelocity( &vecVel, nullptr );
		}
		m_bInSolid = true;
		return;
	}
	m_bInSolid = false;

	if ( tr.DidHit() )
		TriggerImpact();
}

int CAntbombGrenade::OnTakeDamage( const CTakeDamageInfo &inputInfo )
{
	// Shooting the grenade knocks it around.
	VPhysicsTakeDamage( inputInfo );

	if ( !( inputInfo.GetDamageType() & ( DMG_BLAST | DMG_BURN ) ) )
		return 0;

	return BaseClass::OnTakeDamage( inputInfo );
}

void CAntbombGrenade::OnPhysGunPickup( CBasePlayer *pPhysGunUser, PhysGunPickup_t reason )
{
	// Whoever grabs it with the gravity gun now owns the swarm.
	SetThrower( pPhysGunUser );
	BaseClass::OnPhysGunPickup( pPhysGunUser, reason );
}

void CAntbombGrenade::Detonate()
{
	SetThink( nullptr );

	CBaseCombatCharacter *pThrower = GetThrower();
	const Vector vecCenter = GetAbsOrigin();

	// One antlion in the middle, the rest evenly around it.
	for ( int i = 0; i < ANTBOMB_NUM_ANTLIONS; ++i )
	{
		Vector vecPos = vecCenter;
		if ( i > 0 )
		{
			const float flAngle = DEG2RAD( 360.0f / ( ANTBOMB_NUM_ANTLIONS - 1 ) * i );
			vecPos += Vector( cosf( flAngle ) * ANTBOMB_SPAWN_RADIUS, sinf( flAngle ) * ANTBOMB_SPAWN_RADIUS, 0.0f );
		}

		SpawnAntlion( vecPos, pThrower );
	}

	UTIL_Remove( this );
}

CBaseGrenade *AntBombgrenade_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                     const AngularImpulse &angVelocity, CBaseEntity *pOwner )
{
	auto *pGrenade = static_cast<CAntbombGrenade *>( CBaseEntity::Create( "npc_antbomb", vecPos, angles, nullptr ) );

	pGrenade->SetTimer( ANTBOMB_SAFETY_FUSE );
	pGrenade->SetVelocity( vecVelocity, angVelocity );
	pGrenade->SetThrower( ToBaseCombatCharacter( pOwner ) );
	pGrenade->m_takedamage = DAMAGE_EVENTS_ONLY;

	return pGrenade;
}
