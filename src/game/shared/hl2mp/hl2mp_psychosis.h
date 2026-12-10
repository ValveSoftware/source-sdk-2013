/**
 * @file hl2mp_psychosis.h
 * @brief Shared data for the psychosis grenade: the user message name and the
 * models its hallucinations use. The server precaches these models so the
 * client can show them.
 *
 * Added for this mod; not part of Valve's Source SDK.
 */

#ifndef HL2MP_PSYCHOSIS_H
#define HL2MP_PSYCHOSIS_H
#ifdef _WIN32
#pragma once
#endif

namespace HL2MPPsychosis
{
	/// User message sent to a player who saw a psychosis grenade go off. No payload.
	constexpr const char *MESSAGE = "Psychosis";

	/// Models a hallucination can be.
	inline constexpr const char *MODELS[] =
	{
		"models/zombie/classic.mdl",
		"models/zombie/fast.mdl",
		"models/zombie/poison.mdl",
		"models/headcrabclassic.mdl",
		"models/headcrabblack.mdl",
		"models/antlion.mdl",
		"models/combine_soldier.mdl",
		"models/combine_super_soldier.mdl",
		"models/police.mdl",
		"models/stalker.mdl",
		"models/gman_high.mdl",
		"models/humans/group03/male_07.mdl",
		"models/humans/group03/female_01.mdl",
		"models/props_c17/doll01.mdl",
		"models/props_junk/watermelon01.mdl",
	};
}

#endif // HL2MP_PSYCHOSIS_H
