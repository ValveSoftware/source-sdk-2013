#include "cbase.h"

#ifdef CLIENT_DLL
	#include "tier3/tier3.h"
	#include "iviewrender.h"
	#include "inputsystem/iinputsystem.h"
	#include "vgui/IInputInternal.h"
	#include "c_basecombatweapon.h"
	#include "c_baseplayer.h"
	#include "haptics/ihaptics.h"
	#include "hud_macros.h"
	#include "iclientvehicle.h"
	#include "c_prop_vehicle.h"
	#include "prediction.h"
	#include "activitylist.h"
#ifdef TERROR
	#include "ClientTerrorPlayer.h"
#endif
extern vgui::IInputInternal *g_InputInternal;
#else
	#include "usermessages.h"
#endif

#include "haptics/haptic_utils.h"
#include "haptics/haptic_msgs.h"

#ifndef TERROR
#ifndef FCVAR_RELEASE
#define FCVAR_RELEASE 0
#endif
#endif

#ifdef CLIENT_DLL 
ConVar hap_HasDevice	( "hap_HasDevice", "0", FCVAR_USERINFO/*|FCVAR_HIDDEN*/, "falcon is connected" );

#endif

void HapticSendWeaponAnim(CBaseCombatWeapon* weapon, int iActivity)
{
	//ignore idle
	if(iActivity == ACT_VM_IDLE)
		return;
	
	#if defined( CLIENT_DLL )
	//if(hap_PrintEvents.GetBool())
	//	Msg("Client Activity :%s %s %s\n",weapon->GetName(),"Activities",VarArgs("%i",iActivity));
	if ( weapon->IsPredicted() )
		haptics->ProcessHapticWeaponActivity(weapon->GetName(),iActivity);
	#else
	if( !weapon->IsPredicted() && weapon->GetOwner() && weapon->GetOwner()->IsPlayer())
	{
		HapticMsg_SendWeaponAnim( ToBasePlayer(weapon->GetOwner()), iActivity );
	}
	#endif
}


void HapticSetDrag(CBasePlayer* pPlayer, float drag)
{
#ifdef CLIENT_DLL
	haptics->SetDrag(drag);
#else
	HapticMsg_SetDrag( pPlayer, drag );
#endif
}

#ifdef CLIENT_DLL
void HapticsHandleMsg_HapSetDrag( float drag )
{
	haptics->SetDrag(drag);
}
#endif

void HapticSetConstantForce(CBasePlayer* pPlayer, Vector force)
{
#ifdef CLIENT_DLL
	haptics->SetConstantForce(force);
#else
	HapticMsg_SetConstantForce( pPlayer, force );
#endif
}

#ifdef CLIENT_DLL

void ConnectHaptics(CreateInterfaceFn appFactory)
{
	haptics = new CHapticsStubbed;
	HookHapticMessages();
}

void DisconnectHaptics()
{
	haptics->ShutdownHaptics();
	if(pFalconModule)
	{
		Sys_UnloadModule(pFalconModule);
		pFalconModule = 0;
	}else{
		// delete the stub.
		delete static_cast<CHapticsStubbed *>( haptics );
	}
	haptics = NULL;
}

void HapticsHandleMsg_HapSetConst( Vector const &constant ) {}
void HapticsHandleMsg_SPHapWeapEvent( int iActivity ) {}
void HapticsHandleMsg_HapPunch( QAngle const &angle ) {}
void HapticsHandleMsg_HapDmg( float pitch, float yaw, float damage, int damageType ) {}
void HapticsHandleMsg_HapMeleeContact() {}
void UpdateAvatarEffect(void) {}

#endif


#ifndef CLIENT_DLL
void HapticsDamage(CBasePlayer* pPlayer, const CTakeDamageInfo &info)
{
#if !defined(TF_DLL) && !defined(CSTRIKE_DLL)
	if(!pPlayer->HasHaptics())
		return;// do not send to non haptic users.

	Vector DamageDirection(0,0,0);
	CBaseEntity *eInflictor = info.GetInflictor();
	// Pat: nuero toxix crash fix
	if(!eInflictor) {
		return;
	}
	// Player Data
	Vector playerPosition = pPlayer->GetLocalOrigin();
	Vector inflictorPosition = eInflictor->GetLocalOrigin();

	Vector posWithDir = playerPosition + (playerPosition - inflictorPosition);
	pPlayer->WorldToEntitySpace(posWithDir, &DamageDirection);
	QAngle dir(0,0,0);
	VectorAngles(DamageDirection, dir);
	float yawAngle = dir[YAW];
	float pitchAngle = dir[PITCH];

	int bitDamageType = info.GetDamageType();

	if(bitDamageType & DMG_FALL)
	{
		pitchAngle = ((float)-90.0); // coming from beneath
	}
	else if(bitDamageType & DMG_BURN && (bitDamageType & ~DMG_BURN)==0)
	{
		// just burn, use the z axis here.
		pitchAngle = 0.0;
	}
#ifdef TERROR
	else if(
		(bitDamageType & ( DMG_PARALYZE | DMG_NERVEGAS | DMG_POISON | DMG_RADIATION | DMG_DROWNRECOVER | DMG_ACID | DMG_SLOWBURN ) ) && 
		(bitDamageType & ~( DMG_PARALYZE | DMG_NERVEGAS | DMG_POISON | DMG_RADIATION | DMG_DROWNRECOVER | DMG_ACID | DMG_SLOWBURN ) )==0 )
	{
		// it is time based. and should not really do a punch.
		return;
	}
#endif
	
	float sendDamage = info.GetDamage();

	if(sendDamage>0.0f)
	{
		HapticMsg_HapDmg( pPlayer, pitchAngle, -yawAngle, sendDamage, bitDamageType );
	}
#endif
}

void HapticPunch(CBasePlayer* pPlayer, float x, float y, float z)
{
	HapticMsg_Punch( pPlayer, x, y, z );
}

void HapticMeleeContact(CBasePlayer* pPlayer)
{
	HapticMsg_MeleeContact( pPlayer );
}



#endif // NOT CLIENT_DLL

void HapticProcessSound(const char* soundname, int entIndex)
{
#ifdef CLIENT_DLL
	if (prediction->InPrediction() && prediction->IsFirstTimePredicted())
	{
		bool local = false;
		C_BaseEntity *ent = C_BaseEntity::Instance( entIndex );
		if(ent)
			local = (entIndex == -1  || ent == C_BasePlayer::GetLocalPlayer() || ent == C_BasePlayer::GetLocalPlayer()->GetActiveWeapon());

		haptics->ProcessHapticEvent(2,"Sounds",soundname);
	}
#endif
}

#ifdef CLIENT_DLL

void HapticsEnteredVehicle(C_BaseEntity* vehicle, C_BaseCombatCharacter *pPassenger ) {}
void HapticsExitedVehicle(C_BaseEntity* vehicle, C_BaseCombatCharacter *pPassenger ) {}
#endif








