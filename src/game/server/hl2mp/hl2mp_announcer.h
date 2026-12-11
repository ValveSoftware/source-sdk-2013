/**
 * @file hl2mp_announcer.h
 * @brief Map-wide announcer sounds: round wins, negative team scores, Cain tax and dominations.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_ANNOUNCER_H
#define HL2MP_ANNOUNCER_H
#ifdef _WIN32
#pragma once
#endif

class CBasePlayer;

/// Precaches every announcer sound. Called from the game rules' Precache.
void Announcer_Precache();

/// Plays a sound script entry for everyone, not positioned. Returns its length in seconds.
float Announcer_Play( const char *pszSound );

/// Counts kills between players; three kills on the same player without them killing back is a domination.
void Announcer_PlayerKilled( CBasePlayer *pKiller, CBasePlayer *pVictim );

/// Forgets a leaving player's kill counts.
void Announcer_PlayerLeft( CBasePlayer *pPlayer );

#endif // HL2MP_ANNOUNCER_H
