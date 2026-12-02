// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

/**
 * Nom d'acteur pour le journal et les messages.
 *
 * `AActor::GetActorLabel` n'existe qu'en editeur (WITH_EDITOR) : un module Runtime
 * appele depuis un build de jeu ne peut pas l'utiliser. Ce helper rend le nom
 * disponible dans les deux mondes sans dupliquer de `#if` dans chaque sonde :
 * label d'editeur quand il existe, nom d'objet sinon.
 */
namespace ScenoActorLabel
{
	inline FString Of(const AActor* Actor)
	{
		if (Actor == nullptr)
		{
			return TEXT("aucun");
		}
#if WITH_EDITOR
		return Actor->GetActorLabel();
#else
		return Actor->GetName();
#endif
	}
}
