/**
 * @file hl2mp_fps_leaderboard.h
 * @brief Shared names for the FPS leaderboard. Each client measures its own
 * frame rate and reports it to the server once a second with the fps_report
 * command; the server sends everyone's numbers to all clients with the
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
	/// Client -> server: "fps_report <fps>".
	constexpr const char *REPORT_COMMAND = "fps_report";

	/// Server -> clients: byte count, then per player a byte entity index and a short FPS.
	constexpr const char *MESSAGE = "FPSLeaderboard";

	/// Seconds between reports, and between leaderboard updates.
	constexpr float UPDATE_INTERVAL = 1.0f;

	/// Reported numbers are clamped to this.
	constexpr int MAX_FPS = 9999;
}

#ifdef CLIENT_DLL
/// Screen y just below the leaderboard, or 0 when it isn't showing. The kill feed starts below this.
int FPSLeaderboard_GetBottom();
#endif

#endif // HL2MP_FPS_LEADERBOARD_H
