/**
 * @file hl2mp_chaser.cpp
 * @brief The chaser grenade (npc_chaser_grenade) and the NextBot it lets loose (npc_chaser),
 * shown to players as the "Curse of the Djinn".
 *
 * The chaser is a NextBot (like Valve's simple_bot) that always runs after the nearest
 * living player, on any team, including whoever threw it. It follows the nav mesh, or
 * runs straight at its target where there's no path. Anyone it touches dies, credited to
 * the thrower. It has 500 health and is removed by round resets like everything else.
 *
 * It looks like a flat picture that always faces the camera (a sprite). The HL2 fast
 * zombie's model is kept, invisible, for its hitboxes.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_chaser.h"
#include "collisionutils.h"
#include "Sprite.h"
#include "hl2mp_announcer.h"
#include "nav_mesh.h"
#include "NextBotUtil.h"
#include "Path/NextBotChasePath.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	constexpr const char *CHASER_MODEL = "models/zombie/fast.mdl";
	constexpr const char *SPRITE_MATERIAL = "sprites/djinn.vmt";
	constexpr float SPRITE_SCALE = 0.16f;		///< The texture is 512 pixels tall, so about 82 units.
	constexpr float SPRITE_HEIGHT = 41.0f;		///< Sprite centre above the feet.
	constexpr int CHASER_HEALTH = 500;
	constexpr float RUN_SPEED = 250.0f;			///< Players run at 275 with most weapons out, a bit less with heavy ones.
	constexpr float ACCELERATION = 1500.0f;
	constexpr float RETARGET_INTERVAL = 0.5f;	///< How often it switches to whoever is now nearest.
	constexpr float TOUCH_DISTANCE = 4.0f;		///< Hulls this close count as touching.
	constexpr float KILL_DAMAGE = 10000.0f;

	constexpr const char *GRENADE_MODEL = "models/weapons/w_gnome.mdl";
	constexpr float FUSE_TIME = 1.5f;

	/// Ground speeds for the chaser.
	class CChaserLocomotion : public NextBotGroundLocomotion
	{
	public:
		explicit CChaserLocomotion( INextBot *pBot ) : NextBotGroundLocomotion( pBot ) {}

		float GetRunSpeed() const override { return RUN_SPEED; }
		float GetMaxAcceleration() const override { return ACCELERATION; }
		float GetMaxDeceleration() const override { return ACCELERATION; }
	};

	/// Path cost for the nav mesh: distance, with steep climbs and long drops ruled out (from simple_bot).
	class CChaserPathCost : public IPathCost
	{
	public:
		explicit CChaserPathCost( CChaser *pMe ) : m_pMe( pMe ) {}

		float operator()( CNavArea *area, CNavArea *fromArea, const CNavLadder *ladder, const CFuncElevator *elevator, float length ) const override
		{
			if ( !fromArea )
				return 0.0f;

			const ILocomotion *pMover = m_pMe->GetLocomotionInterface();
			if ( !pMover->IsAreaTraversable( area ) )
				return -1.0f;

			float flDist;
			if ( ladder )
				flDist = ladder->m_length;
			else if ( length > 0.0f )
				flDist = length;
			else
				flDist = ( area->GetCenter() - fromArea->GetCenter() ).Length();

			const float flDeltaZ = fromArea->ComputeAdjacentConnectionHeightChange( area );
			if ( flDeltaZ >= pMover->GetMaxJumpHeight() || flDeltaZ < -pMover->GetDeathDropHeight() )
				return -1.0f;

			return fromArea->GetCostSoFar() + flDist;
		}

	private:
		CChaser *m_pMe;
	};

	/// The nearest living player who can be targeted, or null.
	CBasePlayer *FindNearestPlayer( const Vector &vecFrom )
	{
		CBasePlayer *pNearest = nullptr;
		float flNearestSqr = FLT_MAX;
		for ( int i = 1; i <= gpGlobals->maxClients; ++i )
		{
			CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
			if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsObserver() || ( pPlayer->GetFlags() & FL_NOTARGET ) )
				continue;

			const float flDistSqr = ( pPlayer->GetAbsOrigin() - vecFrom ).LengthSqr();
			if ( flDistSqr < flNearestSqr )
			{
				flNearestSqr = flDistSqr;
				pNearest = pPlayer;
			}
		}
		return pNearest;
	}

	/// Runs after the nearest player forever.
	class CChaserChase : public Action<CChaser>
	{
	public:
		ActionResult<CChaser> Update( CChaser *me, float interval ) override
		{
			CBasePlayer *pTarget = m_hTarget.Get();
			if ( m_retargetTimer.IsElapsed() || !pTarget || !pTarget->IsAlive() )
			{
				pTarget = FindNearestPlayer( me->GetAbsOrigin() );
				if ( pTarget && pTarget != m_hTarget.Get() )
					me->OnNewTarget();
				m_hTarget = pTarget;
				m_retargetTimer.Start( RETARGET_INTERVAL );
			}

			ILocomotion *pMover = me->GetLocomotionInterface();
			if ( !pTarget )
			{
				pMover->Stop();
				return Continue();
			}

			pMover->Run();

			CChaserPathCost cost( me );
			m_path.Update( me, pTarget, cost );

			// No nav mesh, or no way there on it: straight at them.
			if ( !m_path.IsValid() )
			{
				pMover->Approach( pTarget->GetAbsOrigin() );
				pMover->FaceTowards( pTarget->GetAbsOrigin() );
			}

			return Continue();
		}

		EventDesiredResult<CChaser> OnStuck( CChaser *me ) override
		{
			m_path.Invalidate();
			return TryContinue();
		}

		const char *GetName() const override { return "Chase"; }

	private:
		ChasePath m_path;
		CHandle<CBasePlayer> m_hTarget;
		CountdownTimer m_retargetTimer;
	};
}

//-----------------------------------------------------------------------------
// npc_chaser
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( npc_chaser, CChaser );
PRECACHE_REGISTER( npc_chaser );

IMPLEMENT_INTENTION_INTERFACE( CChaser, CChaserChase )

CChaser::CChaser()
{
	ALLOCATE_INTENTION_INTERFACE( CChaser );
	m_pLocomotor = new CChaserLocomotion( this );
}

CChaser::~CChaser()
{
	DEALLOCATE_INTENTION_INTERFACE;
	delete m_pLocomotor;
}

void CChaser::Precache()
{
	BaseClass::Precache();
	PrecacheModel( CHASER_MODEL );
	PrecacheModel( SPRITE_MATERIAL );
	PrecacheScriptSound( "Djinn.General" );
	PrecacheScriptSound( "Djinn.Death" );
	PrecacheScriptSound( "Djinn.Curse" );
	PrecacheScriptSound( "Djinn.Lightning" );
}

void CChaser::Spawn()
{
	Precache();

	SetHealth( CHASER_HEALTH );	// before the base Spawn, which copies it to the max health
	BaseClass::Spawn();

	SetModel( CHASER_MODEL );
	SetBloodColor( BLOOD_COLOR_RED );
	SetSize( GetBodyInterface()->GetHullMins(), GetBodyInterface()->GetHullMaxs() );

	// Hide the model (it still networks, which the parented sprite needs) and show the picture.
	SetRenderMode( kRenderNone );
	if ( CSprite *pSprite = CSprite::SpriteCreate( SPRITE_MATERIAL, GetAbsOrigin(), false ) )
	{
		pSprite->SetParent( this );
		pSprite->SetLocalOrigin( Vector( 0, 0, SPRITE_HEIGHT ) );
		pSprite->SetScale( SPRITE_SCALE );
		pSprite->SetTransparency( kRenderTransAlpha, 255, 255, 255, 255, kRenderFxNone );
		pSprite->TurnOn();
		m_hSprite = pSprite;
	}

	// Announced to the whole map, then lightning.
	m_flLightningTime = gpGlobals->curtime + Announcer_Play( "Djinn.Curse" );
}

void CChaser::Update()
{
	BaseClass::Update();

	UpdateAnimation();
	KillTouchingPlayers();

	if ( m_flLightningTime > 0.0f && gpGlobals->curtime >= m_flLightningTime )
	{
		Announcer_Play( "Djinn.Lightning" );
		m_flLightningTime = 0.0f;
	}
}

void CChaser::OnNewTarget()
{
	if ( gpGlobals->curtime < m_flVoiceDoneTime )
		return;

	float flDuration = 0.0f;
	EmitSound( "Djinn.General", 0.0f, &flDuration );
	m_flVoiceDoneTime = gpGlobals->curtime + flDuration;
}

void CChaser::UpdateAnimation()
{
	const Activity desired = ( m_pLocomotor->GetGroundSpeed() > 10.0f ) ? ACT_RUN : ACT_IDLE;
	if ( desired != m_currentActivity )
	{
		const int iSequence = SelectWeightedSequence( desired );
		if ( iSequence != ACTIVITY_NOT_AVAILABLE )
			ResetSequence( iSequence );
		m_currentActivity = desired;
	}

	StudioFrameAdvance();
}

void CChaser::KillTouchingPlayers()
{
	const Vector vecTouch( TOUCH_DISTANCE, TOUCH_DISTANCE, TOUCH_DISTANCE );
	const Vector vecMins = GetAbsOrigin() + WorldAlignMins() - vecTouch;
	const Vector vecMaxs = GetAbsOrigin() + WorldAlignMaxs() + vecTouch;

	CBaseEntity *pThrower = m_hThrower.Get();
	CBaseEntity *pAttacker = ( pThrower && pThrower->IsPlayer() ) ? pThrower : this;

	for ( int i = 1; i <= gpGlobals->maxClients; ++i )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsObserver() )
			continue;

		const Vector vecOrigin = pPlayer->GetAbsOrigin();
		if ( !IsBoxIntersectingBox( vecMins, vecMaxs, vecOrigin + pPlayer->WorldAlignMins(), vecOrigin + pPlayer->WorldAlignMaxs() ) )
			continue;

		Vector vecDir = pPlayer->WorldSpaceCenter() - WorldSpaceCenter();
		VectorNormalize( vecDir );

		CTakeDamageInfo info( this, pAttacker, KILL_DAMAGE, DMG_SLASH );
		CalculateMeleeDamageForce( &info, vecDir, pPlayer->WorldSpaceCenter() );
		pPlayer->TakeDamage( info );
	}
}

void CChaser::Event_Killed( const CTakeDamageInfo &info )
{
	BaseClass::Event_Killed( info );

	// From where it died, not from us, so removing us doesn't cut it off.
	CPASAttenuationFilter filter( this, "Djinn.Death" );
	EmitSound( filter, 0, "Djinn.Death", &GetAbsOrigin() );

	// No ragdoll: it would be the hidden zombie model.
	UTIL_Remove( this );
}

void CChaser::UpdateOnRemove()
{
	if ( m_hSprite )
		UTIL_Remove( m_hSprite );

	BaseClass::UpdateOnRemove();
}

//-----------------------------------------------------------------------------
// npc_chaser_grenade
//-----------------------------------------------------------------------------
LINK_ENTITY_TO_CLASS( npc_chaser_grenade, CChaserGrenade );

BEGIN_DATADESC( CChaserGrenade )
	DEFINE_THINKFUNC( DelayThink ),
END_DATADESC()

void CChaserGrenade::Spawn()
{
	Precache();

	SetModel( GRENADE_MODEL );

	m_takedamage = DAMAGE_NO;

	SetSize( -Vector( 4, 4, 4 ), Vector( 4, 4, 4 ) );
	SetCollisionGroup( COLLISION_GROUP_WEAPON );
	CreateVPhysics();

	AddSolidFlags( FSOLID_NOT_STANDABLE );

	BaseClass::Spawn();
}

void CChaserGrenade::Precache()
{
	PrecacheModel( GRENADE_MODEL );
	UTIL_PrecacheOther( "npc_chaser" );

	BaseClass::Precache();
}

bool CChaserGrenade::CreateVPhysics()
{
	VPhysicsInitNormal( SOLID_BBOX, 0, false );
	return true;
}

void CChaserGrenade::SetTimer( float flDetonateDelay )
{
	m_flDetonateTime = gpGlobals->curtime + flDetonateDelay;
	SetThink( &CChaserGrenade::DelayThink );
	SetNextThink( gpGlobals->curtime );
}

void CChaserGrenade::SetVelocity( const Vector &vecVelocity, const AngularImpulse &angVelocity )
{
	if ( IPhysicsObject *pPhysicsObject = VPhysicsGetObject() )
		pPhysicsObject->AddVelocity( &vecVelocity, &angVelocity );
}

void CChaserGrenade::DelayThink()
{
	if ( gpGlobals->curtime > m_flDetonateTime )
	{
		Detonate();
		return;
	}

	SetNextThink( gpGlobals->curtime + 0.1f );
}

Vector CChaserGrenade::FindSpawnSpot( const Vector &vecHullMins, const Vector &vecHullMaxs ) const
{
	const Vector vecOrigin = GetAbsOrigin();

	// Try under the grenade first, then rings further out, so a grenade that lands
	// against a wall doesn't put the chaser's hull inside it.
	constexpr float RING_STEP = 16.0f;
	constexpr int NUM_RINGS = 6;
	constexpr int POINTS_PER_RING = 8;

	for ( int ring = 0; ring <= NUM_RINGS; ++ring )
	{
		const int numPoints = ( ring == 0 ) ? 1 : POINTS_PER_RING;
		for ( int i = 0; i < numPoints; ++i )
		{
			const float flYaw = 2.0f * M_PI_F * i / numPoints;
			const Vector vecStart = vecOrigin + Vector( cosf( flYaw ), sinf( flYaw ), 0.0f ) * ( ring * RING_STEP ) + Vector( 0, 0, 8 );

			// Don't pick a spot on the other side of a wall.
			trace_t trLine;
			UTIL_TraceLine( vecOrigin, vecStart, MASK_NPCSOLID, this, COLLISION_GROUP_NONE, &trLine );
			if ( trLine.fraction < 1.0f )
				continue;

			// Stand it on the floor under that spot, if its hull fits there.
			trace_t tr;
			UTIL_TraceHull( vecStart, vecStart - Vector( 0, 0, 256 ), vecHullMins, vecHullMaxs, MASK_NPCSOLID, this, COLLISION_GROUP_NONE, &tr );
			if ( !tr.startsolid && !tr.allsolid )
				return tr.endpos;
		}
	}

	// Nothing clear nearby: use the closest walkable nav area.
	if ( CNavArea *pArea = TheNavMesh->GetNearestNavArea( vecOrigin, false, 512.0f, true ) )
		return pArea->GetCenter();

	return vecOrigin;
}

void CChaserGrenade::Detonate()
{
	SetThink( nullptr );

	auto *pChaser = static_cast<CChaser *>( CreateEntityByName( "npc_chaser" ) );
	if ( pChaser )
	{
		pChaser->SetAbsOrigin( FindSpawnSpot( pChaser->GetBodyInterface()->GetHullMins(), pChaser->GetBodyInterface()->GetHullMaxs() ) );
		pChaser->SetAbsAngles( QAngle( 0, GetAbsAngles().y, 0 ) );
		pChaser->SetThrower( GetThrower() );
		DispatchSpawn( pChaser );
	}

	UTIL_Remove( this );
}

CBaseGrenade *ChaserGrenade_Create( const Vector &vecPos, const QAngle &angles, const Vector &vecVelocity,
                                    const AngularImpulse &angVelocity, CBaseEntity *pOwner )
{
	auto *pGrenade = static_cast<CChaserGrenade *>( CBaseEntity::Create( "npc_chaser_grenade", vecPos, angles, nullptr ) );

	pGrenade->SetTimer( FUSE_TIME );
	pGrenade->SetVelocity( vecVelocity, angVelocity );
	pGrenade->SetThrower( ToBaseCombatCharacter( pOwner ) );

	return pGrenade;
}
