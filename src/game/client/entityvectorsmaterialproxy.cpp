//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "proxyentity.h"
#include "materialsystem/imaterialvar.h"
#include "toolframework_client.h"

class CEntityVectorsMaterialProxy : public CEntityMaterialProxy
{
public:
	CEntityVectorsMaterialProxy()
	{
		m_pMaterial = NULL;
		m_pForwardVar = NULL;
		m_pRightVar = NULL;
		m_pUpVar = NULL;
	}
	virtual ~CEntityVectorsMaterialProxy()
	{
	}
	virtual bool Init(IMaterial* pMaterial, KeyValues* pKeyValues)
	{
		m_pMaterial = pMaterial;

		bool found;
		m_pForwardVar = m_pMaterial->FindVar("$entityforward", &found, false);
		if (!found)
			m_pForwardVar = NULL;

		m_pRightVar = m_pMaterial->FindVar("$entityright", &found, false);
		if (!found)
			m_pRightVar = NULL;

		m_pUpVar = m_pMaterial->FindVar("$entityup", &found, false);
		if (!found)
			m_pUpVar = NULL;

		return true;
	}
	virtual void OnBind(C_BaseEntity* pC_BaseEntity)
	{
		Vector forward, right, up;
		pC_BaseEntity->GetVectors(&forward, &right, &up);

		if (m_pForwardVar)
			m_pForwardVar->SetVecValue(forward.x, forward.y, forward.z);
		if (m_pUpVar)
			m_pUpVar->SetVecValue(up.x, up.y, up.z);
		if (m_pRightVar)
			m_pRightVar->SetVecValue(right.x, right.y, right.z);
	}

	virtual IMaterial* GetMaterial()
	{
		return m_pMaterial;
	}

protected:
	IMaterial* m_pMaterial;
	IMaterialVar* m_pForwardVar;
	IMaterialVar* m_pRightVar;
	IMaterialVar* m_pUpVar;
};

EXPOSE_INTERFACE(CEntityVectorsMaterialProxy, IMaterialProxy, "EntityVectors" IMATERIAL_PROXY_INTERFACE_VERSION);