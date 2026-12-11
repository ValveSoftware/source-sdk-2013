/**
 * @file hud_sniper_scope.cpp
 * @brief Sniper scope overlay, drawn while the active weapon is scoped (see hl2mp_scope.h).
 * Like CS:S: black outside a round lens the height of the screen, a lens edge
 * that darkens toward the rim, and thin crosshair lines across the whole screen.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "hl2mp_scope.h"
#include <vgui/ISurface.h>
#include <vgui_controls/Panel.h>

#include <cmath>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	const Color SCOPE_COLOR( 0, 0, 0, 255 );
	constexpr float RIM_DEPTH = 0.05f;		///< Darkening inside the lens edge, as a fraction of the lens radius.
	constexpr int RIM_SEGMENTS = 128;
	constexpr int LINE_THICKNESS = 1;		///< At 720p; scaled up with the resolution.
}

class CHudSniperScope : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CHudSniperScope, vgui::Panel );

public:
	explicit CHudSniperScope( const char *pElementName ) : CHudElement( pElementName ), BaseClass( nullptr, "HudSniperScope" )
	{
		SetParent( g_pClientMode->GetViewport() );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetZPos( -10 );	// under the rest of the HUD, like CS:S
	}

	bool ShouldDraw() override
	{
		if ( !CHudElement::ShouldDraw() )
			return false;

		C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
		if ( !pPlayer || !pPlayer->IsAlive() )
			return false;

		const auto *pScoped = dynamic_cast<IHL2MPScopedWeapon *>( pPlayer->GetActiveWeapon() );
		return pScoped && pScoped->IsScoped();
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
		const int cx = iWide / 2;
		const int cy = iTall / 2;
		const float flRadius = iTall * 0.5f;

		vgui::surface()->DrawSetColor( SCOPE_COLOR );

		// Black outside the lens, a row at a time.
		for ( int y = 0; y < iTall; ++y )
		{
			const float dy = ( y + 0.5f ) - iTall * 0.5f;
			const int iHalfChord = static_cast<int>( std::sqrt( std::max( 0.0f, flRadius * flRadius - dy * dy ) ) );
			vgui::surface()->DrawFilledRect( 0, y, cx - iHalfChord, y + 1 );
			vgui::surface()->DrawFilledRect( cx + iHalfChord, y, iWide, y + 1 );
		}

		// The lens darkens toward its rim.
		const int iRimDepth = std::max( 1, static_cast<int>( flRadius * RIM_DEPTH ) );
		for ( int i = 0; i < iRimDepth; ++i )
		{
			const int iAlpha = 255 * ( iRimDepth - i ) / ( iRimDepth + 1 );
			vgui::surface()->DrawSetColor( Color( SCOPE_COLOR.r(), SCOPE_COLOR.g(), SCOPE_COLOR.b(), iAlpha ) );
			vgui::surface()->DrawOutlinedCircle( cx, cy, static_cast<int>( flRadius ) - i, RIM_SEGMENTS );
		}

		// Crosshair lines across the whole screen.
		const int iLine = std::max( LINE_THICKNESS, iTall * LINE_THICKNESS / 720 );
		vgui::surface()->DrawSetColor( SCOPE_COLOR );
		vgui::surface()->DrawFilledRect( 0, cy - iLine / 2, iWide, cy - iLine / 2 + iLine );
		vgui::surface()->DrawFilledRect( cx - iLine / 2, 0, cx - iLine / 2 + iLine, iTall );
	}
};

DECLARE_HUDELEMENT( CHudSniperScope );
