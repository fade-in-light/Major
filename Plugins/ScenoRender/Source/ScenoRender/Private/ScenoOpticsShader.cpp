// Copyright Epic Games, Inc. All Rights Reserved.

#include "GlobalShader.h"
#include "ShaderParameterStruct.h"
#include "ShaderParameterMacros.h"

/**
 * Shader global de validation : inclut ScenoOptics.usf et force sa compilation
 * dans toutes les configurations ciblees (Development et Shipping).
 */
class FScenoOpticsTestCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FScenoOpticsTestCS);
	SHADER_USE_PARAMETER_STRUCT(FScenoOpticsTestCS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, ScenoOpticsOutTexture)
	END_SHADER_PARAMETER_STRUCT()
};

IMPLEMENT_GLOBAL_SHADER(
	FScenoOpticsTestCS,
	"/Plugin/ScenoRender/Private/ScenoOpticsTest.usf",
	"ScenoOpticsTestCS",
	SF_Compute);
