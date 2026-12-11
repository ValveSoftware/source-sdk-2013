/**
 * @file c_hl2mp_psychosis.cpp
 * @brief Client side of the psychosis grenade. Once the server sends the
 * "Psychosis" message, the player hallucinates until the map changes:
 * - Every few seconds an HL2 model appears near them. It stands and stares,
 *   charges at them, runs out from around a corner, or runs across their view,
 *   then vanishes.
 * - Every few seconds they hear something that isn't there: gunfire (sometimes
 *   with bullets landing close by), a reload, a grenade bouncing toward them,
 *   footsteps running up behind them, someone landing nearby, a voice, or
 *   lightning.
 * - The edges of their screen have a slight green tint.
 * It all happens on this client only, so nobody else sees or hears it.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_psychosis.h"
#include "c_baseanimating.h"
#include "c_recipientfilter.h"
#include "engine/IEngineSound.h"
#include "hud_macros.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "view.h"
#include <vgui/ISurface.h>
#include <vgui_controls/Panel.h>

#include <algorithm>
#include <iterator>
#include <vector>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using HL2MPPsychosis::Gait;
using HL2MPPsychosis::PhantomType;

namespace
{
	/// Seconds from being hit to the first hallucination, and between hallucinations after that.
	constexpr float FIRST_DELAY_MIN = 2.0f;
	constexpr float FIRST_DELAY_MAX = 4.0f;
	constexpr float INTERVAL_MIN = 4.0f;
	constexpr float INTERVAL_MAX = 8.0f;

	/// The same for sounds.
	constexpr float SOUND_FIRST_DELAY_MIN = 4.0f;
	constexpr float SOUND_FIRST_DELAY_MAX = 7.0f;
	constexpr float SOUND_INTERVAL_MIN = 5.0f;
	constexpr float SOUND_INTERVAL_MAX = 12.0f;

	/// Seconds a standing phantom stays. Moving ones stay until they arrive, or this long at most.
	constexpr float STAND_LIFETIME_MIN = 2.0f;
	constexpr float STAND_LIFETIME_MAX = 4.0f;
	constexpr float MOVING_LIFETIME_MAX = 8.0f;

	/// How far away phantoms appear (moving ones further, to have room to move), and how
	/// far to the side of where you're looking (degrees).
	constexpr float STAND_DISTANCE_MIN = 120.0f;
	constexpr float STAND_DISTANCE_MAX = 400.0f;
	constexpr float MOVE_DISTANCE_MIN = 250.0f;
	constexpr float MOVE_DISTANCE_MAX = 600.0f;
	constexpr float MAX_YAW_OFFSET = 40.0f;

	/// Spots closer than this (because a wall was in the way) are skipped.
	constexpr float DISTANCE_TOO_CLOSE = 80.0f;

	/// Spot-finding tries per hallucination before giving up until the next one.
	constexpr int PLACE_ATTEMPTS = 6;

	/// A charging phantom vanishes when it gets this close.
	constexpr float VANISH_DISTANCE = 48.0f;

	// Green tint at the screen edges while in psychosis.
	const Color TINT_COLOR( 40, 255, 60, 255 );
	constexpr int TINT_ALPHA = 22;				///< At the very edge; fades to nothing inward.
	constexpr float TINT_DEPTH = 0.15f;			///< How far in it reaches, as a fraction of screen height.

	/// A phantom running across your view covers up to twice this, and at least the minimum.
	constexpr float RUN_PAST_HALF_LENGTH = 250.0f;
	constexpr float RUN_PAST_MIN_LENGTH = 200.0f;

	/// How far to the side of a visible spot to look for a hidden one to run out from.
	constexpr float CORNER_SEARCH_DISTANCE = 256.0f;
	constexpr float CORNER_SEARCH_STEP = 16.0f;

	/// Phantoms move at least this fast (slow walk animations play faster), and props glide at this speed.
	constexpr float MIN_MOVE_SPEED = 60.0f;
	constexpr float PROP_MOVE_SPEED = 150.0f;

	/// Highest step a phantom walks up.
	constexpr float STEP_HEIGHT = 18.0f;

	/// Chance a phantom makes its sound when it appears.
	constexpr float PHANTOM_SOUND_CHANCE = 0.6f;

	/// Room a phantom needs: a standing player's box.
	const Vector HULL_MINS( -16, -16, 0 );
	const Vector HULL_MAXS( 16, 16, 72 );

	enum class Behavior
	{
		Stand,		///< Stands and stares.
		Charge,		///< Runs straight at you and vanishes just before reaching you.
		Corner,		///< Runs out from behind a wall into view, then at you.
		RunPast,	///< Runs across your view and vanishes.
	};

	void __MsgFunc_Psychosis( bf_read &msg );
	void __MsgFunc_PsychosisCure( bf_read &msg );

	Vector PointAround( const Vector &vecCenter, float flYaw, float flDistance )
	{
		Vector vecDir;
		AngleVectors( QAngle( 0, flYaw, 0 ), &vecDir );
		return vecCenter + vecDir * flDistance;
	}

	template <typename T, size_t N>
	const T &RandomElement( const T ( &items )[N] )
	{
		return items[RandomInt( 0, N - 1 )];
	}

	class CPsychosisSystem : public CAutoGameSystemPerFrame
	{
	public:
		CPsychosisSystem() : CAutoGameSystemPerFrame( "CPsychosisSystem" ) {}

		bool Init() override
		{
			HOOK_MESSAGE( Psychosis );
			HOOK_MESSAGE( PsychosisCure );
			return true;
		}

		void LevelShutdownPreEntity() override
		{
			Stop();
		}

		void Shutdown() override
		{
			RemoveAll();
		}

		void Update( float frametime ) override;

		bool IsActive() const { return m_bActive; }

		void Start()
		{
			if ( m_bActive )
				return;

			m_bActive = true;
			m_flNextSpawn = gpGlobals->curtime + RandomFloat( FIRST_DELAY_MIN, FIRST_DELAY_MAX );
			m_flNextSound = gpGlobals->curtime + RandomFloat( SOUND_FIRST_DELAY_MIN, SOUND_FIRST_DELAY_MAX );
		}

		/// Ends the hallucinations (map change, or the round ending).
		void Stop()
		{
			RemoveAll();
			m_Sounds.clear();
			m_bActive = false;
		}

	private:
		struct Phantom
		{
			C_BaseAnimating *pModel;
			float flRemoveTime;
			float flSpeed;					///< 0 for standing phantoms.
			std::vector<Vector> waypoints;	///< Walked in order.
			size_t iWaypoint;
			bool bChargeAtEnd;				///< After the waypoints, run at the player.
		};

		struct QueuedSound
		{
			float flTime;
			const char *pszSound;
			Vector vecPos;
			float flVolume;
			soundlevel_t soundLevel;
		};

		// Phantoms
		void Spawn();
		bool FindSpot( Vector &vecSpot, float flMinDistance, float flMaxDistance ) const;
		bool PlanCorner( Vector &vecStart, std::vector<Vector> &waypoints ) const;
		bool PlanRunPast( Vector &vecStart, std::vector<Vector> &waypoints ) const;
		bool Move( Phantom &phantom, float frametime ) const;
		void RemoveAll();

		// Sounds
		void PlayFakeSound();
		void QueueSound( float flDelay, const char *pszSound, const Vector &vecPos, float flVolume, soundlevel_t soundLevel );

		bool m_bActive = false;
		float m_flNextSpawn = 0.0f;
		float m_flNextSound = 0.0f;
		std::vector<Phantom> m_Phantoms;
		std::vector<QueuedSound> m_Sounds;
	};

	CPsychosisSystem g_PsychosisSystem;

	void __MsgFunc_Psychosis( bf_read &msg )
	{
		g_PsychosisSystem.Start();
	}

	void __MsgFunc_PsychosisCure( bf_read &msg )
	{
		g_PsychosisSystem.Stop();
	}

	//-------------------------------------------------------------------------
	// World checks. Phantoms only care about the world, not players or props.
	//-------------------------------------------------------------------------

	/// Moves vecSpot down onto the floor below it (or up a step). False if there's no floor there.
	bool DropToFloor( Vector &vecSpot )
	{
		CTraceFilterWorldOnly filter;
		trace_t tr;
		UTIL_TraceHull( vecSpot + Vector( 0, 0, STEP_HEIGHT ), vecSpot - Vector( 0, 0, 64 ), HULL_MINS, Vector( HULL_MAXS.x, HULL_MAXS.y, 16 ), MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
		if ( tr.startsolid || tr.fraction == 1.0f )
			return false;

		vecSpot = tr.endpos;
		return true;
	}

	/// True if a phantom can travel in a straight line from one floor spot to another without hitting a wall.
	bool IsPathClear( const Vector &vecFrom, const Vector &vecTo )
	{
		const Vector vecStep( 0, 0, STEP_HEIGHT );
		CTraceFilterWorldOnly filter;
		trace_t tr;
		UTIL_TraceHull( vecFrom + vecStep, vecTo + vecStep, HULL_MINS, HULL_MAXS - vecStep, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
		return !tr.startsolid && tr.fraction == 1.0f;
	}

	/// True if any part of a phantom standing at vecSpot can be seen from the eyes.
	bool CanSee( const Vector &vecSpot )
	{
		CTraceFilterWorldOnly filter;
		for ( const float flHeight : { 16.0f, 40.0f, 64.0f } )
		{
			trace_t tr;
			UTIL_TraceLine( MainViewOrigin(), vecSpot + Vector( 0, 0, flHeight ), MASK_SOLID_BRUSHONLY, &filter, &tr );
			if ( tr.fraction == 1.0f )
				return true;
		}
		return false;
	}

	//-------------------------------------------------------------------------
	// Phantoms
	//-------------------------------------------------------------------------

	void CPsychosisSystem::Update( float frametime )
	{
		for ( auto it = m_Phantoms.begin(); it != m_Phantoms.end(); )
		{
			const bool bKeep = gpGlobals->curtime < it->flRemoveTime && ( it->flSpeed == 0.0f || Move( *it, frametime ) );
			if ( bKeep )
			{
				++it;
				continue;
			}

			it->pModel->Release();
			it = m_Phantoms.erase( it );
		}

		for ( auto it = m_Sounds.begin(); it != m_Sounds.end(); )
		{
			if ( gpGlobals->curtime < it->flTime )
			{
				++it;
				continue;
			}

			if ( it->soundLevel == SNDLVL_NONE )
			{
				enginesound->EmitAmbientSound( it->pszSound, it->flVolume );
			}
			else
			{
				CLocalPlayerFilter filter;
				enginesound->EmitSound( filter, SOUND_FROM_WORLD, CHAN_AUTO, it->pszSound, it->flVolume, it->soundLevel, 0, PITCH_NORM, 0, &it->vecPos );
			}
			it = m_Sounds.erase( it );
		}

		if ( !m_bActive )
			return;

		if ( gpGlobals->curtime >= m_flNextSpawn )
		{
			Spawn();
			m_flNextSpawn = gpGlobals->curtime + RandomFloat( INTERVAL_MIN, INTERVAL_MAX );
		}

		if ( gpGlobals->curtime >= m_flNextSound )
		{
			PlayFakeSound();
			m_flNextSound = gpGlobals->curtime + RandomFloat( SOUND_INTERVAL_MIN, SOUND_INTERVAL_MAX );
		}
	}

	// Picks a floor spot somewhere in front of the view with room for a person.
	bool CPsychosisSystem::FindSpot( Vector &vecSpot, float flMinDistance, float flMaxDistance ) const
	{
		const Vector &vecEye = MainViewOrigin();
		const Vector vecSmall( 16, 16, 16 );
		CTraceFilterWorldOnly filter;

		for ( int i = 0; i < PLACE_ATTEMPTS; ++i )
		{
			const float flYaw = MainViewAngles()[YAW] + RandomFloat( -MAX_YAW_OFFSET, MAX_YAW_OFFSET );

			// Go out from the eyes until a wall, then drop to the floor.
			trace_t tr;
			UTIL_TraceHull( vecEye, PointAround( vecEye, flYaw, RandomFloat( flMinDistance, flMaxDistance ) ), -vecSmall, vecSmall, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
			if ( tr.startsolid || ( tr.endpos - vecEye ).Length2D() < DISTANCE_TOO_CLOSE )
				continue;

			const Vector vecOut = tr.endpos;
			UTIL_TraceHull( vecOut, vecOut - Vector( 0, 0, 512 ), Vector( -16, -16, 0 ), Vector( 16, 16, 16 ), MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
			if ( tr.startsolid || tr.fraction == 1.0f )
				continue;

			// Make sure a whole person fits there.
			const Vector vecFloor = tr.endpos + Vector( 0, 0, 1 );
			UTIL_TraceHull( vecFloor, vecFloor, HULL_MINS, HULL_MAXS, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
			if ( tr.startsolid )
				continue;

			vecSpot = vecFloor;
			return true;
		}
		return false;
	}

	// Finds a visible spot, then a hidden one beside it (behind a wall or doorway edge) that the
	// phantom can run out from. The phantom starts hidden, runs to the visible spot, then at you.
	bool CPsychosisSystem::PlanCorner( Vector &vecStart, std::vector<Vector> &waypoints ) const
	{
		Vector vecOut;
		if ( !FindSpot( vecOut, MOVE_DISTANCE_MIN, MOVE_DISTANCE_MAX ) )
			return false;

		// Search sideways, and sideways-and-away, on a random side first.
		const float flViewYaw = MainViewAngles()[YAW];
		const float flSide = RandomInt( 0, 1 ) ? 1.0f : -1.0f;
		for ( const float flTurn : { 90.0f * flSide, -90.0f * flSide, 45.0f * flSide, -45.0f * flSide } )
		{
			Vector vecDir;
			AngleVectors( QAngle( 0, flViewYaw + flTurn, 0 ), &vecDir );

			Vector vecPrev = vecOut;
			for ( float flDist = CORNER_SEARCH_STEP; flDist <= CORNER_SEARCH_DISTANCE; flDist += CORNER_SEARCH_STEP )
			{
				Vector vecTry = vecOut + vecDir * flDist;
				if ( !IsPathClear( vecPrev, vecTry ) || !DropToFloor( vecTry ) )
					break;

				if ( !CanSee( vecTry ) )
				{
					vecStart = vecTry;
					waypoints.assign( { vecOut } );
					return true;
				}
				vecPrev = vecTry;
			}
		}
		return false;
	}

	// Finds a line across the view, clipped by walls, for the phantom to run along.
	bool CPsychosisSystem::PlanRunPast( Vector &vecStart, std::vector<Vector> &waypoints ) const
	{
		Vector vecMid;
		if ( !FindSpot( vecMid, MOVE_DISTANCE_MIN, MOVE_DISTANCE_MAX ) )
			return false;

		Vector vecRight;
		AngleVectors( QAngle( 0, MainViewAngles()[YAW], 0 ), nullptr, &vecRight, nullptr );
		if ( RandomInt( 0, 1 ) )
			vecRight = -vecRight;

		// Go as far as the walls allow each way.
		const Vector vecStep( 0, 0, STEP_HEIGHT );
		CTraceFilterWorldOnly filter;
		Vector vecEnds[2];
		for ( int i = 0; i < 2; ++i )
		{
			const Vector vecDir = i == 0 ? -vecRight : vecRight;
			trace_t tr;
			UTIL_TraceHull( vecMid + vecStep, vecMid + vecStep + vecDir * RUN_PAST_HALF_LENGTH, HULL_MINS, HULL_MAXS - vecStep, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
			if ( tr.startsolid )
				return false;

			vecEnds[i] = tr.endpos - vecStep;
			if ( !DropToFloor( vecEnds[i] ) )
				return false;
		}

		if ( ( vecEnds[1] - vecEnds[0] ).Length2D() < RUN_PAST_MIN_LENGTH )
			return false;

		vecStart = vecEnds[0];
		waypoints.assign( { vecEnds[1] } );
		return true;
	}

	// Moves a phantom along its path for one frame. Returns false when it should vanish:
	// it reached the player or the end of its path, or ran into a wall or off a ledge.
	bool CPsychosisSystem::Move( Phantom &phantom, float frametime ) const
	{
		Vector vecPos = phantom.pModel->GetAbsOrigin();

		const bool bOnPath = phantom.iWaypoint < phantom.waypoints.size();
		Vector vecTarget;
		if ( bOnPath )
		{
			vecTarget = phantom.waypoints[phantom.iWaypoint];
		}
		else if ( phantom.bChargeAtEnd && C_BasePlayer::GetLocalPlayer() )
		{
			vecTarget = C_BasePlayer::GetLocalPlayer()->GetAbsOrigin();
		}
		else
		{
			return false;
		}

		Vector vecDelta = vecTarget - vecPos;
		vecDelta.z = 0.0f;
		const float flDistance = vecDelta.NormalizeInPlace();
		if ( !bOnPath && flDistance < VANISH_DISTANCE )
			return false;

		const float flStep = phantom.flSpeed * frametime;
		Vector vecNext = vecPos;
		if ( bOnPath && flDistance <= flStep )
		{
			vecNext.x = vecTarget.x;
			vecNext.y = vecTarget.y;
			++phantom.iWaypoint;
		}
		else
		{
			vecNext += vecDelta * flStep;
		}

		if ( !IsPathClear( vecPos, vecNext ) || !DropToFloor( vecNext ) )
			return false;

		phantom.pModel->SetAbsOrigin( vecNext );
		if ( flDistance > 1.0f )
		{
			QAngle angFace;
			VectorAngles( vecDelta, angFace );
			phantom.pModel->SetAbsAngles( QAngle( 0, angFace[YAW], 0 ) );
		}
		return true;
	}

	// Picks the phantom's animation. NPC models have NPC activities. HL2MP's soldier, police, and
	// citizen models only have the deathmatch player animations, so those use the empty-handed ones.
	int FindSequence( C_BaseAnimating *pModel, const PhantomType &type, bool bMoving )
	{
		if ( bMoving && type.pszMoveSequence )
		{
			const int iSequence = pModel->LookupSequence( type.pszMoveSequence );
			if ( iSequence >= 0 )
				return iSequence;
		}

		struct Choice
		{
			Activity npcActivity;
			Activity playerActivity;
			const char *pszPlayerSequence;
		};
		static constexpr Choice IDLE = { ACT_IDLE, ACT_HL2MP_IDLE, "idle_melee" };
		static constexpr Choice RUN = { ACT_RUN, ACT_HL2MP_RUN, "run_melee" };
		static constexpr Choice WALK = { ACT_WALK, ACT_HL2MP_RUN, "run_melee" };	// Players have no walk.

		const Choice &choice = !bMoving ? IDLE : type.gait == Gait::Run ? RUN : WALK;
		int iSequence = pModel->SelectWeightedSequence( choice.npcActivity );
		if ( iSequence < 0 )
			iSequence = pModel->SelectWeightedSequence( choice.playerActivity );
		if ( iSequence < 0 )
			iSequence = pModel->LookupSequence( choice.pszPlayerSequence );
		return std::max( iSequence, 0 );
	}

	void CPsychosisSystem::Spawn()
	{
		const PhantomType &type = RandomElement( HL2MPPsychosis::PHANTOMS );

		// Props can only stand or glide straight at you.
		Behavior behavior = Behavior::Stand;
		if ( type.gait == Gait::None )
		{
			behavior = RandomInt( 0, 1 ) ? Behavior::Stand : Behavior::Charge;
		}
		else
		{
			const int iRoll = RandomInt( 0, 99 );
			behavior = iRoll < 25 ? Behavior::Stand : iRoll < 50 ? Behavior::Charge : iRoll < 80 ? Behavior::Corner : Behavior::RunPast;
		}

		Vector vecStart;
		std::vector<Vector> waypoints;
		if ( behavior == Behavior::Corner && !PlanCorner( vecStart, waypoints ) )
			behavior = Behavior::Charge;
		if ( behavior == Behavior::RunPast && !PlanRunPast( vecStart, waypoints ) )
			behavior = Behavior::Charge;
		if ( behavior == Behavior::Charge && !FindSpot( vecStart, MOVE_DISTANCE_MIN, MOVE_DISTANCE_MAX ) )
			return;
		if ( behavior == Behavior::Stand && !FindSpot( vecStart, STAND_DISTANCE_MIN, STAND_DISTANCE_MAX ) )
			return;

		auto *pModel = new C_BaseAnimating;
		if ( !pModel->InitializeAsClientEntity( type.pszModel, RENDER_GROUP_OPAQUE_ENTITY ) )
		{
			pModel->Release();
			return;
		}

		// Face where it's headed, or the player if it isn't going anywhere first.
		const Vector vecFaceTarget = waypoints.empty() ? MainViewOrigin() : waypoints.front();
		QAngle angFace;
		VectorAngles( vecFaceTarget - vecStart, angFace );
		pModel->SetAbsOrigin( vecStart );
		pModel->SetAbsAngles( QAngle( 0, angFace[YAW], 0 ) );

		const bool bMoving = behavior != Behavior::Stand;
		const int iSequence = FindSequence( pModel, type, bMoving );
		pModel->SetSequence( iSequence );
		pModel->SetCycle( RandomFloat() );

		// Move at the animation's own speed so the feet don't slide, sped up if that's too slow.
		float flSpeed = 0.0f;
		float flPlaybackRate = 1.0f;
		if ( bMoving )
		{
			const float flGroundSpeed = type.gait == Gait::None ? 0.0f : pModel->GetSequenceGroundSpeed( iSequence );
			if ( flGroundSpeed > 1.0f )
			{
				flPlaybackRate = std::max( 1.0f, MIN_MOVE_SPEED / flGroundSpeed );
				flSpeed = flGroundSpeed * flPlaybackRate;
			}
			else
			{
				flSpeed = PROP_MOVE_SPEED;
			}
		}
		pModel->SetPlaybackRate( flPlaybackRate );
		pModel->ForceClientSideAnimationOn();
		pModel->UpdateVisibility();

		const float flLifetime = bMoving ? MOVING_LIFETIME_MAX : RandomFloat( STAND_LIFETIME_MIN, STAND_LIFETIME_MAX );
		m_Phantoms.push_back( { pModel, gpGlobals->curtime + flLifetime, flSpeed, std::move( waypoints ), 0, behavior != Behavior::RunPast } );

		// Some phantoms make their sound when they appear.
		const auto itSoundsEnd = std::find( std::begin( type.sounds ), std::end( type.sounds ), nullptr );
		const int nSounds = itSoundsEnd - std::begin( type.sounds );
		if ( nSounds > 0 && RandomFloat() < PHANTOM_SOUND_CHANCE )
			QueueSound( 0.0f, type.sounds[RandomInt( 0, nSounds - 1 )], vecStart + Vector( 0, 0, 48 ), 1.0f, SNDLVL_80dB );
	}

	void CPsychosisSystem::RemoveAll()
	{
		for ( const Phantom &phantom : m_Phantoms )
			phantom.pModel->Release();
		m_Phantoms.clear();
	}

	//-------------------------------------------------------------------------
	// Sounds
	//-------------------------------------------------------------------------

	void CPsychosisSystem::QueueSound( float flDelay, const char *pszSound, const Vector &vecPos, float flVolume, soundlevel_t soundLevel )
	{
		m_Sounds.push_back( { gpGlobals->curtime + flDelay, pszSound, vecPos, flVolume, soundLevel } );
	}

	void CPsychosisSystem::PlayFakeSound()
	{
		C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
		if ( !pPlayer )
			return;

		const Vector &vecEars = MainViewOrigin();
		const Vector vecFeet = pPlayer->GetAbsOrigin();
		const float flViewYaw = MainViewAngles()[YAW];
		const float flBehindYaw = flViewYaw + 180.0f + RandomFloat( -50.0f, 50.0f );

		switch ( RandomInt( 0, 6 ) )
		{
		case 0:
		{
			// Gunfire somewhere around you, sometimes with bullets landing close by.
			const HL2MPPsychosis::FakeGun &gun = RandomElement( HL2MPPsychosis::FAKE_GUNS );
			const Vector vecGun = PointAround( vecEars, RandomFloat( 0.0f, 360.0f ), RandomFloat( 500.0f, 1500.0f ) );
			const int nShots = RandomInt( gun.nMinShots, gun.nMaxShots );
			const bool bAtYou = RandomInt( 0, 1 ) == 1;
			for ( int i = 0; i < nShots; ++i )
			{
				const float flTime = i * gun.flInterval;
				QueueSound( flTime, gun.pszShot, vecGun, RandomFloat( 0.7f, 1.0f ), SNDLVL_GUNFIRE );
				if ( bAtYou )
				{
					const Vector vecHit = PointAround( vecEars, RandomFloat( 0.0f, 360.0f ), RandomFloat( 30.0f, 120.0f ) ) + Vector( 0, 0, RandomFloat( -50.0f, 20.0f ) );
					QueueSound( flTime + 0.05f, RandomElement( HL2MPPsychosis::FAKE_IMPACTS ), vecHit, 0.8f, SNDLVL_75dB );
				}
			}
			break;
		}
		case 1:
			// Someone reloading nearby, out of sight.
			QueueSound( 0.0f, RandomElement( HL2MPPsychosis::FAKE_RELOADS ), PointAround( vecEars, flBehindYaw, RandomFloat( 150.0f, 400.0f ) ), 0.8f, SNDLVL_70dB );
			break;
		case 2:
		{
			// A grenade bounces toward you, then ticks. It never goes off.
			const float flYaw = RandomFloat( 0.0f, 360.0f );
			const float flBounceDistances[] = { 300.0f, 200.0f, 120.0f };
			const float flBounceTimes[] = { 0.0f, 0.45f, 0.8f };
			for ( int i = 0; i < 3; ++i )
				QueueSound( flBounceTimes[i], RandomElement( HL2MPPsychosis::FAKE_GRENADE_BOUNCES ), PointAround( vecFeet, flYaw, flBounceDistances[i] ), 0.9f, SNDLVL_75dB );

			const Vector vecRest = PointAround( vecFeet, flYaw, 100.0f );
			for ( const float flTime : { 1.2f, 1.7f, 2.1f } )
				QueueSound( flTime, HL2MPPsychosis::FAKE_GRENADE_TICK, vecRest, 0.8f, SNDLVL_75dB );
			break;
		}
		case 3:
		{
			// Footsteps running up behind you.
			constexpr int STEPS = 7;
			for ( int i = 0; i < STEPS; ++i )
			{
				const float flFraction = i / float( STEPS - 1 );
				QueueSound( i * 0.28f, RandomElement( HL2MPPsychosis::FAKE_FOOTSTEPS ), PointAround( vecFeet, flBehindYaw, Lerp( flFraction, 400.0f, 50.0f ) ), Lerp( flFraction, 0.5f, 0.9f ), SNDLVL_75dB );
			}
			break;
		}
		case 4:
		{
			// Someone landing from a jump nearby, out of sight.
			const Vector vecLand = PointAround( vecFeet, flBehindYaw, RandomFloat( 100.0f, 250.0f ) );
			QueueSound( 0.0f, RandomElement( HL2MPPsychosis::FAKE_FOOTSTEPS ), vecLand, 1.0f, SNDLVL_80dB );
			QueueSound( 0.06f, RandomElement( HL2MPPsychosis::FAKE_FOOTSTEPS ), vecLand, 1.0f, SNDLVL_80dB );
			break;
		}
		case 5:
			// A voice from somewhere out of sight.
			QueueSound( 0.0f, RandomElement( HL2MPPsychosis::FAKE_VOICES ), PointAround( vecEars, flViewYaw + RandomFloat( 90.0f, 270.0f ), RandomFloat( 150.0f, 450.0f ) ), RandomFloat( 0.45f, 0.7f ), SNDLVL_75dB );
			break;
		default:
			// The djinn's lightning, non-directional like the real thing.
			QueueSound( 0.0f, HL2MPPsychosis::FAKE_LIGHTNING, vecEars, 0.5f, SNDLVL_NONE );
			break;
		}
	}
}

namespace
{
	/// The green tint at the edges of the screen.
	class CHudPsychosisTint : public CHudElement, public vgui::Panel
	{
		DECLARE_CLASS_SIMPLE( CHudPsychosisTint, vgui::Panel );

	public:
		explicit CHudPsychosisTint( const char *pElementName ) : CHudElement( pElementName ), BaseClass( nullptr, "HudPsychosisTint" )
		{
			SetParent( g_pClientMode->GetViewport() );
			SetPaintBackgroundEnabled( false );
			SetMouseInputEnabled( false );
			SetKeyBoardInputEnabled( false );
		}

		bool ShouldDraw() override
		{
			return CHudElement::ShouldDraw() && g_PsychosisSystem.IsActive();
		}

	protected:
		void OnThink() override
		{
			SetBounds( 0, 0, ScreenWidth(), ScreenHeight() );
		}

		void Paint() override
		{
			const int iWide = GetWide();
			const int iTall = GetTall();
			const int iDepth = static_cast<int>( iTall * TINT_DEPTH );

			vgui::surface()->DrawSetColor( TINT_COLOR );
			vgui::surface()->DrawFilledRectFade( 0, 0, iWide, iDepth, TINT_ALPHA, 0, false );
			vgui::surface()->DrawFilledRectFade( 0, iTall - iDepth, iWide, iTall, 0, TINT_ALPHA, false );
			vgui::surface()->DrawFilledRectFade( 0, 0, iDepth, iTall, TINT_ALPHA, 0, true );
			vgui::surface()->DrawFilledRectFade( iWide - iDepth, 0, iWide, iTall, 0, TINT_ALPHA, true );
		}
	};

	DECLARE_HUDELEMENT( CHudPsychosisTint );
}
