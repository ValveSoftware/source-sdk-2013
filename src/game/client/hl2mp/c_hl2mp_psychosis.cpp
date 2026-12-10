/**
 * @file c_hl2mp_psychosis.cpp
 * @brief Client side of the psychosis grenade. Once the server sends the
 * "Psychosis" message, a random HL2 model appears near the player every few
 * seconds and vanishes a few seconds later, until the map changes. The models
 * are client-only, so nobody else sees them.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_psychosis.h"
#include "c_baseanimating.h"
#include "hud_macros.h"
#include "view.h"

#include <algorithm>
#include <iterator>
#include <vector>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	/// Seconds from being hit to the first hallucination.
	constexpr float FIRST_DELAY_MIN = 2.0f;
	constexpr float FIRST_DELAY_MAX = 4.0f;

	/// Seconds between hallucinations after that.
	constexpr float INTERVAL_MIN = 4.0f;
	constexpr float INTERVAL_MAX = 8.0f;

	/// Seconds each hallucination stays.
	constexpr float LIFETIME_MIN = 2.0f;
	constexpr float LIFETIME_MAX = 4.0f;

	/// How far away they appear, and how far to the side of where you're looking (degrees).
	constexpr float DISTANCE_MIN = 120.0f;
	constexpr float DISTANCE_MAX = 400.0f;
	constexpr float MAX_YAW_OFFSET = 40.0f;

	/// Hallucinations closer than this (because a wall was in the way) are skipped.
	constexpr float DISTANCE_TOO_CLOSE = 80.0f;

	/// Spot-finding tries per hallucination before giving up until the next one.
	constexpr int PLACE_ATTEMPTS = 6;

	/// Room a hallucination needs: a standing player's box.
	const Vector HULL_MINS( -16, -16, 0 );
	const Vector HULL_MAXS( 16, 16, 72 );

	void __MsgFunc_Psychosis( bf_read &msg );

	class CPsychosisSystem : public CAutoGameSystemPerFrame
	{
	public:
		CPsychosisSystem() : CAutoGameSystemPerFrame( "CPsychosisSystem" ) {}

		bool Init() override
		{
			HOOK_MESSAGE( Psychosis );
			return true;
		}

		void LevelShutdownPreEntity() override
		{
			RemoveAll();
			m_bActive = false;
		}

		void Shutdown() override
		{
			RemoveAll();
		}

		void Update( float frametime ) override;

		void Start()
		{
			if ( m_bActive )
				return;

			m_bActive = true;
			m_flNextSpawn = gpGlobals->curtime + RandomFloat( FIRST_DELAY_MIN, FIRST_DELAY_MAX );
		}

	private:
		struct Phantom
		{
			C_BaseAnimating *pModel;
			float flRemoveTime;
		};

		bool FindSpot( Vector &vecSpot ) const;
		void Spawn();
		void RemoveAll();

		bool m_bActive = false;
		float m_flNextSpawn = 0.0f;
		std::vector<Phantom> m_Phantoms;
	};

	CPsychosisSystem g_PsychosisSystem;

	void __MsgFunc_Psychosis( bf_read &msg )
	{
		g_PsychosisSystem.Start();
	}

	void CPsychosisSystem::Update( float frametime )
	{
		for ( auto it = m_Phantoms.begin(); it != m_Phantoms.end(); )
		{
			if ( gpGlobals->curtime >= it->flRemoveTime )
			{
				it->pModel->Release();
				it = m_Phantoms.erase( it );
			}
			else
			{
				++it;
			}
		}

		if ( m_bActive && gpGlobals->curtime >= m_flNextSpawn )
		{
			Spawn();
			m_flNextSpawn = gpGlobals->curtime + RandomFloat( INTERVAL_MIN, INTERVAL_MAX );
		}
	}

	// Picks a floor spot somewhere in front of the view with room for a person.
	bool CPsychosisSystem::FindSpot( Vector &vecSpot ) const
	{
		const Vector &vecEye = MainViewOrigin();
		const Vector vecSmall( 16, 16, 16 );
		CTraceFilterWorldOnly filter;

		for ( int i = 0; i < PLACE_ATTEMPTS; ++i )
		{
			const float flYaw = MainViewAngles()[YAW] + RandomFloat( -MAX_YAW_OFFSET, MAX_YAW_OFFSET );
			Vector vecDir;
			AngleVectors( QAngle( 0, flYaw, 0 ), &vecDir );

			// Go out from the eyes until a wall, then drop to the floor.
			trace_t tr;
			UTIL_TraceHull( vecEye, vecEye + vecDir * RandomFloat( DISTANCE_MIN, DISTANCE_MAX ), -vecSmall, vecSmall, MASK_PLAYERSOLID_BRUSHONLY, &filter, &tr );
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

	void CPsychosisSystem::Spawn()
	{
		Vector vecSpot;
		if ( !FindSpot( vecSpot ) )
			return;

		const char *pszModel = HL2MPPsychosis::MODELS[RandomInt( 0, std::size( HL2MPPsychosis::MODELS ) - 1 )];
		auto *pModel = new C_BaseAnimating;
		if ( !pModel->InitializeAsClientEntity( pszModel, RENDER_GROUP_OPAQUE_ENTITY ) )
		{
			pModel->Release();
			return;
		}

		// Face the player.
		Vector vecToPlayer = MainViewOrigin() - vecSpot;
		QAngle angFace;
		VectorAngles( vecToPlayer, angFace );
		angFace[PITCH] = 0.0f;
		angFace[ROLL] = 0.0f;

		pModel->SetAbsOrigin( vecSpot );
		pModel->SetAbsAngles( angFace );

		// NPC idle if the model has one. HL2MP's soldier, police, and citizen models only
		// have the deathmatch player animations, so those use the empty-handed player idle.
		int iSequence = pModel->SelectWeightedSequence( ACT_IDLE );
		if ( iSequence < 0 )
			iSequence = pModel->LookupSequence( "idle_melee" );
		pModel->SetSequence( std::max( iSequence, 0 ) );
		pModel->SetCycle( RandomFloat() );
		pModel->SetPlaybackRate( 1.0f );
		pModel->ForceClientSideAnimationOn();
		pModel->UpdateVisibility();

		m_Phantoms.push_back( { pModel, gpGlobals->curtime + RandomFloat( LIFETIME_MIN, LIFETIME_MAX ) } );
	}

	void CPsychosisSystem::RemoveAll()
	{
		for ( const Phantom &phantom : m_Phantoms )
			phantom.pModel->Release();
		m_Phantoms.clear();
	}
}
