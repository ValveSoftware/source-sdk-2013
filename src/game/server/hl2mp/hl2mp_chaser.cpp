/**
 * @file hl2mp_chaser.cpp
 * @brief The chaser grenade (npc_chaser_grenade) and the NextBot it lets loose (npc_chaser).
 *
 * The chaser is a NextBot (like Valve's simple_bot) that always runs after the nearest
 * living player, on any team, including whoever threw it. It follows the nav mesh, or
 * runs straight at its target where there's no path. Anyone it touches dies, credited to
 * the thrower. It has 500 health and is removed by round resets like everything else.
 *
 * Uses the HL2 fast zombie's model until it has its own.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_chaser.h"
#include "collisionutils.h"
#include "nav_mesh.h"
#include "NextBotUtil.h"
#include "Path/NextBotChasePath.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	constexpr const char *CHASER_MODEL = "models/zombie/fast.mdl";
	constexpr int CHASER_HEALTH = 500;
	constexpr float RUN_SPEED = 250.0f;			///< Players run at 275 with most weapons out, a bit less with heavy ones.
	constexpr float ACCELERATION = 1500.0f;
	constexpr float RETARGET_INTERVAL = 0.5f;	///< How often it switches to whoever is now nearest.
	constexpr float TOUCH_DISTANCE = 4.0f;		///< Hulls this close count as touching.
	constexpr float KILL_DAMAGE = 10000.0f;

	constexpr const char *GRENADE_MODEL = "models/Weapons/w_grenade.mdl";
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
}

void CChaser::Spawn()
{
	Precache();

	SetHealth( CHASER_HEALTH );	// before the base Spawn, which copies it to the max health
	BaseClass::Spawn();

	SetModel( CHASER_MODEL );
	SetBloodColor( BLOOD_COLOR_RED );
	SetSize( GetBodyInterface()->GetHullMins(), GetBodyInterface()->GetHullMaxs() );
}

void CChaser::Update()
{
	BaseClass::Update();

	UpdateAnimation();
	KillTouchingPlayers();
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

	// The ragdoll removes us once it's made; without one, just go.
	if ( !BecomeRagdoll( info, CalcDamageForceVector( info ) ) )
		UTIL_Remove( this );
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

void CChaserGrenade::Detonate()
{
	SetThink( nullptr );

	auto *pChaser = static_cast<CChaser *>( CreateEntityByName( "npc_chaser" ) );
	if ( pChaser )
	{
		// Stand it on the floor under the grenade, if its hull fits there.
		const Vector vecStart = GetAbsOrigin() + Vector( 0, 0, 8 );
		trace_t tr;
		UTIL_TraceHull( vecStart, vecStart - Vector( 0, 0, 256 ), pChaser->GetBodyInterface()->GetHullMins(), pChaser->GetBodyInterface()->GetHullMaxs(),
			MASK_NPCSOLID, this, COLLISION_GROUP_NONE, &tr );

		pChaser->SetAbsOrigin( tr.startsolid ? GetAbsOrigin() : tr.endpos );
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
