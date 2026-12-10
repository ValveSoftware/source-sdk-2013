/**
 * @file hl2mp_spray.h
 * @brief CS2-style fixed spray patterns and movement-based inaccuracy, read from a weapon script's "Spray" block.
 *
 * All of this is pure math on predicted values, so the client and server compute the same shots.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_SPRAY_H
#define HL2MP_SPRAY_H
#ifdef _WIN32
#pragma once
#endif

#include <vector>

class KeyValues;
class QAngle;

namespace HL2MPSpray
{
	/// Where a shot lands relative to the crosshair, in degrees.
	struct PatternPoint
	{
		float up = 0.0f;
		float right = 0.0f;
	};

	/// A weapon's spray settings. Angles are in degrees; inaccuracies are full cone widths.
	struct SprayData
	{
		bool enabled = false;
		float cycleTime = 0.1f;          ///< Seconds between shots.
		float recoveryDelay = 0.25f;     ///< Seconds after a shot before the spray starts resetting.
		float recoveryRate = 30.0f;      ///< Shots of the pattern undone per second once resetting.
		float viewKick = 0.5f;           ///< How much of the pattern the view follows (0 = none, 1 = all).
		float inaccuracyStand = 0.0f;
		float inaccuracyCrouch = 0.0f;
		float inaccuracyMove = 0.0f;     ///< Added at full run speed; nothing at or below crouch-walk speed.
		float inaccuracyAir = 0.0f;
		float inaccuracyFire = 0.0f;     ///< Added per shot into the current spray.
		std::vector<PatternPoint> pattern; ///< Shot N lands at pattern[N]; the first entry is the first shot.

		/// Reads a "Spray" block. Leaves the data disabled when the block is missing.
		void Parse( KeyValues *pSpray );
	};

	/// Offset from the crosshair at a (possibly fractional) spray position, as angles to add to the eye angles.
	QAngle PatternOffset( const SprayData &spray, float flIndex );

	/// Spray position at flTime, given the position after the last shot and when that shot was fired.
	float RecoilIndexAt( const SprayData &spray, float flIndex, float flLastShotTime, float flTime );

	/// Cone width in degrees for the next shot.
	float Inaccuracy( const SprayData &spray, float flSpeedFraction, bool bOnGround, bool bDucking, float flIndex );
}

#endif // HL2MP_SPRAY_H
