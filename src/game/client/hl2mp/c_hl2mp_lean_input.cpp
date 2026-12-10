/**
 * @file c_hl2mp_lean_input.cpp
 * @brief +leanleft / +leanright keys. Hold to lean, or tap to toggle when cl_lean_toggle is 1.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "c_hl2mp_lean_input.h"
#include "in_buttons.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	enum class LeanSide
	{
		None,
		Left,
		Right,
	};

	bool s_bLeftHeld = false;
	bool s_bRightHeld = false;
	LeanSide s_lastPressed = LeanSide::None;
	LeanSide s_toggled = LeanSide::None;

	void ResetLean( IConVar *, const char *, float )
	{
		s_toggled = LeanSide::None;
	}

	ConVar cl_lean_toggle( "cl_lean_toggle", "0", FCVAR_ARCHIVE, "1 = tap the lean keys to toggle leaning, 0 = hold them.", ResetLean );

	void PressLean( LeanSide side, bool &bHeld )
	{
		bHeld = true;
		s_lastPressed = side;
		if ( cl_lean_toggle.GetBool() )
			s_toggled = ( s_toggled == side ) ? LeanSide::None : side;
	}

	void LeanLeftDown( const CCommand & ) { PressLean( LeanSide::Left, s_bLeftHeld ); }
	void LeanLeftUp( const CCommand & ) { s_bLeftHeld = false; }
	void LeanRightDown( const CCommand & ) { PressLean( LeanSide::Right, s_bRightHeld ); }
	void LeanRightUp( const CCommand & ) { s_bRightHeld = false; }

	ConCommand startleanleft( "+leanleft", LeanLeftDown, "Lean left." );
	ConCommand endleanleft( "-leanleft", LeanLeftUp );
	ConCommand startleanright( "+leanright", LeanRightDown, "Lean right." );
	ConCommand endleanright( "-leanright", LeanRightUp );

	int BitsFor( LeanSide side )
	{
		switch ( side )
		{
		case LeanSide::Left:	return IN_LEANLEFT;
		case LeanSide::Right:	return IN_LEANRIGHT;
		default:				return 0;
		}
	}
}

namespace HL2MPLeanInput
{
int GetButtonBits()
{
	if ( cl_lean_toggle.GetBool() )
		return BitsFor( s_toggled );

	// Holding both keys leans toward the one pressed last.
	if ( s_bLeftHeld && s_bRightHeld )
		return BitsFor( s_lastPressed );
	if ( s_bLeftHeld )
		return IN_LEANLEFT;
	if ( s_bRightHeld )
		return IN_LEANRIGHT;
	return 0;
}
}
