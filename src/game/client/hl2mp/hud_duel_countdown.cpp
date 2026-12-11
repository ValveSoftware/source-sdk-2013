/**
 * @file hud_duel_countdown.cpp
 * @brief The honor duel's big "3", "2", "1", "GO!" in the middle of the screen.
 *
 * Shown when the server sends a DuelCountdown message (the number, 0 for GO).
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hud.h"
#include "hud_macros.h"
#include "hudelement.h"
#include "iclientmode.h"
#include <vgui/ISurface.h>
#include <vgui_controls/Panel.h>

#include <string>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	constexpr float SHOW_TIME = 1.0f;	///< Each number stays up this long.
	constexpr float FADE_TIME = 0.3f;	///< The last part of it fades out.
	const Color TEXT_COLOR( 255, 190, 40, 255 );	///< Same gold as the arena's beams.
}

class CHudDuelCountdown : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CHudDuelCountdown, vgui::Panel );

public:
	explicit CHudDuelCountdown( const char *pElementName );

	void Init() override;
	void VidInit() override;
	bool ShouldDraw() override;
	void ApplySchemeSettings( vgui::IScheme *pScheme ) override;
	void Paint() override;

	void MsgFunc_DuelCountdown( bf_read &msg );

private:
	vgui::HFont m_hFont = vgui::INVALID_FONT;
	std::wstring m_text;
	float m_flHideTime = 0.0f;
};

DECLARE_HUDELEMENT( CHudDuelCountdown );
DECLARE_HUD_MESSAGE( CHudDuelCountdown, DuelCountdown );

CHudDuelCountdown::CHudDuelCountdown( const char *pElementName ) : CHudElement( pElementName ), BaseClass( nullptr, "HudDuelCountdown" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetPaintBackgroundEnabled( false );
}

void CHudDuelCountdown::Init()
{
	HOOK_HUD_MESSAGE( CHudDuelCountdown, DuelCountdown );
}

void CHudDuelCountdown::VidInit()
{
	m_flHideTime = 0.0f;
}

void CHudDuelCountdown::ApplySchemeSettings( vgui::IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );

	// The scheme's fonts are all small, so make one a sixth of the screen tall.
	m_hFont = vgui::surface()->CreateFont();
	vgui::surface()->SetFontGlyphSet( m_hFont, "Trebuchet MS", ScreenHeight() / 6, 900, 0, 0,
	                                  vgui::ISurface::FONTFLAG_ANTIALIAS | vgui::ISurface::FONTFLAG_DROPSHADOW );

	SetBounds( 0, 0, ScreenWidth(), ScreenHeight() );
}

bool CHudDuelCountdown::ShouldDraw()
{
	return CHudElement::ShouldDraw() && gpGlobals->curtime < m_flHideTime;
}

void CHudDuelCountdown::MsgFunc_DuelCountdown( bf_read &msg )
{
	const int iCount = msg.ReadByte();
	m_text = ( iCount > 0 ) ? std::to_wstring( iCount ) : L"GO!";
	m_flHideTime = gpGlobals->curtime + SHOW_TIME;
}

void CHudDuelCountdown::Paint()
{
	if ( m_hFont == vgui::INVALID_FONT || m_text.empty() )
		return;

	Color color = TEXT_COLOR;
	const float flLeft = m_flHideTime - gpGlobals->curtime;
	if ( flLeft < FADE_TIME )
		color[3] = static_cast<unsigned char>( 255.0f * std::max( flLeft, 0.0f ) / FADE_TIME );

	const int iWide = UTIL_ComputeStringWidth( m_hFont, m_text.c_str() );
	const int iTall = vgui::surface()->GetFontTall( m_hFont );

	vgui::surface()->DrawSetTextFont( m_hFont );
	vgui::surface()->DrawSetTextColor( color );
	vgui::surface()->DrawSetTextPos( ( GetWide() - iWide ) / 2, GetTall() / 3 - iTall / 2 );
	vgui::surface()->DrawPrintText( m_text.c_str(), m_text.size() );
}
