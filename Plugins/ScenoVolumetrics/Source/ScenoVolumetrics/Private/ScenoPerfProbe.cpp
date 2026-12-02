// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#include "AScenoHazeActor.h"
#include "UScenoHazeComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "UScenoBeamComponent.h"
#include "Misc/CommandLine.h"
#include "RHIGlobals.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoPerf, Log, All);

namespace
{
	/** Etat de la sonde de mesure (une seule mesure a la fois). */
	struct FScenoPerfProbe
	{
		int32 TargetFrames = 300;
		int32 WarmupFrames = 180;
		float Density = 0.35f;
		EScenoVolumetricQuality Quality = EScenoVolumetricQuality::High;
		bool bHideBeams = false;

		int32 Phase = 0; // 0 = recherche de la scene, 1 = warmup, 2 = echantillonnage
		int32 FrameCount = 0;
		TArray<float> Samples;
		FTSTicker::FDelegateHandle Handle;
	};

	TUniquePtr<FScenoPerfProbe> GProbe;

	void SetCVarOverride_Perf(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	FString QualityToString(EScenoVolumetricQuality Quality)
	{
		switch (Quality)
		{
		case EScenoVolumetricQuality::Low: return TEXT("Low");
		case EScenoVolumetricQuality::High: return TEXT("High");
		default: return TEXT("Medium");
		}
	}

	FString CurrentResolution()
	{
		if (GEngine != nullptr && GEngine->GameViewport != nullptr && GEngine->GameViewport->Viewport != nullptr)
		{
			const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
			return FString::Printf(TEXT("%dx%d"), Size.X, Size.Y);
		}
		return TEXT("inconnue");
	}

	void FinishMeasurement()
	{
		FScenoPerfProbe& Probe = *GProbe;

		TArray<float> Sorted = Probe.Samples;
		Sorted.Sort();

		double Total = 0.0;
		for (const float Sample : Sorted)
		{
			Total += Sample;
		}

		const int32 Count = Sorted.Num();
		const double AverageMs = Count > 0 ? (Total / Count) * 1000.0 : 0.0;
		const int32 P99Index = FMath::Clamp(FMath::CeilToInt(Count * 0.99f) - 1, 0, Count - 1);
		const double P99Ms = Count > 0 ? Sorted[P99Index] * 1000.0 : 0.0;
		const double WorstMs = Count > 0 ? Sorted.Last() * 1000.0 : 0.0;
		const double AverageFps = AverageMs > 0.0 ? 1000.0 / AverageMs : 0.0;
		const double P99Fps = P99Ms > 0.0 ? 1000.0 / P99Ms : 0.0;
		const double MinFps = WorstMs > 0.0 ? 1000.0 / WorstMs : 0.0;
		const double GpuMs = GGPUFrameTime > 0 ? FPlatformTime::ToMilliseconds(GGPUFrameTime) : 0.0;

		UE_LOG(LogScenoPerf, Display,
			TEXT("[ScenoPerf] RESULTAT frames=%d densite=%.2f qualite=%s faisceaux=%s resolution=%s gpu=%s ms_moyen=%.2f ms_p99=%.2f "
				 "fps_moyen=%.2f fps_1pct=%.2f fps_min=%.2f gpu_ms=%.2f"),
			Count, Probe.Density, *QualityToString(Probe.Quality),
			Probe.bHideBeams ? TEXT("masques") : TEXT("actifs"), *CurrentResolution(),
			GRHIAdapterName.IsEmpty() ? TEXT("inconnu") : *GRHIAdapterName,
			AverageMs, P99Ms, AverageFps, P99Fps, MinFps, GpuMs);

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	bool TickProbe(float DeltaTime)
	{
		if (!GProbe.IsValid())
		{
			return false;
		}

		FScenoPerfProbe& Probe = *GProbe;

		if (Probe.Phase == 0)
		{
			UWorld* World = nullptr;
			if (GEngine != nullptr)
			{
				for (const FWorldContext& Context : GEngine->GetWorldContexts())
				{
					if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
					{
						World = Context.World();
						break;
					}
				}
			}

			AScenoHazeActor* HazeActor = nullptr;
			if (World != nullptr)
			{
				for (TActorIterator<AScenoHazeActor> It(World); It; ++It)
				{
					HazeActor = *It;
					break;
				}
			}

			// Point de vue fixe cadrant la grille de 20 faisceaux (independant du PlayerStart).
			if (GEngine != nullptr)
			{
				if (APlayerController* PlayerController = GEngine->GetFirstLocalPlayerController(World))
				{
					if (APawn* Pawn = PlayerController->GetPawn())
					{
						Pawn->SetActorLocation(FVector(1500.f, -1500.f, 1800.f));
						Pawn->SetActorRotation(FRotator(-40.f, 135.f, 0.f));
						PlayerController->SetControlRotation(FRotator(-40.f, 135.f, 0.f));
					}
				}
			}

			if (HazeActor == nullptr)
			{
				if (++Probe.FrameCount > 3600)
				{
					UE_LOG(LogScenoPerf, Error,
						TEXT("[ScenoPerf] Aucun AScenoHazeActor trouve : mesure annulee."));
					return false;
				}
				return true;
			}

			// Conditions de mesure : pas de vsync, pas de limite d'images, resolution native.
			SetCVarOverride_Perf(TEXT("t.MaxFPS"), 0.f);
			SetCVarOverride_Perf(TEXT("r.VSync"), 0.f);
			SetCVarOverride_Perf(TEXT("r.DynamicRes.OperationMode"), 0.f);
			SetCVarOverride_Perf(TEXT("r.ScreenPercentage"), 100.f);

			if (Probe.bHideBeams)
			{
				int32 DestroyedBeams = 0;
				for (TActorIterator<AActor> It(World); It; ++It)
				{
					if (UScenoBeamComponent* Beam = It->FindComponentByClass<UScenoBeamComponent>())
					{
						Beam->DestroyComponent();
						++DestroyedBeams;
					}
				}
				UE_LOG(LogScenoPerf, Display, TEXT("[ScenoPerf] Masquage : %d faisceau(x) detruit(s)."), DestroyedBeams);
			}

			HazeActor->ApplyQuality(Probe.Quality);
			if (HazeActor->Haze != nullptr)
			{
				HazeActor->Haze->Settings.Density = Probe.Density;
				HazeActor->Haze->ApplySettings();
			}

			// Verifie que les parametres User.* sont bien pousses dans l'instance Niagara.
			if (HazeActor->HazeParticles != nullptr)
			{
				const FString AssetName = HazeActor->HazeParticles->GetAsset() != nullptr
					? HazeActor->HazeParticles->GetAsset()->GetName() : TEXT("aucun");
				const FNiagaraParameterStore& Store = HazeActor->HazeParticles->GetOverrideParameters();
				const auto ReadFloat = [&Store](const TCHAR* Name)
				{
					return Store.GetParameterValueOrDefault<float>(
						FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), Name), -1.f);
				};

				UE_LOG(LogScenoPerf, Display,
					TEXT("[ScenoPerf] Haze : systeme=%s instance=%d debit_lu=%.1f densite_lue=%.2f turbulence_lue=%.2f"),
					*AssetName,
					HazeActor->HazeParticles->GetSystemInstanceController().IsValid() ? 1 : 0,
					ReadFloat(TEXT("User.SpawnRate")), ReadFloat(TEXT("User.Density")),
					ReadFloat(TEXT("User.Turbulence")));
			}

			UE_LOG(LogScenoPerf, Display,
				TEXT("[ScenoPerf] Scene prete : densite=%.2f qualite=%s faisceaux=%s, warmup %d images puis %d images mesurees."),
				Probe.Density, *QualityToString(Probe.Quality),
				Probe.bHideBeams ? TEXT("masques") : TEXT("actifs"),
				Probe.WarmupFrames, Probe.TargetFrames);

			Probe.Phase = 1;
			Probe.FrameCount = 0;
			return true;
		}

		if (Probe.Phase == 1)
		{
			if (++Probe.FrameCount >= Probe.WarmupFrames)
			{
				Probe.Phase = 2;
				Probe.FrameCount = 0;
				Probe.Samples.Reserve(Probe.TargetFrames);
			}
			return true;
		}

		Probe.Samples.Add(DeltaTime);
		if (++Probe.FrameCount >= Probe.TargetFrames)
		{
			FinishMeasurement();
			return false;
		}
		return true;
	}

