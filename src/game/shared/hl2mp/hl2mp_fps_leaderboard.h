/**
 * @file hl2mp_fps_leaderboard.h
 * @brief Shared names for the FPS leaderboard. Each client measures its own
 * frame rate and reports it to the server once a second as a KeyValues
 * command, which players can't send from the console; the server sends everyone's numbers to all clients with the
 * FPSLeaderboard user message, and the HUD shows them in the top-right corner.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_FPS_LEADERBOARD_H
#define HL2MP_FPS_LEADERBOARD_H
#ifdef _WIN32
#pragma once
#endif

namespace HL2MPFPSLeaderboard
{
	/// Client -> server KeyValues command, holding the frame rate in REPORT_KEY_FPS.
	constexpr const char *REPORT_COMMAND = "FPSReport";
	constexpr const char *REPORT_KEY_FPS = "fps";

	/// Server -> clients: byte count, then per player a byte entity index and a short FPS.
	constexpr const char *MESSAGE = "FPSLeaderboard";

	/// Seconds between reports, and between leaderboard updates.
	constexpr float UPDATE_INTERVAL = 1.0f;

	/// Server -> clients each second of a round: short Red's FPS points, short Blue's
	/// (hl2mp_team_bonuses.cpp). Shown under the leaderboard instead of as popups.
	constexpr const char *POINTS_MESSAGE = "FPSPoints";

	/// Reported numbers are clamped to this.
	constexpr int MAX_FPS = 9999;
}

#ifndef CLIENT_DLL
class CBasePlayer;
class KeyValues;

/// Stores the player's report if this is an FPS report. Returns false for other commands.
bool FPSLeaderboard_HandleKeyValues( CBasePlayer *pPlayer, KeyValues *pKeyValues );

/// The player's last reported frame rate, or -1 if they haven't reported one (e.g. bots).
int FPSLeaderboard_GetFPS( CBasePlayer *pPlayer );
#endif

#ifdef CLIENT_DLL
/// Screen y just below the leaderboard, or 0 when it isn't showing. The kill feed starts below this.
int FPSLeaderboard_GetBottom();
#endif

#endif // HL2MP_FPS_LEADERBOARD_H
