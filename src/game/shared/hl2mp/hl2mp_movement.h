/**
 * @file hl2mp_movement.h
 * @brief CS:S-style player movement: per-weapon run speed, Shift to walk, CS:S jump. No sprint.
 *        Also leaning (Q/E) and sliding (crouch while running).
 *
 * Used by both the server and client player so movement stays predicted.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_MOVEMENT_H
#define HL2MP_MOVEMENT_H
#ifdef _WIN32
#pragma once
#endif

class CBasePlayer;
class CMoveData;
class Vector;
struct matrix3x4_t;

namespace HL2MPMovement
{
	/// Run speed with no weapon, or a weapon whose script has no "max_player_speed".
	/// 10% faster than the CS:S knife (250).
	constexpr float DEFAULT_RUN_SPEED = 275.0f;

	/// Walking (Shift) speed as a fraction of run speed. Same as CS:S.
	constexpr float WALK_SPEED_MODIFIER = 0.52f;

	/// Upward jump velocity: sqrt( 2 * 800 * 57 ), the CS:S jump (57 units at 800 gravity).
	constexpr float JUMP_IMPULSE = 301.993377f;

	/// Run speed for the player's active weapon.
	float GetRunSpeed( CBasePlayer *pPlayer );

	/// True while the player is holding the walk key (Shift, +speed).
	bool IsWalking( const CBasePlayer *pPlayer );

	/// Sets the move's max speed from the active weapon and whether the player is walking.
	void HandleSpeedChanges( CBasePlayer *pPlayer, CMoveData *mv );

	/// Full lean tilt in degrees. The body pivots on its feet, so standing this moves the eyes ~22 units sideways.
	constexpr float LEAN_ANGLE = 20.0f;

	/// Seconds to go from upright to a full lean.
	constexpr float LEAN_TIME = 0.2f;

	/// Fraction of run speed needed to start a slide.
	constexpr float SLIDE_MIN_SPEED_FRACTION = 0.9f;

	/// A slide starts at this multiple of run speed (or your current speed, if faster).
	constexpr float SLIDE_BOOST = 1.5f;

	/// The slide ends once you slow to this fraction of run speed (about crouch-walk speed).
	constexpr float SLIDE_END_SPEED_FRACTION = 0.34f;

	/// Seconds a slide lasts on flat ground.
	constexpr float SLIDE_DURATION = 1.3f;

	/// Camera roll in degrees when sliding straight sideways; it tilts toward the slide and is level when sliding straight ahead.
	constexpr float SLIDE_CAMERA_ROLL = 4.0f;

	/// Degrees the body leans back while sliding, pivoting on its feet, for a feet-first slide.
	constexpr float SLIDE_BODY_TILT = 30.0f;

	/// Seconds for the body to lean back into (and come up out of) a slide.
	constexpr float SLIDE_BODY_TILT_TIME = 0.15f;

	/// Sound played while sliding.
	constexpr const char *SLIDE_SOUND = "Player.Slide";

	/// Transform that tilts a body standing at origin, facing flYaw, by flLeanAngle degrees (positive leans right)
	/// and flTiltBack degrees backward, pivoting on its feet.
	matrix3x4_t LeanTransform( const Vector &origin, float flYaw, float flLeanAngle, float flTiltBack = 0.0f );

	/// How far the eyes move when leaning.
	Vector LeanEyeOffset( const Vector &viewOffset, float flYaw, float flLeanAngle );
}

#endif // HL2MP_MOVEMENT_H
