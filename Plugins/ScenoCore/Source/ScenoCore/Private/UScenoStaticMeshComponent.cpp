// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoStaticMeshComponent.h"

UScenoStaticMeshComponent::UScenoStaticMeshComponent()
{
	CastShadow = true;
	bCastDynamicShadow = true;
}

bool UScenoStaticMeshComponent::IsNaniteEnabled() const
{
	const UStaticMesh* Mesh = GetStaticMesh();
	return Mesh != nullptr && Mesh->HasValidNaniteData();
}
