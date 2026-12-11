/**
 * @file c_rhythm_minigame.cpp
 * @brief Client side of the rhythm minigame: the overlay, input, audio, and score screen.
 *
 * Added for this mod; not part of Valve's Source SDK.
 *
 * The server sends the "RhythmStart" user message. This loads songs/<song>/<song>.sm
 * (or a random song from songs/), plays the song from sound/songs/<song>/, and shows the
 * game on the left half of the screen. The right half is left free for future use. When
 * the score screen closes, the score is sent back with "rhythm_score".
 */

#include "cbase.h"
#include "c_rhythm_minigame.h"
#include "rhythm_game.h"

#include "engine/IEngineSound.h"
#include "filesystem.h"
#include "hud_macros.h"
#include "ienginevgui.h"
#include "iinput.h"
#include "inputsystem/iinputsystem.h"
#include "igamesystem.h"
#include "tier1/fmtstr.h"
#include "tier1/utlbuffer.h"
#include <vgui/ISurface.h>
#include <vgui/IVGui.h>
#include <vgui_controls/Panel.h>

#include "tier0/valve_minmax_off.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "tier0/valve_minmax_on.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar rhythm_scroll_speed( "rhythm_scroll_speed", "1.0", FCVAR_ARCHIVE, "Rhythm minigame arrow speed, in screen heights per second." );
static ConVar rhythm_audio_offset( "rhythm_audio_offset", "0", FCVAR_ARCHIVE, "Rhythm minigame calibration in milliseconds. Raise it if notes feel early compared to the music." );

namespace Rhythm
{
namespace
{
	/// Seconds of scrolling before the music starts, so the first arrows can be seen coming.
	constexpr double LEAD_IN = 0.5;

	/// How long a judgment stays on screen.
	constexpr double JUDGMENT_DISPLAY_TIME = 0.6;

	/// How long the score stays up before closing itself in locked mode.
	constexpr double LOCKED_RESULTS_TIME = 3.0;

	/// How long the white flash takes to fade when flashing into the minigame.
	constexpr double FLASH_IN_TIME = 0.75;

	/// Keys for Left, Down, Up, Right.
	constexpr ButtonCode_t COLUMN_KEYS[NUM_COLUMNS] = { KEY_A, KEY_S, KEY_W, KEY_D };

	const Color COLUMN_COLORS[NUM_COLUMNS] =
	{
		Color( 255, 80, 170, 255 ),
		Color( 80, 200, 255, 255 ),
		Color( 120, 255, 120, 255 ),
		Color( 255, 200, 60, 255 ),
	};

	enum class Phase
	{
		Hidden,
		Playing,
		Results,
	};

	const char *JudgmentText( Judgment judgment )
	{
		switch ( judgment )
		{
		case Judgment::Perfect: return "PERFECT";
		case Judgment::Great:   return "GREAT";
		case Judgment::Good:    return "GOOD";
		case Judgment::Miss:    return "MISS";
		case Judgment::None:    break;
		}
		return "";
	}

	Color JudgmentColor( Judgment judgment )
	{
		switch ( judgment )
		{
		case Judgment::Perfect: return Color( 255, 255, 140, 255 );
		case Judgment::Great:   return Color( 100, 255, 100, 255 );
		case Judgment::Good:    return Color( 100, 180, 255, 255 );
		default:                return Color( 255, 70, 70, 255 );
		}
	}

	/// Finds the music file in sound/songs/<song>/. #MUSIC usually names an .ogg, which Source
	/// can't play, so the same name with .mp3 or .wav is also tried. Returns a path relative to sound/.
	std::string ResolveMusic( const std::string &song, const std::string &musicTag )
	{
		std::string fileName = musicTag;
		const size_t slash = fileName.find_last_of( "/\\" );
		if ( slash != std::string::npos )
			fileName.erase( 0, slash + 1 );

		const size_t dot = fileName.find_last_of( '.' );
		const std::string stem = ( dot == std::string::npos ) ? fileName : fileName.substr( 0, dot );

		const std::string folder = "songs/" + song + "/";
		for ( const std::string &candidate : { fileName, stem + ".mp3", stem + ".wav" } )
		{
			if ( !candidate.empty() && g_pFullFileSystem->FileExists( ( "sound/" + folder + candidate ).c_str(), "GAME" ) )
				return folder + candidate;
		}
		return std::string();
	}

