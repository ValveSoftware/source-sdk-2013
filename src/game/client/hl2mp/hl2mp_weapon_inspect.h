/**
 * @file hl2mp_weapon_inspect.h
 * @brief Client-side weapon inspect: plays a keyframed "look at your weapon"
 * motion by moving the viewmodel in code, since our viewmodels have no inspect
 * animations. The "inspect" command (G) starts it on any weapon that derives
 * from IInspectableWeapon. Firing, reloading or switching weapons cancels it.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_WEAPON_INSPECT_H
#define HL2MP_WEAPON_INSPECT_H
#ifdef _WIN32
#pragma once
#endif

class C_BaseCombatWeapon;

/// One pose of an inspect animation, relative to the normal viewmodel position.
struct InspectKey
{
	float flTime;
	Vector vecOffset;	///< x forward, y left, z up
	QAngle angRotation;	///< rotation about the pivot
};

/// Plays one weapon's inspect keys. The first and last keys should be the rest pose.
class CWeaponInspect
{
public:
	/// vecPivot is where the hand holds the weapon in viewmodel space; rotations happen about it.
	template <size_t N>
	CWeaponInspect( const InspectKey ( &keys )[N], const Vector &vecPivot ) : m_pKeys( keys ), m_nKeys( N ), m_vecPivot( vecPivot ) {}

	/// Starts unless the weapon is busy (attacking, reloading or just drawn).
	void Start( C_BaseCombatWeapon *pWeapon );

	/// Call from the weapon's AddViewmodelBob. Cancels if the weapon became busy.
	void Apply( C_BaseCombatWeapon *pWeapon, Vector &origin, QAngle &angles );

private:
	const InspectKey *m_pKeys;
	size_t m_nKeys;
	Vector m_vecPivot;
	float m_flStart = -1.0f;
};

/// Weapons that can be inspected.
class IInspectableWeapon
{
public:
	virtual void StartInspect() = 0;
};

#endif // HL2MP_WEAPON_INSPECT_H
