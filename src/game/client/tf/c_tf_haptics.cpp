//========= Copyright Valve Corporation, All rights reserved. ============//
// NVNT haptic manager for tf2
#include "cbase.h"
#include "c_tf_haptics.h"
#include "c_tf_player.h"
// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// for full cloak effect

C_TFHaptics::C_TFHaptics()
{
	memset(this, 0, sizeof(C_TFHaptics));
}

void C_TFHaptics::Revert() {}
void C_TFHaptics::HapticsThink(C_TFPlayer *player) {}

class C_TFHapticsInternal : public C_TFHaptics
{
public:
	C_TFHapticsInternal() : C_TFHaptics() {};
};

static C_TFHapticsInternal tfInternalHaptics;

C_TFHaptics &tfHaptics = *((C_TFHaptics*)&tfInternalHaptics);
