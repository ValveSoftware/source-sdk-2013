/**
 * @file hud_fps_leaderboard.cpp
 * @brief Client side of the FPS leaderboard: measures this client's frame rate
 * and reports it to the server once a second, and draws every human player's
 * name and FPS, highest first, in the top-right corner of the HUD. During a
 * round, each team's FPS points per second show underneath.
 * See hl2mp_fps_leaderboard.h.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "hl2mp_fps_leaderboard.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "c_playerresource.h"
#include "hl2mp_gamerules.h"
#include <KeyValues.h>
#include <vgui/ILocalize.h>
#include <vgui/ISurface.h>
#include <vgui_controls/Panel.h>

#include <algorithm>
#include <vector>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	/// Space around the panel and inside it, in 640x480 units (scaled to the screen).
	constexpr int SCREEN_MARGIN = 8;
	constexpr int PADDING = 4;
	constexpr int COLUMN_GAP = 12;

	/// The FPS points lines hide this long after the last update (e.g. between rounds).
	constexpr float POINTS_SHOW_TIME = 2.5f;

	/// Counts frames and reports the frame rate to the server once a second.
	class CFPSReporter : public CAutoGameSystemPerFrame
	{
	public:
		CFPSReporter() : CAutoGameSystemPerFrame( "CFPSReporter" ) {}

		void Update( float frametime ) override
		{
			if ( !engine->IsInGame() )
			{
				m_nFrames = 0;
				m_flStart = Plat_FloatTime();
				return;
			}

			++m_nFrames;
			const double flNow = Plat_FloatTime();
			const double flElapsed = flNow - m_flStart;
			if ( flElapsed < HL2MPFPSLeaderboard::UPDATE_INTERVAL )
				return;

			const int iFPS = static_cast<int>( m_nFrames / flElapsed + 0.5 );
			// Sent as KeyValues rather than a console command so players can't type in a fake number.
			KeyValues *pReport = new KeyValues( HL2MPFPSLeaderboard::REPORT_COMMAND );
			pReport->SetInt( HL2MPFPSLeaderboard::REPORT_KEY_FPS, iFPS );
			engine->ServerCmdKeyValues( pReport );
			m_nFrames = 0;
			m_flStart = flNow;
		}

	private:
		int m_nFrames = 0;
		double m_flStart = 0.0;
	};

	CFPSReporter g_FPSReporter;

	int g_iLeaderboardBottom = 0;
}

int FPSLeaderboard_GetBottom()
{
	return g_iLeaderboardBottom;
}

class CHudFPSLeaderboard : public CHudElement, public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CHudFPSLeaderboard, vgui::Panel );

public:
	explicit CHudFPSLeaderboard( const char *pElementName );

	void Init() override;
	void VidInit() override;
	bool ShouldDraw() override;
	void MsgFunc_FPSLeaderboard( bf_read &msg );
	void MsgFunc_FPSPoints( bf_read &msg );

protected:
	void ApplySchemeSettings( vgui::IScheme *pScheme ) override;
	void OnThink() override;
	void Paint() override;

private:
	struct Entry
	{
		int iPlayer;
		int iFPS;
	};

	struct Row
	{
		wchar_t szName[MAX_PLAYER_NAME_LENGTH];
		wchar_t szFPS[16];
		Color color;
	};

	void BuildRows();
	bool ShowPoints() const { return gpGlobals->curtime - m_flPointsTime < POINTS_SHOW_TIME; }
	void AllRows( std::vector<const Row *> &rows ) const;

	std::vector<Entry> m_Entries;
	std::vector<Row> m_Rows;
	Row m_PointsRows[2];	///< Red, Blue
	float m_flPointsTime = -1000.0f;
	vgui::HFont m_hFont = vgui::INVALID_FONT;
	Color m_TextColor;
	Color m_BgColor;
};

DECLARE_HUDELEMENT( CHudFPSLeaderboard );
DECLARE_HUD_MESSAGE( CHudFPSLeaderboard, FPSLeaderboard );
DECLARE_HUD_MESSAGE( CHudFPSLeaderboard, FPSPoints );

CHudFPSLeaderboard::CHudFPSLeaderboard( const char *pElementName ) : CHudElement( pElementName ), BaseClass( nullptr, "HudFPSLeaderboard" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetPaintBackgroundEnabled( false );
}

void CHudFPSLeaderboard::Init()
{
	HOOK_HUD_MESSAGE( CHudFPSLeaderboard, FPSLeaderboard );
	HOOK_HUD_MESSAGE( CHudFPSLeaderboard, FPSPoints );
}

void CHudFPSLeaderboard::VidInit()
{
	m_Entries.clear();
	m_Rows.clear();
	m_flPointsTime = -1000.0f;
}

void CHudFPSLeaderboard::ApplySchemeSettings( vgui::IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	m_hFont = pScheme->GetFont( "Default", true );
	m_TextColor = pScheme->GetColor( "FgColor", Color( 255, 220, 0, 255 ) );
	m_BgColor = pScheme->GetColor( "BgColor", Color( 0, 0, 0, 76 ) );
}

void CHudFPSLeaderboard::MsgFunc_FPSLeaderboard( bf_read &msg )
{
	m_Entries.clear();
	const int nCount = msg.ReadByte();
	for ( int i = 0; i < nCount; ++i )
	{
		const int iPlayer = msg.ReadByte();
		const int iFPS = msg.ReadShort();
		m_Entries.push_back( { iPlayer, iFPS } );
	}

	std::stable_sort( m_Entries.begin(), m_Entries.end(), []( const Entry &a, const Entry &b ) { return a.iFPS > b.iFPS; } );
	BuildRows();
}

void CHudFPSLeaderboard::MsgFunc_FPSPoints( bf_read &msg )
{
	const int iPoints[2] = { msg.ReadShort(), msg.ReadShort() };
	const wchar_t *pszNames[2] = { L"RED FPS POINTS", L"BLUE FPS POINTS" };
	const int iTeams[2] = { TEAM_RED, TEAM_BLUE };
	for ( int i = 0; i < 2; ++i )
	{
		Row &row = m_PointsRows[i];
		V_wcsncpy( row.szName, pszNames[i], sizeof( row.szName ) );
		V_snwprintf( row.szFPS, ARRAYSIZE( row.szFPS ), L"+%d/s", iPoints[i] );
		row.color = GameResources() ? GameResources()->GetTeamColor( iTeams[i] ) : m_TextColor;
	}
	m_flPointsTime = gpGlobals->curtime;
}

// The player rows, then the FPS points rows while they're current.
void CHudFPSLeaderboard::AllRows( std::vector<const Row *> &rows ) const
{
	rows.clear();
	for ( const Row &row : m_Rows )
		rows.push_back( &row );
	if ( ShowPoints() )
	{
		rows.push_back( &m_PointsRows[0] );
		rows.push_back( &m_PointsRows[1] );
	}
}

bool CHudFPSLeaderboard::ShouldDraw()
{
	const bool bDraw = CHudElement::ShouldDraw() && !m_Rows.empty();
	if ( !bDraw )
		g_iLeaderboardBottom = 0;
	return bDraw;
}

// Looks up the names. Updates arrive every second, so name changes show up quickly.
void CHudFPSLeaderboard::BuildRows()
{
	m_Rows.clear();
	if ( !g_PR )
		return;

	for ( const Entry &entry : m_Entries )
	{
		if ( !g_PR->IsConnected( entry.iPlayer ) )
			continue;

		Row row;
		g_pVGuiLocalize->ConvertANSIToUnicode( g_PR->GetPlayerName( entry.iPlayer ), row.szName, sizeof( row.szName ) );
		V_snwprintf( row.szFPS, ARRAYSIZE( row.szFPS ), L"%d", entry.iFPS );
		row.color = m_TextColor;
		m_Rows.push_back( row );
	}
}

// Sizes the panel to fit the rows and keeps it in the top-right corner.
void CHudFPSLeaderboard::OnThink()
{
	if ( m_hFont == vgui::INVALID_FONT )
		return;

	std::vector<const Row *> rows;
	AllRows( rows );

	int iNameWide = 0;
	int iFPSWide = 0;
	for ( const Row *pRow : rows )
	{
		iNameWide = std::max( iNameWide, UTIL_ComputeStringWidth( m_hFont, pRow->szName ) );
		iFPSWide = std::max( iFPSWide, UTIL_ComputeStringWidth( m_hFont, pRow->szFPS ) );
	}

	const int iPadding = vgui::scheme()->GetProportionalScaledValue( PADDING );
	const int iMargin = vgui::scheme()->GetProportionalScaledValue( SCREEN_MARGIN );
	const int iWide = iPadding * 2 + iNameWide + vgui::scheme()->GetProportionalScaledValue( COLUMN_GAP ) + iFPSWide;
	const int iTall = iPadding * 2 + vgui::surface()->GetFontTall( m_hFont ) * rows.size();
	SetBounds( ScreenWidth() - iWide - iMargin, iMargin, iWide, iTall );

	g_iLeaderboardBottom = iMargin + iTall + iMargin;
}

void CHudFPSLeaderboard::Paint()
{
	DrawBox( 0, 0, GetWide(), GetTall(), m_BgColor, 1.0f );

	const int iPadding = vgui::scheme()->GetProportionalScaledValue( PADDING );
	const int iLineTall = vgui::surface()->GetFontTall( m_hFont );
	vgui::surface()->DrawSetTextFont( m_hFont );

	std::vector<const Row *> rows;
	AllRows( rows );

	int y = iPadding;
	for ( const Row *pRow : rows )
	{
		// Name on the left, FPS right-aligned.
		vgui::surface()->DrawSetTextColor( pRow->color );
		vgui::surface()->DrawSetTextPos( iPadding, y );
		vgui::surface()->DrawPrintText( pRow->szName, wcslen( pRow->szName ) );

		vgui::surface()->DrawSetTextPos( GetWide() - iPadding - UTIL_ComputeStringWidth( m_hFont, pRow->szFPS ), y );
		vgui::surface()->DrawPrintText( pRow->szFPS, wcslen( pRow->szFPS ) );

		y += iLineTall;
	}
}