	/// A pre-cut piece of a song, from sound/songs/<song>/clips/<start>_<length>.mp3
	/// (made by tools/make_rhythm_clips.py). The engine can't seek far into a sound,
	/// so starting partway through a song means playing one of these.
	struct Clip
	{
		std::string path;  ///< Relative to sound/.
		int start = 0;     ///< Seconds into the song.
		int length = 0;    ///< Seconds.
	};

	std::vector<Clip> ListClips( const std::string &song )
	{
		std::vector<Clip> clips;
		const std::string folder = "songs/" + song + "/clips/";

		FileFindHandle_t handle;
		for ( const char *name = g_pFullFileSystem->FindFirstEx( ( "sound/" + folder + "*.mp3" ).c_str(), "GAME", &handle ); name; name = g_pFullFileSystem->FindNext( handle ) )
		{
			Clip clip;
			if ( sscanf( name, "%d_%d", &clip.start, &clip.length ) == 2 && clip.start >= 0 && clip.length > 0 )
			{
				clip.path = folder + name;
				clips.push_back( std::move( clip ) );
			}
		}
		g_pFullFileSystem->FindClose( handle );
		return clips;
	}

	/// Every folder in songs/ (across all search paths), in no particular order.
	std::vector<std::string> ListSongs()
	{
		std::vector<std::string> songs;

		FileFindHandle_t handle;
		for ( const char *name = g_pFullFileSystem->FindFirstEx( "songs/*", "GAME", &handle ); name; name = g_pFullFileSystem->FindNext( handle ) )
		{
			if ( name[0] != '.' && g_pFullFileSystem->FindIsDirectory( handle ) )
				songs.emplace_back( name );
		}
		g_pFullFileSystem->FindClose( handle );

		std::sort( songs.begin(), songs.end() );
		songs.erase( std::unique( songs.begin(), songs.end() ), songs.end() );
		return songs;
	}

	/// Reads and parses songs/<song>/<song>.sm.
	bool LoadSong( const std::string &song, const std::string &difficulty, Chart &chart, std::string &error )
	{
		const std::string smPath = "songs/" + song + "/" + song + ".sm";
		CUtlBuffer buffer( 0, 0, CUtlBuffer::TEXT_BUFFER );
		if ( !g_pFullFileSystem->ReadFile( smPath.c_str(), "GAME", buffer ) )
		{
			error = "couldn't read " + smPath;
			return false;
		}

		const std::string text( static_cast<const char *>( buffer.Base() ), buffer.TellPut() );
		if ( !LoadChart( text, difficulty, chart, error ) )
		{
			error = smPath + ": " + error;
			return false;
		}
		return true;
	}

	/// Drops notes before startTime or that can't be fully judged before endTime, and cuts holds off at endTime.
	void TrimChart( Chart &chart, double startTime, double endTime )
	{
		auto &notes = chart.notes;
		notes.erase( std::remove_if( notes.begin(), notes.end(), [startTime, endTime]( const Note &note )
		{
			return note.time < startTime || note.time + WINDOW_GOOD > endTime;
		} ), notes.end() );

		for ( Note &note : notes )
			note.endTime = std::min( note.endTime, endTime );
	}

	/// Matches RhythmMinigameOptions on the server.
	struct StartOptions
	{
		double duration = 0.0;      ///< Including the lead-in. 0 plays the whole song.
		bool locked = false;        ///< No quitting, and the score screen closes by itself.
		bool flashIn = false;       ///< Flash white and fade into the minigame.
		bool takeOverInput = true;  ///< Block game input. Otherwise keys and the mouse still reach the game.
	};

	//-----------------------------------------------------------------------------
	// The overlay. It covers the screen (for the flash) but the game is drawn on the
	// left half; the right half is kept free for something else later.
	// It doesn't take VGUI input; keys arrive through MinigameKeyInput() from the client mode.
	//-----------------------------------------------------------------------------
	class CRhythmPanel : public vgui::Panel
	{
		DECLARE_CLASS_SIMPLE( CRhythmPanel, vgui::Panel );

