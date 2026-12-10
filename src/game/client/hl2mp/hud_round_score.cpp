/**
 * @file hud_round_score.cpp
 * @brief Score bar at the top-center of the screen: Red's score on the left,
 * the round timer in the middle, Blue's score on the right, and each team's
 * round wins underneath. Between rounds it also shows who won. Each point
 * change pops up briefly under that team's score ("+100 ENEMY KILL").
 * See hl2mp_rounds.h.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_gamerules.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "c_team.h"
#include <vgui/ISurface.h>
#include <vgui_controls/Panel.h>

#include <cmath>
#include <deque>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	// Sizes in 640x480 units (scaled to the screen).
	constexpr int TOP_MARGIN = 6;
	constexpr int TEAM_BOX_WIDE = 84;
	constexpr int TIMER_BOX_WIDE = 48;
	constexpr int BAR_TALL = 24;
	constexpr int PIP_SIZE = 5;
	constexpr int PIP_GAP = 3;
	constexpr int BANNER_GAP = 8;

	const Color RED_COLOR( 200, 40, 40, 200 );
	const Color BLUE_COLOR( 40, 80, 210, 200 );
	const Color TIMER_COLOR( 0, 0, 0, 160 );
	const Color TEXT_COLOR( 255, 255, 255, 255 );
	const Color PIP_EMPTY_COLOR( 0, 0, 0, 140 );

	// Point popups.
	constexpr float POPUP_LIFETIME = 2.0f;
	constexpr float POPUP_FADE_TIME = 0.5f;
	constexpr size_t MAX_POPUPS = 6;	///< Per team; the oldest go first.
	constexpr int POPUP_GAP = 6;
	const Color POPUP_GAIN_COLOR( 140, 255, 140, 255 );
	const Color POPUP_LOSS_COLOR( 255, 130, 130, 255 );
	const Color POPUP_BG_COLOR( 0, 0, 0, 120 );
}

struct Popup
{
	char szLabel[32];
	wchar_t szText[48];
	bool bGain;
	float flTime;
};

class CHudRoundScore : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CHudRoundScore, vgui::Panel );

public:
	explicit CHudRoundScore( const char *pElementName );

	void Init() override;
	void VidInit() override;
	bool ShouldDraw() override;
	void MsgFunc_TeamPoints( bf_read &msg );

protected:
	void ApplySchemeSettings( vgui::IScheme *pScheme ) override;
	void Paint() override;

private:
	int Scaled( int i ) const { return vgui::scheme()->GetProportionalScaledValue( i ); }
	void DrawCenteredText( const wchar_t *pszText, vgui::HFont hFont, int xCenter, int y, Color color );
	void DrawTeamBox( int x, int iTeam, const wchar_t *pszName, Color color, bool bNameOnLeft );
	void DrawWinPips( int xCenter, int y, int iWins, Color color );
	void DrawPopups( int xCenter, int y, std::deque<Popup> &popups );

	vgui::HFont m_hScoreFont = vgui::INVALID_FONT;
	vgui::HFont m_hSmallFont = vgui::INVALID_FONT;
	vgui::HFont m_hBannerFont = vgui::INVALID_FONT;

	std::deque<Popup> m_RedPopups;	///< Newest first.
	std::deque<Popup> m_BluePopups;
};

DECLARE_HUDELEMENT( CHudRoundScore );
DECLARE_HUD_MESSAGE( CHudRoundScore, TeamPoints );

CHudRoundScore::CHudRoundScore( const char *pElementName ) : CHudElement( pElementName ), BaseClass( nullptr, "HudRoundScore" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetPaintBackgroundEnabled( false );
}

void CHudRoundScore::ApplySchemeSettings( vgui::IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	m_hScoreFont = pScheme->GetFont( "Trebuchet24", true );
	m_hSmallFont = pScheme->GetFont( "HudHintTextSmall", true );
	m_hBannerFont = pScheme->GetFont( "Trebuchet24", true );

	// A strip across the top of the screen; everything is drawn centered in it.
	SetBounds( 0, 0, ScreenWidth(), ScreenHeight() / 3 );
}

void CHudRoundScore::Init()
{
	HOOK_HUD_MESSAGE( CHudRoundScore, TeamPoints );
}

void CHudRoundScore::VidInit()
{
	m_RedPopups.clear();
	m_BluePopups.clear();
}

void CHudRoundScore::MsgFunc_TeamPoints( bf_read &msg )
{
	const int iTeam = msg.ReadByte();
	const int iPoints = msg.ReadLong();
	char szLabel[32];
	msg.ReadString( szLabel, sizeof( szLabel ) );

	std::deque<Popup> *pPopups = iTeam == TEAM_RED ? &m_RedPopups : iTeam == TEAM_BLUE ? &m_BluePopups : nullptr;
	if ( !pPopups )
		return;

	// A new popup replaces an older one with the same label, so the every-second points
	// update in place instead of pushing one-off events like kills out of the stack.
	for ( auto it = pPopups->begin(); it != pPopups->end(); ++it )
	{
		if ( V_strcmp( it->szLabel, szLabel ) == 0 )
		{
			pPopups->erase( it );
			break;
		}
	}

	Popup popup;
	V_strncpy( popup.szLabel, szLabel, sizeof( popup.szLabel ) );
	V_snwprintf( popup.szText, ARRAYSIZE( popup.szText ), L"%+d %hs", iPoints, szLabel );
	popup.bGain = iPoints >= 0;
	popup.flTime = gpGlobals->curtime;
	pPopups->push_front( popup );
	if ( pPopups->size() > MAX_POPUPS )
		pPopups->pop_back();
}

bool CHudRoundScore::ShouldDraw()
{
	return CHudElement::ShouldDraw() && HL2MPRules() && HL2MPRules()->GetRoundState() != RoundState::NotStarted;
}

void CHudRoundScore::DrawCenteredText( const wchar_t *pszText, vgui::HFont hFont, int xCenter, int y, Color color )
{
	vgui::surface()->DrawSetTextFont( hFont );
	vgui::surface()->DrawSetTextColor( color );
	vgui::surface()->DrawSetTextPos( xCenter - UTIL_ComputeStringWidth( hFont, pszText ) / 2, y );
	vgui::surface()->DrawPrintText( pszText, wcslen( pszText ) );
}

// A colored box with the team's name in small text at the outer edge and its score in the middle.
void CHudRoundScore::DrawTeamBox( int x, int iTeam, const wchar_t *pszName, Color color, bool bNameOnLeft )
{
	const int iWide = Scaled( TEAM_BOX_WIDE );
	const int iTall = Scaled( BAR_TALL );
	const int y = Scaled( TOP_MARGIN );
	DrawBox( x, y, iWide, iTall, color, 1.0f );

	C_Team *pTeam = GetGlobalTeam( iTeam );
	wchar_t szScore[16];
	V_snwprintf( szScore, ARRAYSIZE( szScore ), L"%d", pTeam ? pTeam->Get_Score() : 0 );

	const int iNameWide = UTIL_ComputeStringWidth( m_hSmallFont, pszName );
	const int iPad = Scaled( 3 );
	const int xName = bNameOnLeft ? x + iPad : x + iWide - iPad - iNameWide;
	vgui::surface()->DrawSetTextFont( m_hSmallFont );
	vgui::surface()->DrawSetTextColor( TEXT_COLOR );
	vgui::surface()->DrawSetTextPos( xName, y + iPad );
	vgui::surface()->DrawPrintText( pszName, wcslen( pszName ) );

	// Score centered in the part of the box the name doesn't use.
	const int iScoreAreaWide = iWide - iNameWide - iPad;
	const int xScoreArea = bNameOnLeft ? x + iNameWide + iPad : x;
	const int iScoreTall = vgui::surface()->GetFontTall( m_hScoreFont );
	DrawCenteredText( szScore, m_hScoreFont, xScoreArea + iScoreAreaWide / 2, y + ( iTall - iScoreTall ) / 2, TEXT_COLOR );
}

// One square per round win needed for the match, filled for each round won.
void CHudRoundScore::DrawWinPips( int xCenter, int y, int iWins, Color color )
{
	const int iNeeded = HL2MPRounds_WinsNeeded();
	const int iSize = Scaled( PIP_SIZE );
	const int iGap = Scaled( PIP_GAP );
	int x = xCenter - ( iNeeded * iSize + ( iNeeded - 1 ) * iGap ) / 2;
	for ( int i = 0; i < iNeeded; ++i )
	{
		DrawBox( x, y, iSize, iSize, i < iWins ? color : PIP_EMPTY_COLOR, 1.0f );
		x += iSize + iGap;
	}
}

// Stacked downward from y, newest on top, fading out at the end of their life.
void CHudRoundScore::DrawPopups( int xCenter, int y, std::deque<Popup> &popups )
{
	while ( !popups.empty() && gpGlobals->curtime - popups.back().flTime > POPUP_LIFETIME )
		popups.pop_back();

	const int iLineTall = vgui::surface()->GetFontTall( m_hSmallFont ) + Scaled( 2 );
	for ( const Popup &popup : popups )
	{
		const float flLeft = POPUP_LIFETIME - ( gpGlobals->curtime - popup.flTime );
		const float flAlpha = clamp( flLeft / POPUP_FADE_TIME, 0.0f, 1.0f );

		const int iWide = UTIL_ComputeStringWidth( m_hSmallFont, popup.szText ) + Scaled( 6 );
		Color bg = POPUP_BG_COLOR;
		bg[3] = static_cast<unsigned char>( bg[3] * flAlpha );
		DrawBox( xCenter - iWide / 2, y, iWide, iLineTall, bg, 1.0f );

		Color text = popup.bGain ? POPUP_GAIN_COLOR : POPUP_LOSS_COLOR;
		text[3] = static_cast<unsigned char>( text[3] * flAlpha );
		DrawCenteredText( popup.szText, m_hSmallFont, xCenter, y + Scaled( 1 ), text );
		y += iLineTall + Scaled( 1 );
	}
}

void CHudRoundScore::Paint()
{
	C_HL2MPRules *pRules = HL2MPRules();
	if ( !pRules || m_hScoreFont == vgui::INVALID_FONT )
		return;

	const int iTeamWide = Scaled( TEAM_BOX_WIDE );
	const int iTimerWide = Scaled( TIMER_BOX_WIDE );
	const int iTall = Scaled( BAR_TALL );
	const int y = Scaled( TOP_MARGIN );
	const int xTimer = ( GetWide() - iTimerWide ) / 2;
	const int xRed = xTimer - iTeamWide;
	const int xBlue = xTimer + iTimerWide;

	DrawTeamBox( xRed, TEAM_RED, L"RED", RED_COLOR, true );
	DrawTeamBox( xBlue, TEAM_BLUE, L"BLUE", BLUE_COLOR, false );

	// Timer: time left in the round, or in the break.
	DrawBox( xTimer, y, iTimerWide, iTall, TIMER_COLOR, 1.0f );
	const int iSeconds = static_cast<int>( std::ceil( pRules->GetRoundStateTimeLeft() ) );
	wchar_t szTime[16];
	V_snwprintf( szTime, ARRAYSIZE( szTime ), L"%d:%02d", iSeconds / 60, iSeconds % 60 );
	const int iScoreTall = vgui::surface()->GetFontTall( m_hScoreFont );
	DrawCenteredText( szTime, m_hScoreFont, xTimer + iTimerWide / 2, y + ( iTall - iScoreTall ) / 2, TEXT_COLOR );

	// Round wins under each team, and the round number under the timer.
	const int yBelow = y + iTall + Scaled( 3 );
	DrawWinPips( xRed + iTeamWide / 2, yBelow, pRules->GetRoundWins( TEAM_RED ), RED_COLOR );
	DrawWinPips( xBlue + iTeamWide / 2, yBelow, pRules->GetRoundWins( TEAM_BLUE ), BLUE_COLOR );

	wchar_t szRound[32];
	V_snwprintf( szRound, ARRAYSIZE( szRound ), L"ROUND %d / %d", pRules->GetRoundNumber(), mp_round_bestof.GetInt() );
	DrawCenteredText( szRound, m_hSmallFont, GetWide() / 2, yBelow, TEXT_COLOR );

	// Point popups during a round, and who won between rounds and at the end of the match.
	const RoundState state = pRules->GetRoundState();
	if ( state != RoundState::RoundOver && state != RoundState::MatchOver )
	{
		const int yPopups = yBelow + Scaled( PIP_SIZE ) + Scaled( POPUP_GAP );
		DrawPopups( xRed + iTeamWide / 2, yPopups, m_RedPopups );
		DrawPopups( xBlue + iTeamWide / 2, yPopups, m_BluePopups );
		return;
	}
	m_RedPopups.clear();
	m_BluePopups.clear();

	const int iWinner = pRules->GetRoundWinner();
	const wchar_t *pszTeam = iWinner == TEAM_RED ? L"RED" : L"BLUE";
	wchar_t szBanner[64];
	if ( state == RoundState::MatchOver )
	{
		if ( iWinner == TEAM_UNASSIGNED )
			V_wcsncpy( szBanner, L"THE MATCH IS A DRAW", sizeof( szBanner ) );
		else
			V_snwprintf( szBanner, ARRAYSIZE( szBanner ), L"%ls WINS THE MATCH", pszTeam );
	}
	else
	{
		if ( iWinner == TEAM_UNASSIGNED )
			V_snwprintf( szBanner, ARRAYSIZE( szBanner ), L"ROUND %d IS A DRAW", pRules->GetRoundNumber() );
		else
			V_snwprintf( szBanner, ARRAYSIZE( szBanner ), L"%ls WINS ROUND %d", pszTeam, pRules->GetRoundNumber() );
	}

	const Color bannerColor = iWinner == TEAM_RED ? RED_COLOR : iWinner == TEAM_BLUE ? BLUE_COLOR : TIMER_COLOR;
	const int iBannerTall = vgui::surface()->GetFontTall( m_hBannerFont ) + Scaled( 6 );
	const int iBannerWide = UTIL_ComputeStringWidth( m_hBannerFont, szBanner ) + Scaled( 16 );
	const int yBanner = yBelow + Scaled( PIP_SIZE ) + Scaled( BANNER_GAP );
	DrawBox( ( GetWide() - iBannerWide ) / 2, yBanner, iBannerWide, iBannerTall, bannerColor, 1.0f );
	DrawCenteredText( szBanner, m_hBannerFont, GetWide() / 2, yBanner + Scaled( 3 ), TEXT_COLOR );
}
