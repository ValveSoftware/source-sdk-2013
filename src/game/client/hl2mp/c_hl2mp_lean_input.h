/**
 * @file c_hl2mp_lean_input.h
 * @brief +leanleft / +leanright keys. Hold to lean, or tap to toggle when cl_lean_toggle is 1.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef C_HL2MP_LEAN_INPUT_H
#define C_HL2MP_LEAN_INPUT_H
#ifdef _WIN32
#pragma once
#endif

namespace HL2MPLeanInput
{
	/// IN_LEANLEFT / IN_LEANRIGHT bits for the next user command.
	int GetButtonBits();
}

#endif // C_HL2MP_LEAN_INPUT_H
