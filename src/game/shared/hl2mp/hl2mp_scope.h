/**
 * @file hl2mp_scope.h
 * @brief Interface for weapons with a sniper scope, so the HUD can draw the scope overlay.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_SCOPE_H
#define HL2MP_SCOPE_H
#ifdef _WIN32
#pragma once
#endif

class IHL2MPScopedWeapon
{
public:
	/// True while the scope overlay should cover the screen.
	virtual bool IsScoped() const = 0;

protected:
	~IHL2MPScopedWeapon() = default;
};

#endif // HL2MP_SCOPE_H
