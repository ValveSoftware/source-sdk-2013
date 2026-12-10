/**
 * @file hl2mp_movement.cpp
 * @brief CS:S-style player movement: per-weapon run speed, Shift to walk, CS:S jump. No sprint.
 *        Also leaning (Q/E) and sliding (crouch while running).
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_movement.h"
#include "igamemovement.h"
#include "in_buttons.h"

#ifdef CLIENT_DLL
	#include "c_hl2mp_player.h"
#else
	#include "hl2mp_player.h"
#endif

#include "weapon_hl2mpbase.h"
#include "hl_gamemovement.h"
#include "movevars_shared.h"

#include <algorithm>

#ifdef CLIENT_DLL
	#include "prediction.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

extern ConVar sv_maxspeed;

namespace HL2MPMovement
{
float GetRunSpeed( CBasePlayer *pPlayer )
{
	auto *pWeapon = dynamic_cast<CWeaponHL2MPBase *>( pPlayer->GetActiveWeapon() );
	return pWeapon ? pWeapon->GetHL2MPWpnData().m_flMaxPlayerSpeed : DEFAULT_RUN_SPEED;
}

bool IsWalking( const CBasePlayer *pPlayer )
{
	return ( pPlayer->m_nButtons & IN_SPEED ) != 0;
}

void HandleSpeedChanges( CBasePlayer *pPlayer, CMoveData *mv )
{
	const float flRunSpeed = GetRunSpeed( pPlayer );
	const bool bWalking = ( mv->m_nButtons & IN_SPEED ) != 0;

	mv->m_flClientMaxSpeed = bWalking ? flRunSpeed * WALK_SPEED_MODIFIER : flRunSpeed;
	mv->m_flMaxSpeed = sv_maxspeed.GetFloat();
}

matrix3x4_t LeanTransform( const Vector &origin, float flYaw, float flLeanAngle, float flTiltBack )
{
	matrix3x4_t upright, tilted, fromUpright, rotation;
	AngleMatrix( QAngle( 0.0f, flYaw, 0.0f ), upright );
	AngleMatrix( QAngle( -flTiltBack, flYaw, flLeanAngle ), tilted );
	MatrixInvert( upright, fromUpright );
	ConcatTransforms( tilted, fromUpright, rotation );

	// Pivot around the feet.
	Vector vecRotatedOrigin;
	VectorRotate( origin, rotation, vecRotatedOrigin );
	MatrixSetColumn( origin - vecRotatedOrigin, 3, rotation );
	return rotation;
}

Vector LeanEyeOffset( const Vector &viewOffset, float flYaw, float flLeanAngle )
{
	Vector vecLeaned;
	VectorTransform( viewOffset, LeanTransform( vec3_origin, flYaw, flLeanAngle ), vecLeaned );
	return vecLeaned - viewOffset;
}
}

namespace
{
	/// Half-size of the box swept from the eyes when leaning, so walls stop the camera short of clipping.
	constexpr float LEAN_HULL = 6.0f;

	class CHL2MPGameMovement : public CHL2GameMovement
	{
	public:
		DECLARE_CLASS( CHL2MPGameMovement, CHL2GameMovement );

		void PlayerMove() override;
		void Friction() override;
		void OnLand( float flFallVelocity ) override;

	private:
		CHL2MP_Player *GetHL2MPPlayer() const { return static_cast<CHL2MP_Player *>( player ); }
		void UpdateLean( CHL2MP_Player *pPlayer );
		void UpdateSlide( CHL2MP_Player *pPlayer );
		void TryStartSlide( CHL2MP_Player *pPlayer );
		void PlaySlideSound( CHL2MP_Player *pPlayer, bool bStart );
	};

	void CHL2MPGameMovement::PlayerMove()
	{
		CHL2MP_Player *pPlayer = GetHL2MPPlayer();
		UpdateLean( pPlayer );
		UpdateSlide( pPlayer );
		BaseClass::PlayerMove();
	}

	void CHL2MPGameMovement::UpdateLean( CHL2MP_Player *pPlayer )
	{
		float flTarget = 0.0f;
		if ( pPlayer->IsAlive() && pPlayer->GetMoveType() == MOVETYPE_WALK )
		{
			const bool bLeft = ( mv->m_nButtons & IN_LEANLEFT ) != 0;
			const bool bRight = ( mv->m_nButtons & IN_LEANRIGHT ) != 0;
			if ( bLeft != bRight )
				flTarget = bRight ? 1.0f : -1.0f;
		}

		float flLean = Approach( flTarget, pPlayer->GetLeanAmount(), gpGlobals->frametime / HL2MPMovement::LEAN_TIME );
		if ( flLean != 0.0f )
		{
			// Walls stop the lean so the camera can't poke through them.
			const float flYaw = mv->m_vecViewAngles[YAW];
			const Vector vecViewOffset = pPlayer->GetViewOffset();
			const Vector vecEye = mv->GetAbsOrigin() + vecViewOffset;
			const float flFullLean = ( flLean > 0.0f ? 1.0f : -1.0f ) * HL2MPMovement::LEAN_ANGLE;
			const Vector vecLeaned = vecEye + HL2MPMovement::LeanEyeOffset( vecViewOffset, flYaw, flFullLean );
			const Vector vecHull( LEAN_HULL, LEAN_HULL, LEAN_HULL );

			trace_t tr;
			UTIL_TraceHull( vecEye, vecLeaned, -vecHull, vecHull, MASK_PLAYERSOLID_BRUSHONLY, pPlayer, COLLISION_GROUP_PLAYER_MOVEMENT, &tr );
			const float flMaxLean = tr.startsolid ? 0.0f : tr.fraction;
			flLean = clamp( flLean, -flMaxLean, flMaxLean );
		}

		pPlayer->SetLeanAmount( flLean );
	}

	bool CanSlide( CHL2MP_Player *pPlayer )
	{
		return pPlayer->IsAlive()
			&& pPlayer->GetMoveType() == MOVETYPE_WALK
			&& pPlayer->GetGroundEntity() != nullptr
			&& pPlayer->GetWaterLevel() < WL_Waist;
	}

	void CHL2MPGameMovement::UpdateSlide( CHL2MP_Player *pPlayer )
	{
		const bool bDuckHeld = ( mv->m_nButtons & IN_DUCK ) != 0;

		if ( pPlayer->IsSliding() )
		{
			const float flEndSpeed = HL2MPMovement::GetRunSpeed( pPlayer ) * HL2MPMovement::SLIDE_END_SPEED_FRACTION;
			if ( !CanSlide( pPlayer ) || !bDuckHeld || mv->m_vecVelocity.Length2D() < flEndSpeed )
			{
				pPlayer->SetSliding( false );
				PlaySlideSound( pPlayer, false );
			}
			return;
		}

		if ( bDuckHeld && !( mv->m_nOldButtons & IN_DUCK ) )
			TryStartSlide( pPlayer );
	}

	// Landing with crouch held starts a slide, so you can bhop straight into one.
	void CHL2MPGameMovement::OnLand( float flFallVelocity )
	{
		BaseClass::OnLand( flFallVelocity );

		CHL2MP_Player *pPlayer = GetHL2MPPlayer();
		if ( !pPlayer->IsSliding() && ( mv->m_nButtons & IN_DUCK ) )
			TryStartSlide( pPlayer );
	}

	void CHL2MPGameMovement::TryStartSlide( CHL2MP_Player *pPlayer )
	{
		const float flRunSpeed = HL2MPMovement::GetRunSpeed( pPlayer );
		const float flSpeed = mv->m_vecVelocity.Length2D();
		if ( !CanSlide( pPlayer ) || flSpeed < flRunSpeed * HL2MPMovement::SLIDE_MIN_SPEED_FRACTION )
			return;

		const float flBoosted = std::max( flSpeed, flRunSpeed * HL2MPMovement::SLIDE_BOOST );
		mv->m_vecVelocity.x *= flBoosted / flSpeed;
		mv->m_vecVelocity.y *= flBoosted / flSpeed;
		pPlayer->SetSliding( true );
		PlaySlideSound( pPlayer, true );
	}

	void CHL2MPGameMovement::Friction()
	{
		CHL2MP_Player *pPlayer = GetHL2MPPlayer();
		if ( !pPlayer->IsSliding() )
		{
			BaseClass::Friction();
			return;
		}

		// Slow down steadily so a slide on flat ground lasts SLIDE_DURATION.
		const float flRunSpeed = HL2MPMovement::GetRunSpeed( pPlayer );
		const float flDecel = flRunSpeed * ( HL2MPMovement::SLIDE_BOOST - HL2MPMovement::SLIDE_END_SPEED_FRACTION ) / HL2MPMovement::SLIDE_DURATION;
		const float flSpeed = mv->m_vecVelocity.Length2D();
		if ( flSpeed > 0.1f )
		{
			const float flScale = std::max( 0.0f, flSpeed - flDecel * gpGlobals->frametime ) / flSpeed;
			mv->m_vecVelocity.x *= flScale;
			mv->m_vecVelocity.y *= flScale;
		}

		// Gravity pulls along slopes: faster downhill, slower uphill.
		trace_t tr;
		TracePlayerBBox( mv->GetAbsOrigin(), mv->GetAbsOrigin() - Vector( 0.0f, 0.0f, 4.0f ), PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
		if ( tr.fraction < 1.0f && !tr.startsolid )
		{
			const Vector &normal = tr.plane.normal;
			const float flPull = GetCurrentGravity() * normal.z * gpGlobals->frametime;
			mv->m_vecVelocity.x += flPull * normal.x;
			mv->m_vecVelocity.y += flPull * normal.y;
		}
	}

	void CHL2MPGameMovement::PlaySlideSound( CHL2MP_Player *pPlayer, bool bStart )
	{
#ifdef CLIENT_DLL
		if ( !prediction->IsFirstTimePredicted() )
			return;
#endif

		if ( !bStart )
		{
			pPlayer->StopSound( HL2MPMovement::SLIDE_SOUND );
			return;
		}

		CPASAttenuationFilter filter( pPlayer, HL2MPMovement::SLIDE_SOUND );
		filter.UsePredictionRules();
		pPlayer->EmitSound( filter, pPlayer->entindex(), HL2MPMovement::SLIDE_SOUND );
	}
}

// Expose our movement in place of CHL2GameMovement (see hl_gamemovement.cpp).
static CHL2MPGameMovement g_GameMovement;
IGameMovement *g_pGameMovement = &g_GameMovement;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CGameMovement, IGameMovement, INTERFACENAME_GAMEMOVEMENT, g_GameMovement );