	public:
		CRhythmPanel( vgui::VPANEL parent );

		/// An empty song picks a random one.
		void Start( const std::string &song, const std::string &difficulty, const StartOptions &options );
		void Stop();
		bool IsActive() const { return m_phase != Phase::Hidden; }
		bool IsTakingOverInput() const { return IsActive() && m_options.takeOverInput; }
		int KeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding );

	protected:
		void ApplySchemeSettings( vgui::IScheme *pScheme ) override;
		void OnThink() override;
		void Paint() override;

	private:
		double SongTime() const;
		void StopMusic();
		void ShowResults();
		void Close();
		void FailToLoad( const std::string &reason );

		void DrawArrow( float cx, float cy, float size, int column, const Color &color );
		void DrawCenteredText( vgui::HFont font, int x, int y, const Color &color, const char *text );
		void PaintPlaying();
		void PaintResults();
		int GameWide() { return GetWide() / 2; }

		Phase m_phase = Phase::Hidden;
		std::unique_ptr<Game> m_game;
		std::string m_song;
		std::string m_musicPath;

		StartOptions m_options;
		double m_flashEndTime = 0.0;
		double m_endSongTime = 0.0;     ///< Song time to stop at, or 0 to play the whole song.
		double m_resultsCloseTime = 0.0;

		double m_startTime = 0.0;   ///< Plat_FloatTime() at song time 0 (the music starts at m_songOffset).
		double m_songOffset = 0.0;  ///< Song time the music starts at, when playing a clip.
		bool m_musicStarted = false;
		int m_musicGuid = 0;

		int m_whiteTexture = -1;
		vgui::HFont m_fontLarge = vgui::INVALID_FONT;
		vgui::HFont m_fontSmall = vgui::INVALID_FONT;
	};

	CRhythmPanel::CRhythmPanel( vgui::VPANEL parent )
		: BaseClass( nullptr, "RhythmPanel" )
	{
		SetParent( parent );
		SetVisible( false );
		SetKeyBoardInputEnabled( false );
		SetMouseInputEnabled( false );
		SetPaintBackgroundEnabled( false );
		SetZPos( 1000 );

		m_whiteTexture = vgui::surface()->CreateNewTextureID();
		vgui::surface()->DrawSetTextureFile( m_whiteTexture, "vgui/white", true, false );

		m_fontLarge = vgui::surface()->CreateFont();
		m_fontSmall = vgui::surface()->CreateFont();
	}

	void CRhythmPanel::ApplySchemeSettings( vgui::IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );

		int screenWide, screenTall;
		vgui::surface()->GetScreenSize( screenWide, screenTall );
		SetBounds( 0, 0, screenWide, screenTall );

