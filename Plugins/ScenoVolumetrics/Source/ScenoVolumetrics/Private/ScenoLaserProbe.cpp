// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "ScenoActorLabel.h"
#include "ScenoLogs.h"

#include "UScenoLaserComponent.h"
#include "Laser/IldaParser.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraScript.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "RHIGlobals.h"
#include "UnrealClient.h"

#if WITH_EDITOR
#include "Editor.h"
#include "PlayInEditorDataTypes.h"
#endif


namespace
{
	constexpr int32 ShowFrameCount = 150;
	constexpr float ShowFrameDurationMs = 1000.f / 60.f;

	/** Genere un show de demonstration : carre tournant, 10 % de points blankes. */
	FScenoLaserShow MakeDemoShow()
	{
		FScenoLaserShow Show;
		Show.Fps = 60.f;
		Show.SourceFormat = TEXT("Interne");

		for (int32 FrameIndex = 0; FrameIndex < ShowFrameCount; ++FrameIndex)
		{
			FScenoLaserFrame Frame;
			Frame.DurationMs = ShowFrameDurationMs;

			const float Angle = (float)FrameIndex / (float)ShowFrameCount * 2.f * PI;
			const int32 PointCount = 40;
			for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
			{
				const float T = (float)PointIndex / (float)PointCount * 2.f * PI + Angle;
				FScenoLaserPoint Point;
				Point.Galvo = FVector2D(FMath::Cos(T), FMath::Sin(T)) * 0.6f;
				Point.Color = FLinearColor::MakeFromHSV8((uint8)((FrameIndex * 3) & 0xFF), 255, 255);
				Point.Intensity = (PointIndex % 10 == 9) ? 0.f : 1.f; // blanking inter-points
				Frame.Points.Add(Point);
			}
			Show.Frames.Add(Frame);
		}
		return Show;
	}

	/** Construit un fichier ILDA format 5 en memoire (x frames de N points). */
	TArray<uint8> MakeIldaFormat5(int32 FrameCount, int32 PointsPerFrame)
	{
		TArray<uint8> Data;
		for (int32 FrameIndex = 0; FrameIndex < FrameCount; ++FrameIndex)
		{
			const int32 HeaderStart = Data.Num();
			Data.SetNum(HeaderStart + 32);

			Data[HeaderStart + 0] = 'I';
			Data[HeaderStart + 1] = 'L';
			Data[HeaderStart + 2] = 'D';
			Data[HeaderStart + 3] = 'A';
			Data[HeaderStart + 7] = '5';

			const uint16 Count = (uint16)PointsPerFrame;
			Data[HeaderStart + 24] = (uint8)(Count >> 8);
			Data[HeaderStart + 25] = (uint8)(Count & 0xFF);
			const uint16 FrameNumber = (uint16)FrameIndex;
			Data[HeaderStart + 26] = (uint8)(FrameNumber >> 8);
			Data[HeaderStart + 27] = (uint8)(FrameNumber & 0xFF);
			Data[HeaderStart + 28] = (uint8)(FrameCount >> 8);
			Data[HeaderStart + 29] = (uint8)(FrameCount & 0xFF);

			for (int32 PointIndex = 0; PointIndex < PointsPerFrame; ++PointIndex)
			{
				const int32 Base = Data.Num();
				Data.SetNum(Base + 8);

				const int16 X = (int16)(32767.f * FMath::Sin((float)PointIndex * 0.1f));
				const int16 Y = (int16)(32767.f * FMath::Cos((float)PointIndex * 0.1f));
				Data[Base + 0] = (uint8)((uint16)X >> 8);
				Data[Base + 1] = (uint8)((uint16)X & 0xFF);
				Data[Base + 2] = (uint8)((uint16)Y >> 8);
				Data[Base + 3] = (uint8)((uint16)Y & 0xFF);
				Data[Base + 4] = 255;
				Data[Base + 5] = 128;
				Data[Base + 6] = 0;
				Data[Base + 7] = 0;
			}
		}
		return Data;
	}

	/** Etat de la sonde laser. */
	struct FScenoLaserProbe
	{
		int32 TargetFrames = 300;
		int32 WarmupFrames = 120;
		int32 Mode = 0; // 0 = normal, 1 = lasers masques, 2 = desync force (auto-test), 3 = capture visuelle

		int32 Phase = 0;
		int32 FrameCount = 0;
		float MasterTime = 0.f;
		TArray<float> Samples;

