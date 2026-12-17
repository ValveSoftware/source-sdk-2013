#ifndef VPHYSICS_DLL_H
#define VPHYSICS_DLL_H

#ifdef _WIN32
#pragma once
#endif

#include "tier0/basetypes.h"
#include "tier0/icommandline.h"

#define VPHYSICS_DLL_NAME			"vphysics" DLL_EXT_STRING
#define VPHYSICS_RUBIKON_DLL_NAME	"vphysics_rubikon" DLL_EXT_STRING

#define VPHYSICS_RUBIKON_PARAM		"-rubikon"

inline bool VPhysicsUseRubikon()
{
	return CommandLine()->HasParm( VPHYSICS_RUBIKON_PARAM );
}

inline const char *VPhysicsDLLName()
{
	return VPhysicsUseRubikon() ? VPHYSICS_RUBIKON_DLL_NAME : VPHYSICS_DLL_NAME;
}

#endif // VPHYSICS_DLL_H
