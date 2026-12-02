// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UNiagaraSystem;

#if WITH_EDITOR
/**
 * Construit /Game/VFX/NS_ScenoHaze : un emitter sprite de fumee dont les entrees
 * de modules sont reellement liees aux parametres utilisateur du contrat haze
 * (User.SpawnRate, User.Density, User.WindVector, User.Turbulence, User.Color,
 * User.PocketCount).
 *
 * @return le systeme existant s'il est deja charge, sinon le systeme nouvellement cree (nullptr en cas d'echec).
 */
UNiagaraSystem* ScenoBuildHazeSystem();
#endif
