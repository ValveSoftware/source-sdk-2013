/**
 * @file hl2mp_duel_wall.h
 * @brief An invisible solid box (duel_wall) that walls off an honor duel arena.
 *
 * Networked so clients predict their movement against it instead of walking in and
 * getting pulled back. Blocks players, bullets and physics objects.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_DUEL_WALL_H
#define HL2MP_DUEL_WALL_H

#ifdef CLIENT_DLL
	#define CDuelWall C_DuelWall
#endif

class CDuelWall : public CBaseEntity
{
	DECLARE_CLASS( CDuelWall, CBaseEntity );

public:
	DECLARE_NETWORKCLASS();

#ifndef CLIENT_DLL
	/// Creates a wall filling the box between the two world-space corners.
	static CDuelWall *Create( const Vector &vecMins, const Vector &vecMaxs );

	int UpdateTransmitState() override;
#endif
};

#endif // HL2MP_DUEL_WALL_H
