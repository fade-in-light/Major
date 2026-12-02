// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoPyroSystemBuilder.h"

#if WITH_EDITOR

#include "Misc/PackageName.h"
#include "ScenoUnits.h"
#include "NiagaraConstants.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterFactoryNew.h"
#include "NiagaraGraph.h"
#include "NiagaraEditorUtilities.h"
#include "NiagaraEmitterFactoryNew.h"
#include "NiagaraNodeFunctionCall.h"
#include "NiagaraNodeOutput.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSpriteRendererProperties.h"
#include "ViewModels/Stack/NiagaraStackGraphUtilities.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemFactoryNew.h"
#include "NiagaraTypes.h"
#include "NiagaraUserRedirectionParameterStore.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoPyroBuild, Log, All);

namespace
{
	const TCHAR* PyroVfxPath = TEXT("/Game/VFX");
	const TCHAR* SpriteMaterialPath_Builder = TEXT("/Niagara/DefaultAssets/DefaultSpriteMaterial.DefaultSpriteMaterial");

	struct FScenoPyroSpec
	{
		const TCHAR* Name;
		/** Vitesse initiale (cm/s) : vers le haut pour fontaine/flamme, inclinee pour gerbe. */
		float InitialSpeed;
		/** Angle d'inclinaison moyen (degres). */
		float TiltDeg;
		/** Gravite appliquee (cm/s^2, negatif = vers le bas). */
		float Gravity;
		/** Rayon de securite (m). */
		float SafetyRadiusM;
		/** Couleur par defaut. */
		FLinearColor Color;
		/** Duree de l'emission par defaut (s). */
		float DefaultDuration;
		/** Debit par defaut (particules/s). */
		float DefaultRate;
	};

	// Effets du tableau 4.5 de l'etape 07.
	const FScenoPyroSpec PyroSpecs[] =
	{
		{ TEXT("NS_ScenoSparkFountain"), 520.f,   0.f, -980.f, 3.f, FLinearColor(1.f, 0.72f, 0.25f), 2.f, 900.f },
		{ TEXT("NS_ScenoSparkGerbe"),    900.f,  35.f, -980.f, 8.f, FLinearColor(1.f, 0.55f, 0.15f), 1.4f, 600.f },
		{ TEXT("NS_ScenoFlame"),         180.f,   0.f,  180.f, 5.f, FLinearColor(1.f, 0.35f, 0.05f), 1.f, 400.f },
		{ TEXT("NS_ScenoCO2Jet"),        700.f,   0.f,  -60.f, 2.f, FLinearColor(0.85f, 0.92f, 1.f), 0.8f, 500.f },
	};

	UNiagaraNodeOutput* FindOutputNode_Pyro(UNiagaraGraph* Graph, ENiagaraScriptUsage Usage)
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

	/** Sortie de script particule (spawn ou update), quel que soit le variant expose. */
	UNiagaraNodeOutput* FindParticleOutput(UNiagaraGraph* Graph, bool bSpawn)
	{
		const ENiagaraScriptUsage Usages[] =
		{
			bSpawn ? ENiagaraScriptUsage::ParticleSpawnScript : ENiagaraScriptUsage::ParticleUpdateScript,
			bSpawn ? ENiagaraScriptUsage::ParticleSpawnScriptInterpolated : ENiagaraScriptUsage::ParticleUpdateScript
		};
		for (const ENiagaraScriptUsage Usage : Usages)
		{
			if (UNiagaraNodeOutput* Output = FindOutputNode_Pyro(Graph, Usage))
			{
				return Output;
			}
		}
		return nullptr;
	}

