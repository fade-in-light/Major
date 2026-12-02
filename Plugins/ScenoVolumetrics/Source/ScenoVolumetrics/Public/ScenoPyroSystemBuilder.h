// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UNiagaraSystem;

#if WITH_EDITOR
/**
 * Construit les systemes Niagara pyrotechniques de l'etape 07 :
 *  - /Game/VFX/NS_ScenoSparkFountain (etincelles, fontaine)
 *  - /Game/VFX/NS_ScenoSparkGerbe    (etincelles, gerbe)
 *  - /Game/VFX/NS_ScenoFlame         (flamme)
 *  - /Game/VFX/NS_ScenoCO2Jet        (jet CO2)
 *
 * Chaque systeme expose User.Rate, User.Color, User.Height (et User.Duration pour
 * les effets temporises) et porte un rayon de securite dans User.SafetyRadius.
 *
 * @return les systemes crees ou deja presents (vide en cas d'echec).
 */
TArray<UNiagaraSystem*> ScenoBuildPyroSystems(bool bRebuild = false);
#endif
