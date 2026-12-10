/**
 * @file hl2mp_spray.cpp
 * @brief CS2-style fixed spray patterns and movement-based inaccuracy.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_spray.h"
#include <KeyValues.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace HL2MPSpray
{
namespace
{
	/// Below this fraction of run speed (crouch-walking) movement doesn't hurt accuracy. Same as CS.
	constexpr float ACCURATE_SPEED_FRACTION = 0.34f;

	/// At this fraction of run speed the full movement penalty applies.
	constexpr float FULL_PENALTY_SPEED_FRACTION = 0.95f;
}

void SprayData::Parse( KeyValues *pSpray )
{
	*this = SprayData();
	if ( !pSpray )
		return;

	enabled = true;
	cycleTime = pSpray->GetFloat( "cycle_time", cycleTime );
	recoveryDelay = pSpray->GetFloat( "recovery_delay", recoveryDelay );
	recoveryRate = pSpray->GetFloat( "recovery_rate", recoveryRate );
	viewKick = pSpray->GetFloat( "view_kick", viewKick );
	inaccuracyStand = pSpray->GetFloat( "inaccuracy_stand" );
	inaccuracyCrouch = pSpray->GetFloat( "inaccuracy_crouch" );
	inaccuracyMove = pSpray->GetFloat( "inaccuracy_move" );
	inaccuracyAir = pSpray->GetFloat( "inaccuracy_air" );
	inaccuracyFire = pSpray->GetFloat( "inaccuracy_fire" );

	if ( KeyValues *pPattern = pSpray->FindKey( "pattern" ) )
	{
		for ( KeyValues *pShot = pPattern->GetFirstValue(); pShot; pShot = pShot->GetNextValue() )
		{
			PatternPoint point;
			if ( std::sscanf( pShot->GetString(), "%f %f", &point.up, &point.right ) == 2 )
				pattern.push_back( point );
			else
				Warning( "Spray pattern shot \"%s\" should be \"<up> <right>\"\n", pShot->GetName() );
		}
	}

	if ( pattern.empty() )
		pattern.push_back( PatternPoint() );
}

QAngle PatternOffset( const SprayData &spray, float flIndex )
{
	if ( spray.pattern.empty() )
		return vec3_angle;

	const float flLast = static_cast<float>( spray.pattern.size() - 1 );
	const float flClamped = std::clamp( flIndex, 0.0f, flLast );
	const size_t i = static_cast<size_t>( flClamped );
	const size_t j = std::min( i + 1, spray.pattern.size() - 1 );
	const float t = flClamped - static_cast<float>( i );

	const float flUp = spray.pattern[i].up + ( spray.pattern[j].up - spray.pattern[i].up ) * t;
	const float flRight = spray.pattern[i].right + ( spray.pattern[j].right - spray.pattern[i].right ) * t;

	// Source pitch is positive downward and yaw is positive to the left.
	return QAngle( -flUp, -flRight, 0.0f );
}

float RecoilIndexAt( const SprayData &spray, float flIndex, float flLastShotTime, float flTime )
{
	const float flIdle = flTime - flLastShotTime - spray.recoveryDelay;
	if ( flIdle <= 0.0f )
		return flIndex;

	return std::max( 0.0f, flIndex - flIdle * spray.recoveryRate );
}

float Inaccuracy( const SprayData &spray, float flSpeedFraction, bool bOnGround, bool bDucking, float flIndex )
{
	float flCone = bDucking ? spray.inaccuracyCrouch : spray.inaccuracyStand;

	const float flMove = std::clamp( ( flSpeedFraction - ACCURATE_SPEED_FRACTION ) / ( FULL_PENALTY_SPEED_FRACTION - ACCURATE_SPEED_FRACTION ), 0.0f, 1.0f );
	flCone += spray.inaccuracyMove * flMove * flMove;

	if ( !bOnGround )
		flCone += spray.inaccuracyAir;

	flCone += spray.inaccuracyFire * flIndex;
	return flCone;
}
}
