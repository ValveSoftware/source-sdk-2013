//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//
#include "cbase.h"
#include "functionproxy.h"
#include "toolframework_client.h"

#ifdef TF_CLIENT_DLL
#include "c_tf_player.h"
#include "econ_entity.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// forward declarations
void ToolFramework_RecordMaterialParams( IMaterial *pMaterial );

//-----------------------------------------------------------------------------
// Returns the player health (from 0 to 1)
//-----------------------------------------------------------------------------
class CProxyHealth : public CResultProxy
{
public:
	bool Init( IMaterial *pMaterial, KeyValues *pKeyValues );
	void OnBind( void *pC_BaseEntity );

private:
	CFloatInput	m_Factor;
};

bool CProxyHealth::Init( IMaterial *pMaterial, KeyValues *pKeyValues )
{
	if (!CResultProxy::Init( pMaterial, pKeyValues ))
		return false;

	if (!m_Factor.Init( pMaterial, pKeyValues, "scale", 1 ))
		return false;

	return true;
}

#ifdef TF_CLIENT_DLL
static float GetTFHealthFraction( C_BaseEntity *pEntity )
{
	// Econ items have no health of their own, so return the health of the player wearing them
	C_TFPlayer *pPlayer = NULL;
	if ( pEntity->IsPlayer() )
	{
		pPlayer = ToTFPlayer( pEntity );
	}
	else if ( dynamic_cast< C_EconEntity* >( pEntity ) )
	{
		pPlayer = ToTFPlayer( pEntity->GetOwnerEntity() );
		if ( !pPlayer )
		{
			return 1.0f;
		}
	}

	if ( !pPlayer )
		return pEntity->HealthFraction();

	if ( pPlayer->m_Shared.InCond( TF_COND_DISGUISED ) && pPlayer->IsEnemyPlayer() )
	{
		int nMaxHealth = pPlayer->m_Shared.GetDisguiseMaxHealth();
		if ( nMaxHealth <= 0 )
			return 1.0f;

		return clamp( (float)pPlayer->m_Shared.GetDisguiseHealth() / (float)nMaxHealth, 0.0f, 1.0f );
	}

	return pPlayer->HealthFraction();
}
#endif // TF_CLIENT_DLL

void CProxyHealth::OnBind( void *pC_BaseEntity )
{
	if (!pC_BaseEntity)
		return;

	C_BaseEntity *pEntity = BindArgToEntity( pC_BaseEntity );
	if ( !pEntity )
		return;

	Assert( m_pResult );
#ifdef TF_CLIENT_DLL
	SetFloatResult( GetTFHealthFraction( pEntity ) * m_Factor.GetFloat() );
#else
	SetFloatResult( pEntity->HealthFraction() * m_Factor.GetFloat() );
#endif

	if ( ToolsEnabled() )
	{
		ToolFramework_RecordMaterialParams( GetMaterial() );
	}
}

EXPOSE_INTERFACE( CProxyHealth, IMaterialProxy, "Health" IMATERIAL_PROXY_INTERFACE_VERSION );

#ifdef TF_CLIENT_DLL
//-----------------------------------------------------------------------------
// KeyValues key names are case-insensitive symbols that keep whichever casing
// was registered first. "health" is registered long before item materials
// load, so a VMT's "Health" proxy block comes back named "health". Proxy lookup
// goes through CreateInterface, which is case-sensitive, so register the
// lowercase name as well.
//-----------------------------------------------------------------------------
class CProxyHealthLowercase : public CProxyHealth
{
};

EXPOSE_INTERFACE( CProxyHealthLowercase, IMaterialProxy, "health" IMATERIAL_PROXY_INTERFACE_VERSION );
#endif // TF_CLIENT_DLL


