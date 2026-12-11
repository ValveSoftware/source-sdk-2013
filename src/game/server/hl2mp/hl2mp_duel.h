/**
 * @file hl2mp_duel.h
 * @brief Honor duels: the duel item (weapon_duel) pulls two players into a walled-off arena.
 *
 * Clicking with the item opens a list of players. Picking one uses up the item and starts
 * the duel: an arena is walled off in the biggest open spot found on the map, both players
 * are put in it a random distance apart with their backs to each other, frozen for a 3-2-1
 * countdown, then fight with whatever they carry. Nobody else can hurt them or be hurt by
 * them. The winner goes back to where they were, fully healed. After 60 seconds both die.
 * One duel at a time.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_DUEL_H
#define HL2MP_DUEL_H

#include <optional>

class CBasePlayer;
class CBaseEntity;

/// Shows the challenger the list of players they can duel (or why they can't).
void HonorDuel_OpenMenu( CBasePlayer *pChallenger );

/// Handles a "menuselect" client command. Returns false if the player has no duel menu open.
bool HonorDuel_MenuSelect( CBasePlayer *pPlayer, int iSlot );

/// Whether the victim can be hurt by the attacker because of a duel, or nullopt if duels don't decide it.
/// Duelists can always hurt each other (even teammates), and can't hurt or be hurt by anyone else.
std::optional<bool> HonorDuel_CanTakeDamage( CBasePlayer *pVictim, CBaseEntity *pAttacker );

#endif // HL2MP_DUEL_H