		vgui::surface()->SetFontGlyphSet( m_fontLarge, "Verdana", screenTall / 12, 900, 0, 0, vgui::ISurface::FONTFLAG_ANTIALIAS );
		vgui::surface()->SetFontGlyphSet( m_fontSmall, "Verdana", screenTall / 30, 700, 0, 0, vgui::ISurface::FONTFLAG_ANTIALIAS );
	}

	void CRhythmPanel::Start( const std::string &song, const std::string &difficulty, const StartOptions &options )
	{
		Stop();

		Chart chart;
		std::string error;
		std::string chosenSong = song;

		if ( song.empty() )
		{
			// Random order, then the first one that has the difficulty.
			std::vector<std::string> songs = ListSongs();
			std::shuffle( songs.begin(), songs.end(), std::mt19937( RandomInt( 0, INT_MAX ) ) );

			const auto found = std::find_if( songs.begin(), songs.end(), [&]( const std::string &candidate )
			{
				return LoadSong( candidate, difficulty, chart, error );
			} );

			if ( found == songs.end() )
			{
				FailToLoad( songs.empty() ? "no songs in songs/" : "no song in songs/ has a " + difficulty + " chart" );
				return;
			}
			chosenSong = *found;
		}
		else if ( !LoadSong( song, difficulty, chart, error ) )
		{
			FailToLoad( error );
			return;
		}

		// With a set duration, start at a random clip that is long enough and has notes in it.
		// The duration includes the lead-in, so it's the whole time the player is in the minigame.
		m_songOffset = 0.0;
		m_musicPath.clear();
		m_endSongTime = 0.0;
		if ( options.duration > 0.0 )
		{
			const double playTime = options.duration - LEAD_IN;

			std::vector<Clip> clips = ListClips( chosenSong );
			clips.erase( std::remove_if( clips.begin(), clips.end(), [&]( const Clip &clip )
			{
				const double start = clip.start;
				const double end = start + playTime;
				const bool hasNotes = std::any_of( chart.notes.begin(), chart.notes.end(), [&]( const Note &note )
				{
					return note.time >= start && note.time + WINDOW_GOOD <= end;
				} );
				return clip.length < playTime || !hasNotes;
			} ), clips.end() );

			if ( !clips.empty() )
			{
				const Clip &clip = clips[RandomInt( 0, static_cast<int>( clips.size() ) - 1 )];
				m_songOffset = clip.start;
				m_musicPath = clip.path;
			}

			m_endSongTime = m_songOffset + playTime;
			TrimChart( chart, m_songOffset, m_endSongTime );
		}

		m_options = options;
		m_flashEndTime = options.flashIn ? Plat_FloatTime() + FLASH_IN_TIME : 0.0;

		if ( m_musicPath.empty() )
			m_musicPath = ResolveMusic( chosenSong, chart.musicFile );
		if ( m_musicPath.empty() )
			Warning( "Rhythm: no playable music for '%s' in sound/songs/%s/ (#MUSIC is '%s'). Playing without music.\n",
				chosenSong.c_str(), chosenSong.c_str(), chart.musicFile.c_str() );
		else
			enginesound->PrecacheSound( m_musicPath.c_str(), true, true );

		m_song = chosenSong;
		m_game = std::make_unique<Game>( std::move( chart ) );
		m_startTime = Plat_FloatTime() + LEAD_IN - m_songOffset;
		m_musicStarted = false;
		m_phase = Phase::Playing;

		// Forget keys held when the minigame started, so their releases aren't missed by the game.
		if ( options.takeOverInput )
			input->ClearStates();

		InvalidateLayout( true, true );
		SetVisible( true );
		MoveToFront();
	}

	void CRhythmPanel::Stop()
	{
		StopMusic();
		m_game.reset();
		m_phase = Phase::Hidden;
		SetVisible( false );
	}

	void CRhythmPanel::FailToLoad( const std::string &reason )
	{
		Warning( "Rhythm: %s\n", reason.c_str() );
		engine->ServerCmd( ( "rhythm_error " + reason ).c_str() );
	}

	double CRhythmPanel::SongTime() const
	{
		return Plat_FloatTime() - m_startTime - rhythm_audio_offset.GetFloat() / 1000.0;
	}

	void CRhythmPanel::StopMusic()
	{
		if ( m_musicStarted && m_musicGuid != 0 && enginesound->IsSoundStillPlaying( m_musicGuid ) )
			enginesound->StopSoundByGuid( m_musicGuid );

		m_musicGuid = 0;
	}

	void CRhythmPanel::ShowResults()
	{
		StopMusic();
		m_game->MissRemaining();
		m_phase = Phase::Results;
		m_resultsCloseTime = Plat_FloatTime() + LOCKED_RESULTS_TIME;
	}

	void CRhythmPanel::Close()
	{
		const Results results = m_game->GetResults();
		engine->ServerCmd( CFmtStr( "rhythm_score %.2f %d %d %d %d %d %d %d", results.percent, results.perfect, results.great,
			results.good, results.miss, results.holdsOk, results.holdsDropped, results.maxCombo ) );

		Stop();
	}

	void CRhythmPanel::OnThink()
	{
		if ( m_phase == Phase::Results && m_options.locked && Plat_FloatTime() >= m_resultsCloseTime )
		{
			Close();
			return;
		}

		if ( m_phase != Phase::Playing )
			return;

		if ( !m_musicStarted && Plat_FloatTime() >= m_startTime + m_songOffset )
		{
			m_musicStarted = true;
			m_startTime = Plat_FloatTime() - m_songOffset; // re-anchor to when the sound was actually started

			if ( !m_musicPath.empty() )
			{
				enginesound->EmitAmbientSound( m_musicPath.c_str(), 1.0f );
				m_musicGuid = enginesound->GetGuidForLastSoundEmitted();
			}
		}

		const double songTime = SongTime();

		// When game input isn't blocked, the engine sends key releases only to the game
		// bind (e.g. -forward), not to us. So check whether held keys are still down.
		for ( int column = 0; column < NUM_COLUMNS; ++column )
		{
			if ( m_game->IsColumnHeld( column ) && !inputsystem->IsButtonDown( COLUMN_KEYS[column] ) )
				m_game->Release( column, songTime );
		}

		m_game->Update( songTime );

		if ( m_endSongTime > 0.0 )
		{
			if ( songTime >= m_endSongTime )
				ShowResults();
			return;
		}

		// Play the entire song: finish once the notes are done and the music has stopped.
		const bool notesDone = songTime > m_game->GetLastNoteTime() + WINDOW_GOOD;
		const bool musicDone = m_musicGuid == 0 || !enginesound->IsSoundStillPlaying( m_musicGuid );
		if ( m_musicStarted && notesDone && musicDone )
			ShowResults();
	}

	int CRhythmPanel::KeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding )
	{
		// Leave the console reachable.
		if ( pszCurrentBinding && !Q_stricmp( pszCurrentBinding, "toggleconsole" ) )
			return 1;

		if ( keynum == KEY_ESCAPE && !m_options.locked )
		{
			if ( down )
			{
				if ( m_phase == Phase::Playing )
					ShowResults();
				else if ( m_phase == Phase::Results )
					Close();
			}
			return 0;
		}

		if ( m_phase == Phase::Playing )
		{
			for ( int column = 0; column < NUM_COLUMNS; ++column )
			{
				if ( keynum != COLUMN_KEYS[column] )
					continue;

				if ( down )
					m_game->Press( column, SongTime() );
				else
					m_game->Release( column, SongTime() );
			}
		}

		return m_options.takeOverInput ? 0 : 1;
	}

	void CRhythmPanel::Paint()
	{
		if ( !m_game )
			return;

		vgui::surface()->DrawSetColor( 0, 0, 0, 210 );
		vgui::surface()->DrawFilledRect( 0, 0, GameWide(), GetTall() );

		if ( m_phase == Phase::Playing )
			PaintPlaying();
		else if ( m_phase == Phase::Results )
			PaintResults();

		// White flash over the whole screen, fading out.
		const double flashLeft = m_flashEndTime - Plat_FloatTime();
		if ( flashLeft > 0.0 )
		{
			vgui::surface()->DrawSetColor( 255, 255, 255, int( 255 * flashLeft / FLASH_IN_TIME ) );
			vgui::surface()->DrawFilledRect( 0, 0, GetWide(), GetTall() );
		}
	}

	void CRhythmPanel::PaintPlaying()
	{
		const float screenWide = GameWide();
		const float screenTall = GetTall();
		const float arrowSize = screenTall * 0.09f;
		const float laneSpacing = arrowSize * 1.15f;
		const float firstLaneX = ( screenWide - laneSpacing * ( NUM_COLUMNS - 1 ) ) * 0.5f;
		const float receptorY = screenTall * 0.15f;
		const float pixelsPerSecond = rhythm_scroll_speed.GetFloat() * screenTall;
		const double songTime = SongTime();

		const auto LaneX = [&]( int column ) { return firstLaneX + laneSpacing * column; };
		const auto NoteY = [&]( double time ) { return receptorY + float( time - songTime ) * pixelsPerSecond; };

		// Receptors: a gray outline that lights up while its key is held.
		for ( int column = 0; column < NUM_COLUMNS; ++column )
		{
			const bool held = m_game->IsColumnHeld( column );
			DrawArrow( LaneX( column ), receptorY, arrowSize, column, held ? Color( 230, 230, 230, 255 ) : Color( 120, 120, 120, 255 ) );
			DrawArrow( LaneX( column ), receptorY, arrowSize * 0.75f, column, Color( 0, 0, 0, 255 ) );
		}

		const auto &notes = m_game->GetChart().notes;
		const auto &states = m_game->GetStates();
		for ( size_t i = 0; i < notes.size(); ++i )
		{
			const Note &note = notes[i];
			const NoteState &state = states[i];

			float headY = NoteY( note.time );
			if ( headY > screenTall + arrowSize )
				break; // sorted by time, so the rest are below the screen too

			const bool hit = state.judgment != Judgment::None && state.judgment != Judgment::Miss;
			if ( hit && !state.holdActive )
				continue;

			if ( state.holdActive )
				headY = receptorY;

			Color color = COLUMN_COLORS[note.column];
			if ( state.judgment == Judgment::Miss || state.holdDropped )
				color = Color( 90, 90, 90, 255 );

			if ( note.isHold )
			{
				const float tailY = NoteY( note.endTime );
				if ( tailY < -arrowSize )
					continue;

				const float halfBody = arrowSize * 0.3f;
				vgui::surface()->DrawSetColor( color[0] / 2, color[1] / 2, color[2] / 2, 255 );
				vgui::surface()->DrawFilledRect( int( LaneX( note.column ) - halfBody ), int( headY ), int( LaneX( note.column ) + halfBody ), int( tailY ) );
			}
			else if ( headY < -arrowSize )
			{
				continue;
			}

			DrawArrow( LaneX( note.column ), headY, arrowSize, note.column, color );
		}

		if ( songTime - m_game->GetLastJudgmentTime() < JUDGMENT_DISPLAY_TIME && m_game->GetLastJudgment() != Judgment::None )
		{
			const int centerY = int( screenTall * 0.45f );
			DrawCenteredText( m_fontLarge, int( screenWide / 2 ), centerY, JudgmentColor( m_game->GetLastJudgment() ), JudgmentText( m_game->GetLastJudgment() ) );

			if ( m_game->GetCombo() > 1 )
				DrawCenteredText( m_fontSmall, int( screenWide / 2 ), centerY + int( screenTall / 10 ), Color( 255, 255, 255, 255 ), CFmtStr( "%d combo", m_game->GetCombo() ) );
		}
	}

	void CRhythmPanel::PaintResults()
	{
		const Results results = m_game->GetResults();
		const Chart &chart = m_game->GetChart();
		const int centerX = GameWide() / 2;
		const int lineTall = GetTall() / 18;
		int y = GetTall() / 8;

		const Color white( 255, 255, 255, 255 );
		DrawCenteredText( m_fontSmall, centerX, y, white, CFmtStr( "%s (%s)", chart.title.empty() ? m_song.c_str() : chart.title.c_str(), chart.difficulty.c_str() ) );
		y += lineTall;
		DrawCenteredText( m_fontLarge, centerX, y, Color( 255, 255, 140, 255 ), CFmtStr( "%.2f%%", results.percent ) );
		y += lineTall * 2;

		DrawCenteredText( m_fontSmall, centerX, y, JudgmentColor( Judgment::Perfect ), CFmtStr( "Perfect  %d", results.perfect ) );
		y += lineTall;
		DrawCenteredText( m_fontSmall, centerX, y, JudgmentColor( Judgment::Great ), CFmtStr( "Great  %d", results.great ) );
		y += lineTall;
		DrawCenteredText( m_fontSmall, centerX, y, JudgmentColor( Judgment::Good ), CFmtStr( "Good  %d", results.good ) );
		y += lineTall;
		DrawCenteredText( m_fontSmall, centerX, y, JudgmentColor( Judgment::Miss ), CFmtStr( "Miss  %d", results.miss ) );
		y += lineTall;
		DrawCenteredText( m_fontSmall, centerX, y, white, CFmtStr( "Holds  %d / %d", results.holdsOk, results.holdsOk + results.holdsDropped ) );
		y += lineTall;
		DrawCenteredText( m_fontSmall, centerX, y, white, CFmtStr( "Max combo  %d", results.maxCombo ) );
		y += lineTall * 2;

		if ( !m_options.locked )
			DrawCenteredText( m_fontSmall, centerX, y, Color( 160, 160, 160, 255 ), "Press Escape to close" );
	}

	/// Temporary arrow: a triangle head on a rectangular stem, rotated to face the column's direction.
	void CRhythmPanel::DrawArrow( float cx, float cy, float size, int column, const Color &color )
	{
		// Unit arrow pointing up, centered on the origin. Two convex pieces, since polygons are drawn as fans.
		static const Vector2D HEAD[] = { { 0.0f, -0.5f }, { 0.5f, 0.0f }, { -0.5f, 0.0f } };
		static const Vector2D STEM[] = { { -0.2f, 0.0f }, { 0.2f, 0.0f }, { 0.2f, 0.5f }, { -0.2f, 0.5f } };

		const auto Transform = [&]( const Vector2D &point )
		{
			Vector2D rotated;
			switch ( column )
			{
			case 0:  rotated = Vector2D( point.y, -point.x ); break;  // left
			case 1:  rotated = Vector2D( -point.x, -point.y ); break; // down
			case 3:  rotated = Vector2D( -point.y, point.x ); break;  // right
			default: rotated = point; break;                          // up
			}
			return Vector2D( cx + rotated.x * size, cy + rotated.y * size );
		};

		vgui::surface()->DrawSetTexture( m_whiteTexture );
		vgui::surface()->DrawSetColor( color );

		vgui::Vertex_t verts[4];
		for ( int i = 0; i < 3; ++i )
			verts[i].Init( Transform( HEAD[i] ) );
		vgui::surface()->DrawTexturedPolygon( 3, verts );

		for ( int i = 0; i < 4; ++i )
			verts[i].Init( Transform( STEM[i] ) );
		vgui::surface()->DrawTexturedPolygon( 4, verts );
	}

	/// Draws UTF-8 text horizontally centered on x.
	void CRhythmPanel::DrawCenteredText( vgui::HFont font, int x, int y, const Color &color, const char *text )
	{
		wchar_t wide[256];
		V_UTF8ToUnicode( text, wide, sizeof( wide ) );

		int textWide, textTall;
		vgui::surface()->GetTextSize( font, wide, textWide, textTall );

		vgui::surface()->DrawSetTextFont( font );
		vgui::surface()->DrawSetTextColor( color );
		vgui::surface()->DrawSetTextPos( x - textWide / 2, y );
		vgui::surface()->DrawPrintText( wide, V_wcslen( wide ) );
	}

	CRhythmPanel *s_pPanel = nullptr;

	void __MsgFunc_RhythmStart( bf_read &msg )
	{
		char song[256];
		char difficulty[64];
		msg.ReadString( song, sizeof( song ) );
		msg.ReadString( difficulty, sizeof( difficulty ) );
		StartOptions options;
		options.duration = msg.ReadFloat();
		options.locked = msg.ReadOneBit() != 0;
		options.flashIn = msg.ReadOneBit() != 0;
		options.takeOverInput = msg.ReadOneBit() != 0;

		if ( !s_pPanel )
			s_pPanel = new CRhythmPanel( enginevgui->GetPanel( PANEL_CLIENTDLL ) );

		s_pPanel->Start( song, difficulty, options );
	}

	class CRhythmSystem : public CAutoGameSystem
	{
	public:
		CRhythmSystem() : CAutoGameSystem( "CRhythmSystem" ) {}

		bool Init() override
		{
			HOOK_MESSAGE( RhythmStart );
			return true;
		}

		void LevelShutdownPreEntity() override
		{
			if ( s_pPanel )
				s_pPanel->Stop();
		}

		void Shutdown() override
		{
			if ( s_pPanel )
			{
				s_pPanel->MarkForDeletion();
				s_pPanel = nullptr;
			}
		}
	};

	CRhythmSystem s_rhythmSystem;
}

bool IsMinigameActive()
{
	return s_pPanel && s_pPanel->IsActive();
}

bool IsMinigameTakingOverInput()
{
	return s_pPanel && s_pPanel->IsTakingOverInput();
}

int MinigameKeyInput( int down, ButtonCode_t keynum, const char *pszCurrentBinding )
{
	return s_pPanel ? s_pPanel->KeyInput( down, keynum, pszCurrentBinding ) : 1;
}
}
