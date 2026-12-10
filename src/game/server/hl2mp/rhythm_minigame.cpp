/**
 * @file rhythm_minigame.cpp
 * @brief Server side of the rhythm minigame: starts it on a player's client and receives the score.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#include "cbase.h"
#include "rhythm_minigame.h"
#include "igamesystem.h"
#include "player.h"
#include "recipientfilter.h"
#include "tier1/utlstring.h"
#include "hl2mp_gamerules.h"

#include <algorithm>
#include <cmath>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

namespace
{
	struct ActiveMinigame
	{
		CHandle<CBasePlayer> hPlayer;
		CUtlString song;
		CUtlString difficulty;
		bool bFrozen = false;
		float flBotReleaseTime = 0.0f; ///< Bots can't play, so the server unfreezes them at this time.
		const char *pszPenaltyLabel = nullptr; ///< See RhythmMinigameOptions.
		int iTeam = TEAM_UNASSIGNED;           ///< Charged if the player disconnects first.
	};

	constexpr int FULL_SCORE = 100;

	CUtlVector<ActiveMinigame> s_activeMinigames;

	int FindActive( CBasePlayer *pPlayer )
	{
		FOR_EACH_VEC( s_activeMinigames, i )
		{
			if ( s_activeMinigames[i].hPlayer == pPlayer )
				return i;
		}
		return -1;
	}

	/// Removes the player from the active list and unfreezes them. Returns false if they weren't playing.
	bool EndMinigame( CBasePlayer *pPlayer, ActiveMinigame &ended )
	{
		const int index = FindActive( pPlayer );
		if ( index < 0 )
			return false;

		ended = s_activeMinigames[index];
		s_activeMinigames.FastRemove( index );
		if ( ended.bFrozen )
			pPlayer->RemoveFlag( FL_FROZEN );
		return true;
	}
}

void StartRhythmMinigame( CBasePlayer *pPlayer, const char *pszSong, const char *pszDifficulty, const RhythmMinigameOptions &options )
{
	if ( !pPlayer )
		return;

	// Bots can't play. All a minigame can do to them is freeze them.
	const bool bBot = pPlayer->IsFakeClient();
	if ( bBot && !options.bFreeze )
		return;

	int index = FindActive( pPlayer );
	if ( index < 0 )
		index = s_activeMinigames.AddToTail();

	ActiveMinigame &game = s_activeMinigames[index];

	// Restarting a frozen minigame as one that isn't.
	if ( game.bFrozen && !options.bFreeze )
		pPlayer->RemoveFlag( FL_FROZEN );

	game.hPlayer = pPlayer;
	game.song = pszSong[0] ? pszSong : "(random)";
	game.difficulty = pszDifficulty;
	game.bFrozen = options.bFreeze;
	game.pszPenaltyLabel = bBot ? nullptr : options.pszPenaltyLabel;	// bots never play, so never score
	game.iTeam = pPlayer->GetTeamNumber();
	game.flBotReleaseTime = bBot ? gpGlobals->curtime + options.flDuration : 0.0f;

	if ( options.bFreeze )
		pPlayer->AddFlag( FL_FROZEN );

	if ( bBot )
		return;

	CSingleUserRecipientFilter filter( pPlayer );
	filter.MakeReliable();
	UserMessageBegin( filter, "RhythmStart" );
		WRITE_STRING( pszSong );
		WRITE_STRING( pszDifficulty );
		WRITE_FLOAT( options.flDuration );
		WRITE_BOOL( options.bLocked );
		WRITE_BOOL( options.bFlashIn );
		WRITE_BOOL( options.bFreeze );
	MessageEnd();
}

namespace
{
	class CRhythmServerSystem : public CAutoGameSystemPerFrame
	{
	public:
		CRhythmServerSystem() : CAutoGameSystemPerFrame( "CRhythmServerSystem" ) {}

		void FrameUpdatePostEntityThink() override
		{
			FOR_EACH_VEC_BACK( s_activeMinigames, i )
			{
				const ActiveMinigame &game = s_activeMinigames[i];
				CBasePlayer *pPlayer = game.hPlayer;

				if ( !pPlayer )
				{
					// Disconnected: leaving early costs the full penalty.
					if ( game.pszPenaltyLabel )
						HL2MPRules()->AddTeamPoints( game.iTeam, -FULL_SCORE, game.pszPenaltyLabel );
					s_activeMinigames.FastRemove( i );
				}
				else if ( game.flBotReleaseTime > 0.0f && gpGlobals->curtime >= game.flBotReleaseTime )
				{
					pPlayer->RemoveFlag( FL_FROZEN );
					s_activeMinigames.FastRemove( i );
				}
			}
		}

		void LevelShutdownPostEntity() override
		{
			s_activeMinigames.RemoveAll();
		}
	};

	CRhythmServerSystem s_rhythmServerSystem;
}

CON_COMMAND_F( rhythm_start, "Start the rhythm minigame on yourself. Usage: rhythm_start <song> [difficulty]", FCVAR_CHEAT )
{
	CBasePlayer *pPlayer = UTIL_GetCommandClient();
	if ( !pPlayer )
	{
		Msg( "rhythm_start must be run by a player.\n" );
		return;
	}

	if ( args.ArgC() < 2 )
	{
		ClientPrint( pPlayer, HUD_PRINTCONSOLE, "Usage: rhythm_start <song> [difficulty]\n" );
		return;
	}

	StartRhythmMinigame( pPlayer, args.Arg( 1 ), args.ArgC() >= 3 ? args.Arg( 2 ) : "Hard" );
}

// Sent by the client when the minigame ends:
// rhythm_score <percent> <perfect> <great> <good> <miss> <holdsOk> <holdsDropped> <maxCombo>
CON_COMMAND( rhythm_score, "Sent by the client when the rhythm minigame ends." )
{
	CBasePlayer *pPlayer = UTIL_GetCommandClient();
	ActiveMinigame game;
	if ( !pPlayer || args.ArgC() < 9 || !EndMinigame( pPlayer, game ) )
		return;

	Msg( "[Rhythm] %s finished %s (%s): %.2f%%  Perfect %d  Great %d  Good %d  Miss %d  Holds %d/%d  Max combo %d\n",
		pPlayer->GetPlayerName(), game.song.Get(), game.difficulty.Get(),
		atof( args.Arg( 1 ) ), atoi( args.Arg( 2 ) ), atoi( args.Arg( 3 ) ), atoi( args.Arg( 4 ) ), atoi( args.Arg( 5 ) ),
		atoi( args.Arg( 6 ) ), atoi( args.Arg( 6 ) ) + atoi( args.Arg( 7 ) ), atoi( args.Arg( 8 ) ) );

	// The team pays for the part of the song the player missed, and gains for extra credit.
	if ( game.pszPenaltyLabel )
	{
		const float flPercent = std::max( static_cast<float>( atof( args.Arg( 1 ) ) ), 0.0f );
		const int iPoints = static_cast<int>( std::lround( flPercent ) ) - FULL_SCORE;
		if ( iPoints != 0 )
			HL2MPRules()->AddTeamPoints( pPlayer->GetTeamNumber(), iPoints, game.pszPenaltyLabel );
	}
}

// Sent by the client when the song can't be loaded, so the player doesn't stay frozen.
CON_COMMAND( rhythm_error, "Sent by the client when the rhythm minigame fails to load." )
{
	CBasePlayer *pPlayer = UTIL_GetCommandClient();
	ActiveMinigame game;
	if ( !pPlayer || !EndMinigame( pPlayer, game ) )
		return;

	Msg( "[Rhythm] %s couldn't play %s (%s): %s\n", pPlayer->GetPlayerName(), game.song.Get(), game.difficulty.Get(), args.ArgS() );
}