	bool SaveAsset_Builder(UObject* Asset, const TCHAR* LongPackageName)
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
			UE_LOG(LogScenoPyroBuild, Warning, TEXT("[ScenoPyro] Echec de sauvegarde de %s."), LongPackageName);
		}
		return bSaved;
	}

	/**
	 * Lie une entree de module a un parametre utilisateur (copie de ScenoHazeSystemBuilder).
	 */
	bool BindModuleInput_Builder(
		UNiagaraNodeFunctionCall* FunctionCall,
		const TCHAR* UnaliasedInputName,
		const TCHAR* UserParameterName,
		FNiagaraTypeDefinition InputType,
		const TSet<FNiagaraVariable>& KnownParameters)
	{
		if (FunctionCall == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Warning, TEXT("[ScenoPyro] Module absent pour l'entree '%s'."), UnaliasedInputName);
			return false;
		}

		const FNiagaraParameterHandle AliasedHandle =
			FNiagaraParameterHandle::CreateAliasedModuleParameterHandle(
				FNiagaraParameterHandle(FNiagaraConstants::ModuleNamespace, FName(UnaliasedInputName)), FunctionCall);

		UEdGraphPin& OverridePin = FNiagaraStackGraphUtilities::GetOrCreateStackFunctionInputOverridePin(
			*FunctionCall, AliasedHandle, InputType, FGuid(), FGuid());

		FNiagaraStackGraphUtilities::SetLinkedValueHandleForFunctionInput(
			OverridePin, FNiagaraParameterHandle(FName(UserParameterName)), KnownParameters);

		UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] %s.%s <- %s (pin %s, %d lien(s))."),
			*FunctionCall->GetFunctionName(), UnaliasedInputName, UserParameterName,
			*OverridePin.PinName.ToString(), OverridePin.LinkedTo.Num());
		return true;
	}

	/** Type reel d'une entree de module, lu sur le noeud (Vector2D pour Scale Factor, etc.). */
	FNiagaraTypeDefinition ResolveInputType(
		UNiagaraNodeFunctionCall* FunctionCall, const TCHAR* UnaliasedInputName, FNiagaraTypeDefinition Fallback)
	{
		if (FunctionCall != nullptr)
		{
			const FString Wanted = UnaliasedInputName;
			for (UEdGraphPin* Pin : FunctionCall->Pins)
			{
				if (Pin == nullptr || Pin->Direction != EGPD_Input)
				{
					continue;
				}
				const FString PinName = Pin->PinName.ToString();
				if (PinName == Wanted || PinName.EndsWith(FString(TEXT(".")) + Wanted))
				{
					if (UScriptStruct* Struct = Cast<UScriptStruct>(Pin->PinType.PinSubCategoryObject.Get()))
					{
						return FNiagaraTypeDefinition(Struct);
					}
					return FNiagaraTypeDefinition::GetFloatDef();
				}
			}
		}
		return Fallback;
	}

	/**
	 * Retourne le module demande, en l'ajoutant au stack s'il manque dans l'emetteur neuf.
	 * TargetIndex 0 place le module en tete (initialisation avant la vitesse).
	 */
	UNiagaraNodeFunctionCall* EnsureModule(
		UNiagaraGraph* Graph, const TCHAR* FunctionName, const TCHAR* AssetPath,
		bool bSpawnStack, int32 TargetIndex)
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (UNiagaraNodeFunctionCall* Existing = Cast<UNiagaraNodeFunctionCall>(Node))
			{
				if (Existing->FunctionScript != nullptr && Existing->FunctionScript->GetName() == FunctionName)
				{
					return Existing;
				}
			}
		}

		UNiagaraScript* ModuleScript = LoadObject<UNiagaraScript>(nullptr, AssetPath);
		UNiagaraNodeOutput* Output = FindParticleOutput(Graph, bSpawnStack);
		if (ModuleScript == nullptr || Output == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Warning,
				TEXT("[ScenoPyro] Module %s indisponible (script=%d sortie=%d)."),
				FunctionName, ModuleScript != nullptr ? 1 : 0, Output != nullptr ? 1 : 0);
			return nullptr;
		}

		UNiagaraNodeFunctionCall* Call = FNiagaraStackGraphUtilities::AddScriptModuleToStack(
			ModuleScript, *Output, TargetIndex);
		UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] Module %s insere (index=%d, spawn=%d)."),
			FunctionName, TargetIndex, bSpawnStack ? 1 : 0);
		return Call;
	}

	/** Ajoute un module au stack, en ignorant proprement un module absent. */
	UNiagaraNodeFunctionCall* AddModule(UNiagaraGraph* Graph, ENiagaraScriptUsage Usage, const TCHAR* AssetPath)
	{
		UNiagaraScript* ModuleScript = LoadObject<UNiagaraScript>(nullptr, AssetPath);
		if (ModuleScript == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Warning, TEXT("[ScenoPyro] Module introuvable : %s."), AssetPath);
			return nullptr;
		}

		UNiagaraNodeOutput* Output = FindOutputNode_Pyro(Graph, Usage);
		if (Output == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Warning, TEXT("[ScenoPyro] Sortie de script %d introuvable."), static_cast<int32>(Usage));
			return nullptr;
		}

		UNiagaraNodeFunctionCall* Call = FNiagaraStackGraphUtilities::AddScriptModuleToStack(ModuleScript, *Output);
		if (Call == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Warning, TEXT("[ScenoPyro] Ajout du module %s echoue."), AssetPath);
			return nullptr;
		}
		UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] Module %s ajoute."), *ModuleScript->GetName());
		return Call;
	}

	UNiagaraSystem* BuildPyroSystem(const FScenoPyroSpec& Spec, bool bRebuild)
	{
		const FString SystemPackageName = FString::Printf(TEXT("%s/%s"), PyroVfxPath, Spec.Name);
		const FString SystemObjectPath = FString::Printf(TEXT("%s.%s"), *SystemPackageName, Spec.Name);
		const FString EmitterName = FString::Printf(TEXT("NE_%s"), Spec.Name);
		const FString EmitterPackageName = FString::Printf(TEXT("%s/%s"), PyroVfxPath, *EmitterName);

		if (!bRebuild)
		{
			if (UNiagaraSystem* Existing = LoadObject<UNiagaraSystem>(nullptr, *SystemObjectPath))
			{
				UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] %s deja present (utiliser Sceno.CreatePyroAssets pour reconstruire)."), *SystemObjectPath);
				return Existing;
			}
		}
		else
		{
			// Renomme les anciens objets hors du package : ils ne bloquent pas la creation et
			// la sauvegarde remplace le fichier. C'est la reconstruction explicite demandee.
			if (UNiagaraSystem* Existing = LoadObject<UNiagaraSystem>(nullptr, *SystemObjectPath))
			{
				Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			}
			if (UNiagaraEmitter* ExistingEmitter = LoadObject<UNiagaraEmitter>(nullptr, *FString::Printf(TEXT("%s.%s"), *EmitterPackageName, *EmitterName)))
			{
				ExistingEmitter->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
			}
		}

		// --- Emetteur ------------------------------------------------------
		// Un emetteur neuf via la fabrique Niagara : graphe, sorties de script et renderer
		// valides. La duplication d'un template laissait des sorties orphelines et des
		// scripts compiles a zero octet (systeme muet).
		UPackage* EmitterPackage = CreatePackage(*EmitterPackageName);
		UNiagaraEmitter* Emitter = NewObject<UNiagaraEmitter>(EmitterPackage,
			UNiagaraEmitter::StaticClass(), *EmitterName, RF_Public | RF_Standalone | RF_Transactional);
		if (Emitter == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Error, TEXT("[ScenoPyro] Creation de l'emetteur %s impossible."), *EmitterName);
			return nullptr;
		}
		UNiagaraEmitterFactoryNew::InitializeEmitter(Emitter, true);
		Emitter->SetUniqueEmitterName(EmitterName);
		Emitter->RebindNotifications();

		FVersionedNiagaraEmitterData* EmitterData = Emitter->GetEmitterData(Emitter->GetExposedVersion().VersionGuid);
		if (EmitterData == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Error, TEXT("[ScenoPyro] Donnees de version indisponibles (%s)."), Spec.Name);
			return nullptr;
		}
		EmitterData->SimTarget = ENiagaraSimTarget::CPUSim;
		EmitterData->bLocalSpace = false;
		EmitterData->CalculateBoundsMode = ENiagaraEmitterCalculateBoundMode::Fixed;
		EmitterData->FixedBounds = FBox(FVector(-2000.f, -2000.f, -2000.f), FVector(2000.f, 2000.f, 2000.f));

		UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(EmitterData->GraphSource);
		UNiagaraGraph* Graph = Source ? Source->NodeGraph : nullptr;
		if (Graph == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Error, TEXT("[ScenoPyro] Graphe indisponible (%s)."), Spec.Name);
			return nullptr;
		}

		// Les modules viennent du template ; on retrouve leurs appels pour les relier aux User.*.
		auto FindCall = [Graph](const TCHAR* FunctionName) -> UNiagaraNodeFunctionCall*
		{
			for (UEdGraphNode* Node : Graph->Nodes)
			{
				UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node);
				if (Call != nullptr && Call->FunctionScript != nullptr &&
					Call->FunctionScript->GetName() == FunctionName)
				{
					return Call;
				}
			}
			return nullptr;
		};
		UNiagaraNodeFunctionCall* VelocityCall = FindCall(TEXT("AddVelocity"));
		UNiagaraNodeFunctionCall* ColorCall = FindCall(TEXT("Color"));
		UNiagaraNodeFunctionCall* SpawnRateCall = FindCall(TEXT("SpawnRate"));
		// UE 5.5 remplace GravityForce par SolveForcesAndVelocity dans les emetteurs neufs.
		UNiagaraNodeFunctionCall* GravityCall = FindCall(TEXT("SolveForcesAndVelocity"));
		if (GravityCall == nullptr)
		{
			GravityCall = FindCall(TEXT("GravityForce"));
		}
		// L'emetteur neuf n'expose ni initialisation ni taille de sprite : sans elles, pas de
		// duree de vie utile et des particules invisibles. L'init doit preceder la vitesse.
		UNiagaraNodeFunctionCall* InitCall = EnsureModule(Graph, TEXT("InitializeParticle"),
			TEXT("/Niagara/Modules/Spawn/Initialization/InitializeParticle.InitializeParticle"), true, 0);
		UNiagaraNodeFunctionCall* ScaleSizeCall = EnsureModule(Graph, TEXT("ScaleSpriteSize"),
			TEXT("/Niagara/Modules/Update/Size/ScaleSpriteSize.ScaleSpriteSize"), false, INDEX_NONE);
		UE_LOG(LogScenoPyroBuild, Log,
			TEXT("[ScenoPyro] Emetteur neuf : spawn=%d init=%d vitesse=%d gravite=%d couleur=%d taille=%d."),
			SpawnRateCall != nullptr, InitCall != nullptr, VelocityCall != nullptr,
			GravityCall != nullptr, ColorCall != nullptr, ScaleSizeCall != nullptr);
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (const UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node))
			{
				FString Inputs;
				for (UEdGraphPin* Pin : Call->Pins)
				{
					if (Pin != nullptr && Pin->Direction == EGPD_Input)
					{
						Inputs += Pin->PinName.ToString() + TEXT(" ");
					}
				}
				UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] Module %s : %s"),
					*Call->GetFunctionName(), *Inputs);
			}
		}

		if (SpawnRateCall == nullptr || VelocityCall == nullptr)
		{
			UE_LOG(LogScenoPyroBuild, Error,
				TEXT("[ScenoPyro] L'emetteur neuf n'expose pas les modules d'emission attendus."));
			return nullptr;
		}

		// --- Systeme -------------------------------------------------------
		UPackage* SystemPackage = CreatePackage(*SystemPackageName);
		UNiagaraSystem* System = NewObject<UNiagaraSystem>(
			SystemPackage, Spec.Name, RF_Public | RF_Standalone | RF_Transactional);
		UNiagaraSystemFactoryNew::InitializeSystem(System, true);
		// AddEmitterToSystem reconstruit les noeuds d'emetteur et synchronise le graphe du
		// systeme ; AddEmitterHandle seul laissait les scripts en etat Unknown (muets).
		FNiagaraEditorUtilities::AddEmitterToSystem(
			*System, *Emitter, Emitter->GetExposedVersion().VersionGuid, false);
		System->bFixedBounds = true;
		System->SetFixedBounds(FBox(FVector(-2500.f, -2500.f, -1000.f), FVector(2500.f, 2500.f, 3000.f)));

		// Un handle d'emetteur desactive n'est pas simule : le systeme etait muet.
		for (FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] Emetteur %s : actif=%d (avant)."),
				*Handle.GetName().ToString(), Handle.GetIsEnabled() ? 1 : 0);
			if (!Handle.GetIsEnabled())
			{
				Handle.SetIsEnabled(true, *System, true);
			}
		}

		FNiagaraUserRedirectionParameterStore& UserStore = System->GetExposedParameters();
		UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Rate")), true);
		UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Color")), true);
		UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Height")), true);
		UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Duration")), true);
		UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SafetyRadius")), true);
		UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Velocity")), true);
		UserStore.AddParameter(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Gravity")), true);
		// Type lu sur le module : Vector2D (facteur de taille) ou float selon la version.
		const FNiagaraTypeDefinition ScaleInputType =
			ResolveInputType(ScaleSizeCall, TEXT("Scale Factor"), FNiagaraTypeDefinition::GetFloatDef());
		const bool bScaleIsVector = ScaleInputType == FNiagaraTypeDefinition::GetVec2Def();
		UserStore.AddParameter(FNiagaraVariable(ScaleInputType, TEXT("User.SpriteSize")), true);

		// Valeurs par defaut du contrat (le composant les ecrase a l'execution).
		UserStore.SetParameterValue(Spec.DefaultRate, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Rate")));
		UserStore.SetParameterValue(Spec.Color, FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Color")));
		UserStore.SetParameterValue(Spec.InitialSpeed, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Height")));
		UserStore.SetParameterValue(Spec.DefaultDuration, FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Duration")));
		// Spec.SafetyRadiusM est en metres metier ; Niagara tourne dans l'espace Unreal (cm).
		UserStore.SetParameterValue(ScenoUnits::ToUe(Spec.SafetyRadiusM), FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.SafetyRadius")));

		// Vitesse initiale : verticale, inclinee de TiltDeg vers +Y.
		const float TiltRad = FMath::DegreesToRadians(Spec.TiltDeg);
		const FVector3f DefaultVelocity(
			0.f, Spec.InitialSpeed * FMath::Sin(TiltRad), Spec.InitialSpeed * FMath::Cos(TiltRad));
		UserStore.SetParameterValue(DefaultVelocity, FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Velocity")));
		UserStore.SetParameterValue(FVector3f(0.f, 0.f, Spec.Gravity),
			FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Gravity")));
		if (bScaleIsVector)
		{
			UserStore.SetParameterValue(FVector2f(6.f, 6.f),
				FNiagaraVariable(ScaleInputType, TEXT("User.SpriteSize")));
		}
		else
		{
			UserStore.SetParameterValue(6.f, FNiagaraVariable(ScaleInputType, TEXT("User.SpriteSize")));
		}

		// --- Liaisons User.* -> modules -----------------------------------
		TSet<FNiagaraVariable> KnownParameters;
		KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Rate")));
		KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetColorDef(), TEXT("User.Color")));
		KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Height")));
		KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Duration")));
		KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Velocity")));
		KnownParameters.Add(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Gravity")));
		KnownParameters.Add(FNiagaraVariable(ScaleInputType, TEXT("User.SpriteSize")));

		// SpawnRate (emetteur update) -> User.Rate.
		BindModuleInput_Builder(SpawnRateCall, TEXT("SpawnRate"), TEXT("User.Rate"),
			FNiagaraTypeDefinition::GetFloatDef(), KnownParameters);

		// Couleur des particules.
		BindModuleInput_Builder(ColorCall, TEXT("Color"), TEXT("User.Color"),
			FNiagaraTypeDefinition::GetColorDef(), KnownParameters);

		// Taille des sprites : facteur applique a la taille par defaut des particules.
		BindModuleInput_Builder(ScaleSizeCall, TEXT("Scale Factor"), TEXT("User.SpriteSize"),
			ScaleInputType, KnownParameters);

		// Duree de vie des particules, gravite et vitesse initiale.
		BindModuleInput_Builder(InitCall, TEXT("Lifetime"), TEXT("User.Duration"),
			ResolveInputType(InitCall, TEXT("Lifetime"), FNiagaraTypeDefinition::GetFloatDef()), KnownParameters);
		BindModuleInput_Builder(VelocityCall, TEXT("Velocity"), TEXT("User.Velocity"),
			FNiagaraTypeDefinition::GetVec3Def(), KnownParameters);
		BindModuleInput_Builder(GravityCall, TEXT("Gravity"), TEXT("User.Gravity"),
			ResolveInputType(GravityCall, TEXT("Gravity"), FNiagaraTypeDefinition::GetVec3Def()), KnownParameters);

		// --- Rendu ---------------------------------------------------------
		// Un emetteur sans renderer ne dessine rien, meme avec des particules.
		if (EmitterData->GetRenderers().Num() == 0)
		{
			UNiagaraSpriteRendererProperties* SpriteRenderer = NewObject<UNiagaraSpriteRendererProperties>(Emitter);
			Emitter->AddRenderer(SpriteRenderer, Emitter->GetExposedVersion().VersionGuid);
			UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] Renderer sprite cree pour %s."), Spec.Name);
		}

		if (UMaterialInterface* SpriteMaterial = LoadObject<UMaterialInterface>(nullptr, SpriteMaterialPath_Builder))
		{
			for (UNiagaraRendererProperties* RendererProperties : EmitterData->GetRenderers())
			{
				if (UNiagaraSpriteRendererProperties* SpriteRenderer = Cast<UNiagaraSpriteRendererProperties>(RendererProperties))
				{
					SpriteRenderer->Material = SpriteMaterial;
					SpriteRenderer->Alignment = ENiagaraSpriteAlignment::Unaligned;
					SpriteRenderer->FacingMode = ENiagaraSpriteFacingMode::FaceCamera;
					// Bornes fixes : sans elles, un systeme sans bounds calculees peut etre
					// elimine par le culling et ne rien dessiner.
					EmitterData->FixedBounds = FBox(FVector(-2000.f, -2000.f, -2000.f), FVector(2000.f, 2000.f, 2000.f));
				}
			}
		}

		// --- Diagnostic : contenu de l'emetteur reellement porte par le systeme ---
		{
			const FNiagaraEmitterHandle& Handle = System->GetEmitterHandles().Last();
			const FVersionedNiagaraEmitter Instance = Handle.GetInstance();
			UNiagaraEmitter* InstEmitter = Instance.Emitter;
			FVersionedNiagaraEmitterData* InstData = InstEmitter != nullptr
				? InstEmitter->GetEmitterData(Instance.Version) : nullptr;
			UNiagaraScriptSource* InstSource = InstData != nullptr
				? Cast<UNiagaraScriptSource>(InstData->GraphSource) : nullptr;
			int32 ModuleCount = 0;
			FString ModuleNames;
			if (InstSource != nullptr && InstSource->NodeGraph != nullptr)
			{
				for (UEdGraphNode* Node : InstSource->NodeGraph->Nodes)
				{
					if (const UNiagaraNodeFunctionCall* Call = Cast<UNiagaraNodeFunctionCall>(Node))
					{
						++ModuleCount;
						ModuleNames += Call->GetFunctionName() + TEXT(" ");
					}
				}
			}
			UE_LOG(LogScenoPyroBuild, Log,
				TEXT("[ScenoPyro] Instance %s : renderers=%d modules=%d sim=%d ready=%d [%s]"),
				InstEmitter != nullptr ? *InstEmitter->GetName() : TEXT("aucune"),
				InstData != nullptr ? InstData->GetRenderers().Num() : -1, ModuleCount,
				InstData != nullptr ? static_cast<int32>(InstData->SimTarget) : -1,
				System->IsReadyToRun() ? 1 : 0, *ModuleNames);
		}

		// --- Compilation & sauvegarde --------------------------------------
		Emitter->PostEditChange();
		System->RequestCompile(true);
		System->WaitForCompilationComplete();

		// Un systeme non pret est muet : on journalise l'etat reel de chaque script.
		{
			TArray<UNiagaraScript*> Scripts;
			EmitterData->GetScripts(Scripts, false, false);
			for (UNiagaraScript* Script : Scripts)
			{
				if (Script == nullptr)
				{
					continue;
				}
				UE_LOG(LogScenoPyroBuild, Log,
					TEXT("[ScenoPyro] Script %s [%s] : usage=%d etat=%d octets=%d erreur='%s'"),
					*Script->GetName(), *Script->GetPathName(), static_cast<int32>(Script->GetUsage()),
					static_cast<int32>(Script->GetLastCompileStatus()),
					Script->GetVMExecutableData().ByteCode.GetLength(),
					*Script->GetVMExecutableData().ErrorMsg.Left(300));
			}
			UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] Systeme pret apres compilation : %d"),
				System->IsReadyToRun() ? 1 : 0);
		}

		SaveAsset_Builder(Emitter, *EmitterPackageName);
		SaveAsset_Builder(System, *SystemPackageName);

		UE_LOG(LogScenoPyroBuild, Log,
			TEXT("[ScenoPyro] %s construit (vitesse=%.0f cm/s, inclinaison=%.0f deg, gravite=%.0f, securite=%.0f m)."),
			Spec.Name, Spec.InitialSpeed, Spec.TiltDeg, Spec.Gravity, Spec.SafetyRadiusM);
		return System;
	}
}

TArray<UNiagaraSystem*> ScenoBuildPyroSystems(bool bRebuild)
{
	TArray<UNiagaraSystem*> Systems;
	for (const FScenoPyroSpec& Spec : PyroSpecs)
	{
		if (UNiagaraSystem* System = BuildPyroSystem(Spec, bRebuild))
		{
			Systems.Add(System);
		}
	}
	UE_LOG(LogScenoPyroBuild, Log, TEXT("[ScenoPyro] %d/%d systemes disponibles."),
		Systems.Num(), UE_ARRAY_COUNT(PyroSpecs));
	return Systems;
}

#endif // WITH_EDITOR
