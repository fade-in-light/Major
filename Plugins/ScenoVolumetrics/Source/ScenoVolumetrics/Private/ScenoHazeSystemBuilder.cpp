// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoHazeSystemBuilder.h"

#if WITH_EDITOR

#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterFactoryNew.h"
#include "NiagaraGraph.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "ViewModels/Stack/NiagaraParameterHandle.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSpriteRendererProperties.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraTypes.h"
#include "NiagaraUserRedirectionParameterStore.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoHazeBuild, Log, All);

namespace
{
	const TCHAR* HazeSystemPackageName = TEXT("/Game/VFX/NS_ScenoHaze");
	const TCHAR* HazeSystemObjectPath = TEXT("/Game/VFX/NS_ScenoHaze.NS_ScenoHaze");
	const TCHAR* HazeEmitterPackageName = TEXT("/Game/VFX/NE_ScenoHazeSmoke");
	const TCHAR* SpriteMaterialPath = TEXT("/Niagara/DefaultAssets/DefaultSpriteMaterial.DefaultSpriteMaterial");

	/** Modules Niagara utilises par l'emetteur de fumee. */
	struct FScenoModuleSpec
	{
		ENiagaraScriptUsage Usage;
		const TCHAR* AssetPath;
	};

	// L'emetteur cree par la factory contient deja EmitterState, SpawnRate, SystemLocation,
	// AddVelocity, l'initialisation Sprite Size/Rotation/Lifetime et un Sprite Renderer.
	// On ajoute uniquement les modules de fumee, dans l'ordre du stack d'update :
	// forces -> solveur -> couleur -> opacite.
	const FScenoModuleSpec HazeModules[] =
	{
		{ ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/WindForce.WindForce") },
		{ ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Forces/CurlNoiseForce.CurlNoiseForce") },
		{ ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Solvers/SolveForcesAndVelocity.SolveForcesAndVelocity") },
		{ ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Color/Color.Color") },
		{ ENiagaraScriptUsage::ParticleUpdateScript, TEXT("/Niagara/Modules/Update/Color/ScaleColor.ScaleColor") },
	};

	UNiagaraNodeOutput* FindOutputNode(UNiagaraGraph* Graph, ENiagaraScriptUsage Usage)
	{
		if (Graph == nullptr)
		{
			return nullptr;
		}

		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (UNiagaraNodeOutput* Output = Cast<UNiagaraNodeOutput>(Node))
			{
				if (Output->GetUsage() == Usage)
				{
					return Output;
				}
			}
		}
		return nullptr;
	}

	/**
	 * Lie une entree de module a un parametre utilisateur.
	 * Le type est fourni par l'appelant : UNiagaraNodeFunctionCall::Signature ne
	 * contient que les fonctions de data interface, pas les entrees de module.
	 */
	bool BindModuleInput(
		UNiagaraNodeFunctionCall* FunctionCall,
		const TCHAR* UnaliasedInputName,
		const TCHAR* UserParameterName,
		FNiagaraTypeDefinition InputType,
		const TSet<FNiagaraVariable>& KnownParameters)
	{
		if (FunctionCall == nullptr)
		{
			UE_LOG(LogScenoHazeBuild, Warning, TEXT("[ScenoHaze] Module absent pour l'entree '%s'."), UnaliasedInputName);
			return false;
		}

		const FNiagaraParameterHandle AliasedHandle =
			FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
				FNiagaraParameterHandle(FName(UnaliasedInputName)), FunctionCall);

		UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
			*FunctionCall, AliasedHandle, InputType, FGuid(), FGuid());

		FNiagaraStackGraphUtilities::SetLinkedValueHandleForFunctionInput(
			OverridePin, FNiagaraParameterHandle(FName(UserParameterName)), KnownParameters);

		UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] %s.%s <- %s (pin %s, %d lien(s))."),
			*FunctionCall->GetFunctionName(), UnaliasedInputName, UserParameterName,
			*OverridePin.PinName.ToString(), OverridePin.LinkedTo.Num());
		return true;
	}

	bool SaveAsset(UObject* Asset, const TCHAR* LongPackageName)
	{
		UPackage* Package = Asset->GetOutermost();
		const FString Filename = FPackageName::LongPackageNameToFilename(
			LongPackageName, FPackageName::GetAssetPackageExtension());

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, SaveArgs);
		if (!bSaved)
		{
			UE_LOG(LogScenoHazeBuild, Warning, TEXT("[ScenoHaze] Echec de sauvegarde de %s."), LongPackageName);
		}
		return bSaved;
	}
}