		TArray<TWeakObjectPtr<UScenoLaserComponent>> Lasers;

		double MaxDriftMs = 0.0;
		int32 MaxDriftFrames = 0;
		double MaxSpreadMs = 0.0;
		uint64 UpdatesObserved = 0;
		uint64 UpdatesExpected = 0;
		bool bScreenshotRequested = false;
		bool bPyroActivated = false;
		bool bCloseUpRequested = false;
		bool bCameraRestored = false;
		TWeakObjectPtr<APawn> SavedPawn;
		FVector SavedPawnLocation = FVector::ZeroVector;
		FRotator SavedPawnRotation = FRotator::ZeroRotator;

		FTSTicker::FDelegateHandle Handle;
	};

	TUniquePtr<FScenoLaserProbe> GLaserProbe;

	void SetCVarOverride(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByCode);
		}
	}

	FString LaserResolution()
	{
		if (GEngine != nullptr && GEngine->GameViewport != nullptr && GEngine->GameViewport->Viewport != nullptr)
		{
			const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
			return FString::Printf(TEXT("%dx%d"), Size.X, Size.Y);
		}
		return TEXT("inconnue");
	}

	/** Verifie le parseur ILDA sur un fichier synthetique et journalise la conservation. */
	void ReportIldaRoundTrip()
	{
		const int32 Frames = 4;
		const int32 PointsPerFrame = 250;
		const TArray<uint8> Data = MakeIldaFormat5(Frames, PointsPerFrame);

		FScenoLaserShow Show;
		FString Error;
		const bool bOk = FScenoIldaParser::Parse(Data, Show, &Error);

		int32 ReadPoints = 0;
		for (const FScenoLaserFrame& Frame : Show.Frames)
		{
			ReadPoints += Frame.Points.Num();
		}
		const int32 ExpectedPoints = Frames * PointsPerFrame;
		const double Ratio = ExpectedPoints > 0 ? 100.0 * (double)ReadPoints / (double)ExpectedPoints : 0.0;

		UE_LOG(LogScenoRender, Display,
			TEXT("[ScenoLaserPerf] ILDA parse=%s frames_lues=%d points_lus=%d points_attendus=%d conservation=%.2f%%%s"),
			bOk ? TEXT("ok") : TEXT("echec"), Show.Frames.Num(), ReadPoints, ExpectedPoints, Ratio,
			Error.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" erreur=%s"), *Error));
	}

	void FinishLaserMeasurement()
	{
		FScenoLaserProbe& Probe = *GLaserProbe;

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
		const double AverageFps = AverageMs > 0.0 ? 1000.0 / AverageMs : 0.0;
		const double P99Fps = P99Ms > 0.0 ? 1000.0 / P99Ms : 0.0;
		const double GpuMs = GGPUFrameTime > 0 ? FPlatformTime::ToMilliseconds(GGPUFrameTime) : 0.0;

		UE_LOG(LogScenoRender, Display,
			TEXT("[ScenoLaserPerf] RESULTAT frames=%d lasers=%d mode=%d resolution=%s gpu=%s ms_moyen=%.2f ms_p99=%.2f "
				 "fps_moyen=%.2f fps_1pct=%.2f gpu_ms=%.2f"),
			Count, Probe.Lasers.Num(), Probe.Mode, *LaserResolution(),
			GRHIAdapterName.IsEmpty() ? TEXT("inconnu") : *GRHIAdapterName,
			AverageMs, P99Ms, AverageFps, P99Fps, GpuMs);

		UE_LOG(LogScenoRender, Display,
			TEXT("[ScenoLaserPerf] SYNC ecart_max_ms=%.3f ecart_max_frames=%d dispersion_max_ms=%.3f "
				 "maj_observees=%llu maj_attendues=%llu"),
			Probe.MaxDriftMs, Probe.MaxDriftFrames, Probe.MaxSpreadMs,
			Probe.UpdatesObserved, Probe.UpdatesExpected);

		ReportIldaRoundTrip();

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	bool TickLaserProbe(float DeltaTime)
	{
		if (!GLaserProbe.IsValid())
		{
			return false;
		}

		FScenoLaserProbe& Probe = *GLaserProbe;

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

			if (World == nullptr)
			{
				if (++Probe.FrameCount > 3600)
				{
					UE_LOG(LogScenoRender, Error, TEXT("[ScenoLaserPerf] Aucun monde de jeu : mesure annulee."));
					return false;
				}
				return true;
			}

			// Collecte les composants laser de la carte.
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (UScenoLaserComponent* Laser = It->FindComponentByClass<UScenoLaserComponent>())
				{
					Probe.Lasers.Add(Laser);
				}
			}

			if (Probe.Lasers.Num() == 0)
			{
				if (++Probe.FrameCount > 3600)
				{
					UE_LOG(LogScenoRender, Error, TEXT("[ScenoLaserPerf] Aucun UScenoLaserComponent : mesure annulee."));
					return false;
				}
				return true;
			}

			SetCVarOverride(TEXT("t.MaxFPS"), 0.f);
			SetCVarOverride(TEXT("r.VSync"), 0.f);
			SetCVarOverride(TEXT("r.DynamicRes.OperationMode"), 0.f);
			SetCVarOverride(TEXT("r.ScreenPercentage"), 100.f);

			// Diagnostic de scene : ce que les composants contiennent reellement a l'execution.
			for (const TWeakObjectPtr<UScenoLaserComponent>& LaserPtr : Probe.Lasers)
			{
				const UScenoLaserComponent* Laser = LaserPtr.Get();
				if (Laser == nullptr) continue;
				const UStaticMeshComponent* Mesh = Laser->GetBeamMesh();
				UE_LOG(LogScenoRender, Display,
					TEXT("[ScenoLaserPerf] Laser %s : visible=%d mesh=%s points_frame=%d puissance=%.1f"),
					*Laser->GetName(), Laser->IsVisible() ? 1 : 0,
					Mesh != nullptr ? *Mesh->GetName() : TEXT("aucun"),
					Laser->CurrentFrame.Points.Num(), Laser->PowerWatts);
			}
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				UNiagaraComponent* Niagara = It->FindComponentByClass<UNiagaraComponent>();
				if (Niagara == nullptr) continue;
				const FString AssetName = Niagara->GetAsset() != nullptr ? Niagara->GetAsset()->GetName() : TEXT("aucun");
				const FNiagaraParameterStore& Store = Niagara->GetOverrideParameters();
				const auto ReadFloat = [&Store](const TCHAR* Name)
				{
					return Store.GetParameterValueOrDefault<float>(
						FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), Name), -1.f);
				};
				UE_LOG(LogScenoRender, Display,
					TEXT("[ScenoLaserPerf] Pyro %s : systeme=%s actif=%d instance=%d rate_lu=%.0f hauteur_lue=%.0f"),
					*ScenoActorLabel::Of(*It), *AssetName, Niagara->IsActive() ? 1 : 0,
					Niagara->GetSystemInstanceController().IsValid() ? 1 : 0,
					ReadFloat(TEXT("User.Rate")), ReadFloat(TEXT("User.Height")));
			}

			// Cadrage pour la verification visuelle : meme point de vue que la sonde volumetrique (mode 3).
			// Capture d'ecran unique (mode 0 uniquement) pour controler lasers, pyro et blanking.
			if (Probe.Mode == 3)
			{
				if (APlayerController* PC = World->GetFirstPlayerController())
				{
					UE_LOG(LogScenoRender, Display, TEXT("[ScenoLaserPerf] PC=%p, ViewTarget avant=%p"), (void*)PC, (void*)PC->GetViewTarget());
					APawn* Pawn = PC->GetPawn();
					if (Pawn == nullptr)
					{
						UE_LOG(LogScenoRender, Warning, TEXT("[ScenoLaserPerf] Aucun pawn : spawn manuel."));
						Pawn = World->SpawnActor<APawn>(APawn::StaticClass(), FVector(0.f, -4500.f, 3000.f), FRotator(-34.f, 90.f, 0.f));
						if (Pawn) PC->Possess(Pawn);
					}
					if (Pawn)
					{
						// Point de vue surplombant : les 4 coins et leurs motifs dans le champ.
						// Vue plongeante : les 4 anneaux de points sont tous dans le champ.
						const FVector ViewLocation(0.f, -900.f, 7000.f);
						const FRotator ViewRotation(-78.f, 90.f, 0.f);
						Pawn->SetActorLocationAndRotation(ViewLocation, ViewRotation, false, nullptr, ETeleportType::TeleportPhysics);
						PC->SetControlRotation(ViewRotation);
						PC->SetViewTarget(Pawn);
						UE_LOG(LogScenoRender, Display, TEXT("[ScenoLaserPerf] Pawn=%p a %s rot %s ; ViewTarget apres=%p"),
							(void*)Pawn, *Pawn->GetActorLocation().ToString(), *Pawn->GetActorRotation().ToString(), (void*)PC->GetViewTarget());
					}
				}
				// La capture est declenchee plus tard (voir boucle par image) pour laisser
				// le temps au rendu de s'initialiser apres le teleport de la camera.
			}

			// Mode 1 : masque lasers et effets pour la reference de cout.
			if (Probe.Mode == 1)
			{
				for (const TWeakObjectPtr<UScenoLaserComponent>& LaserPtr : Probe.Lasers)
				{
					if (UScenoLaserComponent* Laser = LaserPtr.Get())
					{
						Laser->SetVisibility(false, true);
					}
				}
				int32 MaskedPyro = 0;
				for (TActorIterator<AActor> It(World); It; ++It)
				{
					if (UNiagaraComponent* Niagara = It->FindComponentByClass<UNiagaraComponent>())
					{
						Niagara->Deactivate();
						Niagara->SetVisibility(false);
						++MaskedPyro;
					}
				}
				UE_LOG(LogScenoRender, Display,
					TEXT("[ScenoLaserPerf] Masquage : %d laser(s) et %d effet(s) pyro desactives."),
					Probe.Lasers.Num(), MaskedPyro);
			}

			// Timecode maitre commun : le meme show est pousse sur les 4 lasers.
			const FScenoLaserShow Show = MakeDemoShow();
			for (const TWeakObjectPtr<UScenoLaserComponent>& LaserPtr : Probe.Lasers)
			{
				if (UScenoLaserComponent* Laser = LaserPtr.Get())
				{
					Laser->SetShow(Show);
				}
			}

			UE_LOG(LogScenoRender, Display,
				TEXT("[ScenoLaserPerf] Scene prete : %d lasers, show %d frames @ %.0f i/s, mode=%d, warmup %d puis %d images."),
				Probe.Lasers.Num(), Show.Frames.Num(), Show.Fps, Probe.Mode, Probe.WarmupFrames, Probe.TargetFrames);

			Probe.Phase = 1;
			Probe.FrameCount = 0;
			return true;
		}

		// Chaque image : avance le timecode maitre et l'applique aux 4 lasers.
		const float ClampedDelta = FMath::Min(DeltaTime, 0.1f);
		Probe.MasterTime += ClampedDelta;

		// Ecart entre lasers sur l'image : min/max du timecode effectivement applique.
		double MinApplied = TNumericLimits<double>::Max();
		double MaxApplied = -TNumericLimits<double>::Max();

		int32 LaserIndex = 0;
		for (const TWeakObjectPtr<UScenoLaserComponent>& LaserPtr : Probe.Lasers)
		{
			UScenoLaserComponent* Laser = LaserPtr.Get();
			if (Laser == nullptr)
			{
				continue;
			}

			// Mode 2 : auto-test de desynchronisation (2 frames de retard sur le 4e laser).
			const float LaserTime = (Probe.Mode == 2 && LaserIndex == 3)
				? Probe.MasterTime - 2.f * ShowFrameDurationMs / 1000.f
				: Probe.MasterTime;

			Laser->ApplyTimecode(LaserTime);

			if (Probe.Phase == 2)
			{
				const double DriftSeconds = FMath::Abs((double)Probe.MasterTime - (double)LaserTime);
				const double DriftMs = (double)Probe.MasterTime - (double)Laser->GetLastAppliedTimecode();
				Probe.MaxDriftMs = FMath::Max(Probe.MaxDriftMs, FMath::Abs(DriftMs) * 1000.0);
				Probe.MaxDriftFrames = FMath::Max(Probe.MaxDriftFrames,
					FMath::RoundToInt(DriftSeconds * 1000.0 / ShowFrameDurationMs));

				MinApplied = FMath::Min(MinApplied, (double)Laser->GetLastAppliedTimecode());
				MaxApplied = FMath::Max(MaxApplied, (double)Laser->GetLastAppliedTimecode());
				++Probe.UpdatesObserved;
			}
			++LaserIndex;
		}

		if (Probe.Phase == 2 && MaxApplied >= MinApplied && MaxApplied > -TNumericLimits<double>::Max())
		{
			Probe.MaxSpreadMs = FMath::Max(Probe.MaxSpreadMs, (MaxApplied - MinApplied) * 1000.0);
			Probe.UpdatesExpected += (uint64)Probe.Lasers.Num();
		}

		// Les effets pyro se chargent inactifs : on les relance a l'image 10 pour laisser
		// 20 images d'emission avant la capture de l'image 30.
		if (Probe.Mode == 3 && !Probe.bPyroActivated && Probe.FrameCount >= 10)
		{
			Probe.bPyroActivated = true;
			UWorld* PyroWorld = Probe.Lasers.Num() > 0 && Probe.Lasers[0].IsValid()
				? Probe.Lasers[0]->GetWorld() : nullptr;
			for (TActorIterator<AActor> It(PyroWorld); It; ++It)
			{
				if (UNiagaraComponent* Niagara = It->FindComponentByClass<UNiagaraComponent>())
				{
					UNiagaraSystem* System = Niagara->GetAsset();
					// Etat de compilation du script de spawn : API d'editeur uniquement.
					int32 SpawnCompileStatus = -1;
#if WITH_EDITOR
					if (UNiagaraScript* SystemSpawn = System != nullptr ? System->GetSystemSpawnScript() : nullptr)
					{
						SpawnCompileStatus = static_cast<int32>(SystemSpawn->GetLastCompileStatus());
					}
#endif
					UE_LOG(LogScenoRender, Display,
						TEXT("[ScenoLaserPerf] Activation pyro %s : systeme=%s ready=%d spawn_script=%d."),
						*ScenoActorLabel::Of(*It), System != nullptr ? *System->GetName() : TEXT("aucun"),
						System != nullptr && System->IsReadyToRun() ? 1 : 0,
						SpawnCompileStatus);
					Niagara->Activate(true);
					Niagara->SetPaused(false);
				}
			}
		}

		// Capture visuelle unique (mode 3 uniquement : les modes 0/1/2 restent des mesures pures).
		if (Probe.Mode == 3 && !Probe.bScreenshotRequested && Probe.FrameCount >= 30)
		{
			// Etat reel au moment de la capture.
			for (const TWeakObjectPtr<UScenoLaserComponent>& LaserPtr : Probe.Lasers)
			{
				if (const UScenoLaserComponent* Laser = LaserPtr.Get())
				{
					const FVector RingCenter = Laser->GetComponentTransform().TransformPosition(
						UScenoLaserComponent::GalvoToWorld(FVector2D::ZeroVector, Laser->ProjectionDistanceCm));
					UE_LOG(LogScenoRender, Display,
						TEXT("[ScenoLaserPerf] Capture laser %s : points_dessines=%d pos=%s anneau=%s"),
						*Laser->GetName(), Laser->GetRenderedPointCount(),
						*Laser->GetComponentLocation().ToString(), *RingCenter.ToString());
				}
			}
			UWorld* CaptureWorld = Probe.Lasers.Num() > 0 && Probe.Lasers[0].IsValid()
				? Probe.Lasers[0]->GetWorld() : nullptr;
			for (TActorIterator<AActor> It(CaptureWorld); It; ++It)
			{
				if (UNiagaraComponent* Niagara = It->FindComponentByClass<UNiagaraComponent>())
				{
					UE_LOG(LogScenoRender, Display,
						TEXT("[ScenoLaserPerf] Capture pyro %s : actif=%d instance=%d ready=%d"),
						*ScenoActorLabel::Of(*It), Niagara->IsActive() ? 1 : 0,
						Niagara->GetSystemInstanceController().IsValid() ? 1 : 0,
						Niagara->GetAsset() != nullptr && Niagara->GetAsset()->IsReadyToRun() ? 1 : 0);
				}
			}
			FScreenshotRequest::RequestScreenshot(FString(TEXT("ScenoLaserTest")), false, false);
			Probe.bScreenshotRequested = true;
			UE_LOG(LogScenoRender, Display, TEXT("[ScenoLaserPerf] Screenshot demande : Saved/Screenshots/ScenoLaserTest.png"));
		}

		// Vue rapprochee du pyro : la camera de scene est a ~70 m, une particule de quelques
		// centimetres y serait sous-pixel. Deuxieme capture a ~3,5 m, puis restauration de la
		// camera pour ne pas fausser la mesure de framerate.
		if (Probe.Mode == 3 && Probe.bScreenshotRequested && !Probe.bCloseUpRequested && Probe.FrameCount >= 34)
		{
			Probe.bCloseUpRequested = true;
			UWorld* CloseWorld = Probe.Lasers.Num() > 0 && Probe.Lasers[0].IsValid()
				? Probe.Lasers[0]->GetWorld() : nullptr;
			AActor* PyroActor = nullptr;
			for (TActorIterator<AActor> It(CloseWorld); It; ++It)
			{
				if (It->FindComponentByClass<UNiagaraComponent>() != nullptr)
				{
					PyroActor = *It;
					break;
				}
			}
			APlayerController* PC = CloseWorld != nullptr ? CloseWorld->GetFirstPlayerController() : nullptr;
			APawn* Pawn = PC != nullptr ? PC->GetPawn() : nullptr;
			if (PyroActor != nullptr && Pawn != nullptr)
			{
				Probe.SavedPawn = Pawn;
				Probe.SavedPawnLocation = Pawn->GetActorLocation();
				Probe.SavedPawnRotation = Pawn->GetActorRotation();
				const FVector Target = PyroActor->GetActorLocation() + FVector(0.f, 0.f, 150.f);
				const FVector CamPos = Target + FVector(0.f, -350.f, 40.f);
				const FRotator Look = (Target - CamPos).Rotation();
				Pawn->SetActorLocation(CamPos, false, nullptr, ETeleportType::TeleportPhysics);
				Pawn->SetActorRotation(Look);
				PC->SetControlRotation(Look);
				UE_LOG(LogScenoRender, Display, TEXT("[ScenoLaserPerf] Vue rapprochee %s depuis %s (cible %s)."),
					*ScenoActorLabel::Of(PyroActor), *CamPos.ToString(), *Target.ToString());
			}
			FScreenshotRequest::RequestScreenshot(FString(TEXT("ScenoPyroCloseUp")), false, false);
		}

		if (Probe.Mode == 3 && Probe.SavedPawn.IsValid() && !Probe.bCameraRestored && Probe.FrameCount >= 40)
		{
			Probe.bCameraRestored = true;
			Probe.SavedPawn->SetActorLocation(Probe.SavedPawnLocation, false, nullptr, ETeleportType::TeleportPhysics);
			Probe.SavedPawn->SetActorRotation(Probe.SavedPawnRotation);
			if (APlayerController* PC = Probe.SavedPawn->GetController<APlayerController>())
			{
				PC->SetControlRotation(Probe.SavedPawnRotation);
			}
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

		// Le temps de frame mesure est celui du moteur (framerate reel de la scene).
		Probe.Samples.Add(DeltaTime);

		if (++Probe.FrameCount >= Probe.TargetFrames)
		{
			FinishLaserMeasurement();
			return false;
		}
		return true;
	}

	void StartLaserMeasurement(const TArray<FString>& Args)
	{
		if (GLaserProbe.IsValid())
		{
			UE_LOG(LogScenoRender, Warning, TEXT("[ScenoLaserPerf] Mesure deja en cours."));
			return;
		}

		TUniquePtr<FScenoLaserProbe> Probe = MakeUnique<FScenoLaserProbe>();
		if (Args.Num() >= 1)
		{
			Probe->TargetFrames = FMath::Max(30, FCString::Atoi(*Args[0]));
		}
		if (Args.Num() >= 2)
		{
			Probe->WarmupFrames = FMath::Max(0, FCString::Atoi(*Args[1]));
		}
		if (Args.Num() >= 3)
		{
			Probe->Mode = FCString::Atoi(*Args[2]);
		}

		Probe->Handle = FTSTicker::GetCoreTicker().AddTicker(
			TEXT("ScenoLaserProbe"), 0.f, &TickLaserProbe);
		GLaserProbe = MoveTemp(Probe);

#if WITH_EDITOR
		// En mode editeur les assets Niagara ne sont compiles qu'a la demande ; sans PIE
		// les systemes restent ready=0 et aucune particule n'est instanciee.
		if (GEditor != nullptr && GEditor->PlayWorld == nullptr)
		{
			FRequestPlaySessionParams Params;
			Params.WorldType = EPlaySessionWorldType::PlayInEditor;
			Params.SessionDestination = EPlaySessionDestinationType::InProcess;
			GEditor->RequestPlaySession(Params);
			GEditor->StartQueuedPlaySessionRequest();
		}
#endif
	}

	FAutoConsoleCommand MeasureLaserCommand(
		TEXT("Sceno.MeasureLaser"),
		TEXT("Mesure le framerate et la synchronisation de 4 lasers: Sceno.MeasureLaser <images> <warmup> <mode 0/1/2/3> (3 = capture d'ecran)."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&StartLaserMeasurement));
}
