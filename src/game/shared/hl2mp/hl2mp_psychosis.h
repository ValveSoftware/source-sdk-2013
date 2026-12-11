/**
 * @file hl2mp_psychosis.h
 * @brief Shared data for the psychosis grenade: the user message name, the
 * models its hallucinations use, and the sounds victims hear. The server
 * precaches all of these so the client can use them.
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

	/// User message sent to everyone when the round ends: psychosis wears off. No payload.
	constexpr const char *CURE_MESSAGE = "PsychosisCure";

	/// How a phantom gets around.
	enum class Gait
	{
		Run,	///< Its run animation.
		Walk,	///< Its walk animation (models that can't run).
		None,	///< No animation: props, which only stand or glide toward you.
	};

	/// Most sounds a phantom has.
	constexpr int MAX_PHANTOM_SOUNDS = 3;

	/// A thing a hallucination can be.
	struct PhantomType
	{
		const char *pszModel;
		Gait gait;
		const char *sounds[MAX_PHANTOM_SOUNDS];	///< One may play when it appears. Unused slots are nullptr.
		const char *pszMoveSequence = nullptr;	///< Sequence to move with, for models whose run/walk activity isn't found.
	};

	inline constexpr PhantomType PHANTOMS[] =
	{
		{ "models/zombie/classic.mdl", Gait::Walk, { "npc/zombie/zombie_alert1.wav", "npc/zombie/zombie_alert3.wav", "npc/zombie/zombie_voice_idle6.wav" } },
		{ "models/zombie/fast.mdl", Gait::Run, { "npc/fast_zombie/fz_scream1.wav", "npc/fast_zombie/fz_alert_close1.wav", "npc/fast_zombie/fz_frenzy1.wav" } },
		{ "models/zombie/poison.mdl", Gait::Walk, { "npc/zombie_poison/pz_alert1.wav", "npc/zombie_poison/pz_alert2.wav" } },
		{ "models/headcrabclassic.mdl", Gait::Run, { "npc/headcrab/alert1.wav", "npc/headcrab/attack1.wav" } },
		{ "models/headcrabblack.mdl", Gait::Run, { "npc/headcrab_poison/ph_scream1.wav", "npc/headcrab_poison/ph_warning1.wav" } },
		{ "models/antlion.mdl", Gait::Run, { "npc/antlion/idle1.wav", "npc/antlion/attack_single1.wav" } },
		{ "models/combine_soldier.mdl", Gait::Run, { "npc/combine_soldier/vo/contact.wav", "npc/combine_soldier/vo/contactconfim.wav", "npc/combine_soldier/vo/gosharp.wav" } },
		{ "models/combine_super_soldier.mdl", Gait::Run, { "npc/combine_soldier/vo/targetmyradial.wav", "npc/combine_soldier/vo/contact.wav" } },
		{ "models/police.mdl", Gait::Run, { "npc/metropolice/vo/thereheis.wav", "npc/metropolice/vo/movealong.wav", "npc/metropolice/vo/takecover.wav" } },
		{ "models/stalker.mdl", Gait::Walk, { "npc/stalker/go_alert2.wav", "npc/stalker/go_alert2a.wav" } },
		{ "models/gman_high.mdl", Gait::Walk, { "vo/gman_misc/gman_riseshine.wav", "vo/gman_misc/gman_02.wav", "vo/gman_misc/gman_04.wav" }, "walk_all_Moderate" },
		{ "models/humans/group03/male_07.mdl", Gait::Run, { "vo/npc/male01/overhere01.wav", "vo/npc/male01/hi01.wav", "vo/npc/male01/help01.wav" } },
		{ "models/humans/group03/female_01.mdl", Gait::Run, { "vo/npc/female01/overhere01.wav", "vo/npc/female01/help01.wav" } },
		{ "models/props_c17/doll01.mdl", Gait::None, {} },
		{ "models/props_junk/watermelon01.mdl", Gait::None, {} },
	};

	/// A gun a victim hears firing somewhere: its sound, how many shots, and the time between them.
	struct FakeGun
	{
		const char *pszShot;
		int nMinShots;
		int nMaxShots;
		float flInterval;
	};

	inline constexpr FakeGun FAKE_GUNS[] =
	{
		{ "weapons/smg1/smg1_fire1.wav", 4, 9, 0.08f },
		{ "weapons/ar2/fire1.wav", 3, 7, 0.1f },
		{ "weapons/pistol/pistol_fire2.wav", 1, 4, 0.3f },
		{ "weapons/357/357_fire2.wav", 1, 2, 0.8f },
		{ "weapons/shotgun/shotgun_fire7.wav", 1, 2, 0.9f },
	};

	/// Bullets hitting near the victim after fake gunfire.
	inline constexpr const char *FAKE_IMPACTS[] =
	{
		"physics/concrete/concrete_impact_bullet1.wav",
		"physics/concrete/concrete_impact_bullet2.wav",
		"physics/concrete/concrete_impact_bullet3.wav",
		"weapons/fx/rics/ric1.wav",
		"weapons/fx/rics/ric3.wav",
		"weapons/fx/nearmiss/bulletltor03.wav",
		"weapons/fx/nearmiss/bulletltor05.wav",
	};

	/// Someone reloading nearby.
	inline constexpr const char *FAKE_RELOADS[] =
	{
		"weapons/smg1/smg1_reload.wav",
		"weapons/pistol/pistol_reload1.wav",
		"weapons/shotgun/shotgun_reload1.wav",
		"weapons/ar2/ar2_reload.wav",
	};

	/// A grenade bouncing toward the victim, then ticking.
	inline constexpr const char *FAKE_GRENADE_BOUNCES[] =
	{
		"physics/metal/metal_grenade_impact_hard1.wav",
		"physics/metal/metal_grenade_impact_hard2.wav",
	};
	constexpr const char *FAKE_GRENADE_TICK = "weapons/grenade/tick1.wav";

	/// Footsteps running up behind the victim, or someone landing nearby.
	inline constexpr const char *FAKE_FOOTSTEPS[] =
	{
		"player/footsteps/concrete1.wav",
		"player/footsteps/concrete2.wav",
		"player/footsteps/concrete3.wav",
		"player/footsteps/concrete4.wav",
	};

	/// Voices from somewhere out of sight.
	inline constexpr const char *FAKE_VOICES[] =
	{
		"vo/npc/male01/behindyou01.wav",
		"vo/npc/male01/behindyou02.wav",
		"vo/npc/male01/watchout.wav",
		"vo/npc/male01/runforyourlife01.wav",
		"vo/npc/male01/headcrabs01.wav",
		"vo/npc/male01/zombies01.wav",
		"vo/npc/female01/behindyou01.wav",
		"vo/npc/female01/watchout.wav",
		"vo/npc/female01/runforyourlife01.wav",
		"vo/npc/female01/headcrabs01.wav",
		"npc/combine_soldier/vo/contact.wav",
		"npc/metropolice/vo/thereheis.wav",
		"vo/gman_misc/gman_riseshine.wav",
		"vo/gman_misc/gman_03.wav",
	};

	/// The djinn's lightning sound.
	constexpr const char *FAKE_LIGHTNING = "djinn/lightning.wav";

	/// Calls f( pszSound ) for every sound above, for precaching.
	template <typename F>
	void ForEachSound( F f )
	{
		for ( const PhantomType &phantom : PHANTOMS )
		{
			for ( const char *pszSound : phantom.sounds )
			{
				if ( pszSound )
					f( pszSound );
			}
		}
		for ( const FakeGun &gun : FAKE_GUNS )
			f( gun.pszShot );
		for ( const char *pszSound : FAKE_IMPACTS )
			f( pszSound );
		for ( const char *pszSound : FAKE_RELOADS )
			f( pszSound );
		for ( const char *pszSound : FAKE_GRENADE_BOUNCES )
			f( pszSound );
		f( FAKE_GRENADE_TICK );
		for ( const char *pszSound : FAKE_FOOTSTEPS )
			f( pszSound );
		for ( const char *pszSound : FAKE_VOICES )
			f( pszSound );
		f( FAKE_LIGHTNING );
	}
}

#ifndef CLIENT_DLL
class CBasePlayer;

/// True if the player has been hit by a psychosis grenade this round.
bool Psychosis_IsAffected( CBasePlayer *pPlayer );

/// Ends everyone's psychosis (at the end of a round).
void Psychosis_CureAll();
#endif

#endif // HL2MP_PSYCHOSIS_H