UNiagaraSystem* ScenoBuildHazeSystem()
{
	if (UNiagaraSystem* Existing = LoadObject<UNiagaraSystem>(nullptr, HazeSystemObjectPath))
	{
		UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] Systeme deja present : %s."), HazeSystemObjectPath);
		return Existing;
	}

	// --- Emetteur ---------------------------------------------------------
	UPackage* EmitterPackage = CreatePackage(HazeEmitterPackageName);
	UNiagaraEmitterFactoryNew* EmitterFactory = NewObject<UNiagaraEmitterFactoryNew>();
	UNiagaraEmitter* Emitter = Cast<UNiagaraEmitter>(EmitterFactory->FactoryCreateNew(
		UNiagaraEmitter::StaticClass(), EmitterPackage, TEXT("NE_ScenoHazeSmoke"),
		RF_Public | RF_Standalone | RF_Transactional, nullptr, GWarn));

	if (Emitter == nullptr)
	{
		UE_LOG(LogScenoHazeBuild, Error, TEXT("[ScenoHaze] Creation de l'emetteur impossible."));
		return nullptr;
	}

	UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] Etape 1 : emetteur cree (%s)."), *Emitter->GetName());

	FVersionedNiagaraEmitterData* EmitterData = Emitter->GetEmitterData(Emitter->GetExposedVersion().VersionGuid);
	if (EmitterData == nullptr)
	{
		UE_LOG(LogScenoHazeBuild, Error, TEXT("[ScenoHaze] Donnees de version de l'emetteur indisponibles."));
		return nullptr;
	}

	EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;
	EmitterData->bLocalSpace = false;

	UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
	UNiagaraGraph* Graph = Source ? Source->NodeGraph : nullptr;
	if (Graph == nullptr)
	{
		UE_LOG(LogScenoHazeBuild, Error, TEXT("[ScenoHaze] Graphe de l'emetteur indisponible."));
		return nullptr;
	}

	// --- Modules ----------------------------------------------------------
	// Cle : nom du module (SpawnRate, CurlNoiseForce, ...).
	TMap<FString, UNiagaraNodeFunctionCall*> ModuleCalls;
	for (const FScenoModuleSpec& Spec : HazeModules)
	{
		UNiagaraScript* ModuleScript = LoadObject<UNiagaraScript>(nullptr, Spec.AssetPath);
		if (ModuleScript == nullptr)
		{
			UE_LOG(LogScenoHazeBuild, Warning, TEXT("[ScenoHaze] Module introuvable : %s."), Spec.AssetPath);
			continue;
		}

		UNiagaraNodeOutput* Output = FindOutputNode(Graph, Spec.Usage);
		if (Output == nullptr)
		{
			UE_LOG(LogScenoHazeBuild, Warning, TEXT("[ScenoHaze] Sortie de script %d introuvable."), static_cast<int32>(Spec.Usage));
			continue;
		}

		UNiagaraNodeFunctionCall* Call = FNiagaraStackGraphUtilities::AddScriptModuleToStack(ModuleScript, *Output);
		if (Call == nullptr)
		{
			UE_LOG(LogScenoHazeBuild, Warning, TEXT("[ScenoHaze] Ajout du module %s echoue."), Spec.AssetPath);
			continue;
		}

		UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] Etape 2 : module %s ajoute."), *ModuleScript->GetName());
		ModuleCalls.Add(ModuleScript->GetName(), Call);
	}

	// --- Systeme ----------------------------------------------------------
	// InitializeSystem cree les scripts System Spawn/Update : sans eux la
	// compilation Niagara assert (tableau de scripts vide).
	UPackage* SystemPackage = CreatePackage(HazeSystemPackageName);
	UNiagaraSystem* System = NewObject<UNiagaraSystem>(
		SystemPackage, TEXT("NS_ScenoHaze"), RF_Public | RF_Standalone | RF_Transactional);
	UNiagaraSystemFactoryNew::InitializeSystem(System, true);
	System->AddEmitterHandle(*Emitter, FName("HazeSmoke"), Emitter->GetExposedVersion().VersionGuid);
	UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] Etape 3 : systeme cree avec emetteur (%d edition(s))."), System->GetEmitterHandles().Num());

	FNiagaraUserRedirectionParameterStore& UserStore = System->GetExposedParameters();
	UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SpawnRate")), true);
	UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Density")), true);
	UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.WindVector")), true);
	UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Turbulence")), true);
	UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Color")), true);
	UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.PocketCount")), true);

	// --- Liaisons ---------------------------------------------------------
	// Types autorises pour les substitutions (vec3/position, statiques).
	TSet<FNiagaraVariable> KnownParameters;
	KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.WindVector")));
	KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Density")));
	KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Turbulence")));
	KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SpawnRate")));
	KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Color")));

	// Debit de particules pilote par la densite de haze : le module SpawnRate vient
	// de la factory et vit dans le script Emitter Update, on le retrouve par son script.
	UNiagaraNodeFunctionCall* SpawnRateCall = nullptr;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node);
		if (Call != nullptr && Call->FunctionScript != nullptr &&
			Call->FunctionScript->GetName() == TEXT("SpawnRate"))
		{
			SpawnRateCall = Call;
			break;
		}
	}
	BindModuleInput(SpawnRateCall, TEXT("SpawnRate"), TEXT("User.SpawnRate"),
		FNiagaraTypeDefinition::GetFloatDef(), KnownParameters);

	// Couleur de la fumee.
	BindModuleInput(ModuleCalls.FindRef(TEXT("Color")), TEXT("Color"), TEXT("User.Color"),
		FNiagaraTypeDefinition::GetColorDef(), KnownParameters);

	// Vent (vecteur de vent du module Wind Force).
	BindModuleInput(ModuleCalls.FindRef(TEXT("WindForce")), TEXT("WindVelocity"), TEXT("User.WindVector"),
		FNiagaraTypeDefinition::GetVec3Def(), KnownParameters);

	// Turbulence (bruit de curl).
	BindModuleInput(ModuleCalls.FindRef(TEXT("CurlNoiseForce")), TEXT("Noise Strength"), TEXT("User.Turbulence"),
		FNiagaraTypeDefinition::GetFloatDef(), KnownParameters);

	// Opacite de la fumee proportionnelle a la densite.
	BindModuleInput(ModuleCalls.FindRef(TEXT("ScaleColor")), TEXT("Scale Alpha"), TEXT("User.Density"),
		FNiagaraTypeDefinition::GetFloatDef(), KnownParameters);

	// --- Rendu : on reutilise le Sprite Renderer cree par la factory ---------
	if (UMaterialInterface* SpriteMaterial = LoadObject<UMaterialInterface>(nullptr, SpriteMaterialPath))
	{
		for (UNiagaraRendererProperties* RendererProperties : EmitterData->GetRenderers())
		{
			if (UNiagaraSpriteRendererProperties* SpriteRenderer = Cast<UNiagaraSpriteRendererProperties>(RendererProperties))
			{
				SpriteRenderer->Material = SpriteMaterial;
				SpriteRenderer->Alignment = ENiagaraSpriteAlignment::Unaligned;
				SpriteRenderer->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
			}
		}
	}
	UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] Etape 5 : renderer sprite configure."));

	// --- Compilation & sauvegarde ----------------------------------------
	Emitter->PostEditChange();
	UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] Etape 6 : compilation du systeme."));
	System->RequestCompile(false);
	System->WaitForCompilationComplete();
	UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] Etape 7 : compilation terminee."));

	SaveAsset(Emitter, HazeEmitterPackageName);
	SaveAsset(System, HazeSystemPackageName);

	UE_LOG(LogScenoHazeBuild, Log, TEXT("[ScenoHaze] NS_ScenoHaze construit (emetteur + %d modules)."),
		ModuleCalls.Num());
	return System;
}

#endif // WITH_EDITOR