	void StartMeasurement(const TArray<FString>& Args)
	{
		if (GProbe.IsValid())
		{
			UE_LOG(LogScenoPerf, Warning, TEXT("[ScenoPerf] Mesure deja en cours."));
			return;
		}

		TUniquePtr<FScenoPerfProbe> Probe = MakeUnique<FScenoPerfProbe>();
		if (Args.Num() >= 1)
		{
			Probe->TargetFrames = FMath::Max(30, FCString::Atoi(*Args[0]));
		}
		if (Args.Num() >= 2)
		{
			Probe->Density = FCString::Atof(*Args[1]);
		}
		if (Args.Num() >= 3)
		{
			const int32 QualityIndex = FCString::Atoi(*Args[2]);
			Probe->Quality = QualityIndex <= 0 ? EScenoVolumetricQuality::Low
				: (QualityIndex >= 2 ? EScenoVolumetricQuality::High : EScenoVolumetricQuality::Medium);
		}
		if (Args.Num() >= 4)
		{
			Probe->WarmupFrames = FMath::Max(0, FCString::Atoi(*Args[3]));
		}
		if (Args.Num() >= 5)
		{
			Probe->bHideBeams = FCString::Atoi(*Args[4]) != 0;
		}

		Probe->Handle = FTSTicker::GetCoreTicker().AddTicker(
			TEXT("ScenoPerfProbe"), 0.f, &TickProbe);
		GProbe = MoveTemp(Probe);
	}

	FAutoConsoleCommand MeasurePerfCommand(
		TEXT("Sceno.MeasurePerf"),
		TEXT("Mesure le framerate reel de la scene: Sceno.MeasurePerf <images> <densite> <qualite 0/1/2> <warmup>."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&StartMeasurement));
}
