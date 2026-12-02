// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#include "Containers/Ticker.h"
#include "Controllers/LiveLinkTransformController.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "ILiveLinkClient.h"
#include "LiveLinkComponentController.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Roles/LiveLinkTransformRole.h"
#include "Roles/LiveLinkTransformTypes.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "Tracking/PsnParser.h"
#include "Tracking/RttrpmParser.h"
#include "Tracking/ScenoLiveLinkSource.h"
#include "Tracking/ScenoTrackingLog.h"
#include "Tracking/UScenoTrackingSubsystem.h"
#include "Video/ScenoVideoBuffer.h"
#include "Video/ScenoVideoSources.h"
#include "Video/UScenoVideoSurfaceComponent.h"

namespace
{
	/** Adresse de boucle locale utilisee par les bancs de mesure. */
	const TCHAR* LoopbackAddress_Probe = TEXT("127.0.0.1");

	/** Instantane des compteurs du puits video. */
	struct FScenoSinkStatsSnapshot
	{
		uint64 Pushed = 0;
		uint64 Consumed = 0;
		uint64 Dropped = 0;
		uint64 Overwritten = 0;
		uint64 SkippedUploads = 0;
	};

	UWorld* FindGameWorld_Probe()
	{
		if (GEngine == nullptr)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
			{
				if (UWorld* World = Context.World())
				{
					return World;
				}
			}
		}
		return nullptr;
	}

	void ExitWhenDone()
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	/** Emetteur PSN ou RTTrPM de test : envoie un paquet par tick de sa propre boucle. */
	class FScenoTrackingSenderThread : public FRunnable
	{
	public:
		FScenoTrackingSenderThread(bool bInPsn, int32 InPort, int32 InTrackers, float InHz, float InDuration)
			: bPsn(bInPsn)
			, Port(InPort)
			, Trackers(FMath::Max(1, InTrackers))
			, Hz(InHz > 0.f ? InHz : 100.f)
			, Duration(InDuration)
		{
		}

		virtual ~FScenoTrackingSenderThread() override
		{
			Stop();
		}

		void StartThread()
		{
			bStopRequested.store(false, std::memory_order_relaxed);
			bStopped.store(false, std::memory_order_relaxed);
			Thread = FRunnableThread::Create(this, TEXT("ScenoTrackingSender"), 0, TPri_Normal);
		}

		uint64 GetSent() const { return Sent.load(std::memory_order_relaxed); }

		virtual bool Init() override { return true; }

		virtual uint32 Run() override
		{
			ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
			FSocket* Socket = SocketSubsystem != nullptr
				? SocketSubsystem->CreateSocket(NAME_DGram, TEXT("ScenoTrackingTx"), true)
				: nullptr;
			if (Socket == nullptr)
			{
				return 1;
			}

			TSharedRef<FInternetAddr> Address = SocketSubsystem->CreateInternetAddr();
			bool bValidAddress = false;
			Address->SetIp(LoopbackAddress_Probe, bValidAddress);
			Address->SetPort(Port);

			uint8 Packet[8192];
			const double FrameSeconds = 1.0 / static_cast<double>(Hz);
			const double StartSeconds = FPlatformTime::Seconds();
			double NextSeconds = StartSeconds;
			uint32 Frame = 0;

			while (!bStopRequested.load(std::memory_order_relaxed))
			{
				if (FPlatformTime::Seconds() - StartSeconds >= Duration)
				{
					break;
				}

				const double Time = FPlatformTime::Seconds() - StartSeconds;
				int32 PacketSize = 0;

				if (bPsn)
				{
					TArray<FScenoPsnTracker> PsnTrackers;
					for (int32 Index = 0; Index < Trackers; ++Index)
					{
						FScenoPsnTracker Tracker;
						Tracker.Id = Index + 1;
						Tracker.Name = FString::Printf(TEXT("Tracker%d"), Index + 1);
						const double Phase = Time * 0.8 + Index * 0.4;
						Tracker.Position = FVector(
							FMath::Sin(Phase) * 1.5 + Index * 0.2,
							1.2 + FMath::Sin(Phase * 2.0) * 0.3,
							2.0 + FMath::Cos(Phase) * 1.5);
						Tracker.Speed = FVector(FMath::Cos(Phase) * 1.2, 0.0, -FMath::Sin(Phase) * 1.2);
						Tracker.Orientation = FQuat(FVector::UpVector, Phase * 0.5);
						PsnTrackers.Add(Tracker);
					}

					PacketSize = FScenoPsnParser::BuildData(Packet, sizeof(Packet), PsnTrackers,
						static_cast<uint64>(Time * 1000000.0));
				}
				else
				{
					TArray<FScenoRttrpmTrackable> Trackables;
					for (int32 Index = 0; Index < Trackers; ++Index)
					{
						FScenoRttrpmTrackable Trackable;
						Trackable.Id = Index + 1;
						const double Phase = Time * 0.8 + Index * 0.4;
						Trackable.Position = FVector(
							FMath::Sin(Phase) * 1.5 + Index * 0.2,
							1.2 + FMath::Sin(Phase * 2.0) * 0.3,
							2.0 + FMath::Cos(Phase) * 1.5);
						Trackable.bHasPosition = true;
						Trackable.Rotation = FQuat(FVector::UpVector, Phase * 0.5);
						Trackable.bHasRotation = true;
						Trackables.Add(Trackable);
					}

					PacketSize = FScenoRttrpmParser::BuildTrackablePacket(Packet, sizeof(Packet), Trackables, Time);
				}

				if (PacketSize > 0)
				{
					int32 BytesSent = 0;
					if (Socket->SendTo(Packet, PacketSize, BytesSent, *Address))
					{
						Sent.fetch_add(1, std::memory_order_relaxed);
					}
				}

				++Frame;
				NextSeconds += FrameSeconds;
				const double Now = FPlatformTime::Seconds();
				if (NextSeconds > Now)
				{
					FPlatformProcess::Sleep(static_cast<float>(NextSeconds - Now));
				}
				else if (Now - NextSeconds > 0.25)
				{
					NextSeconds = Now;
				}
			}

			Socket->Close();
			SocketSubsystem->DestroySocket(Socket);
			return 0;
		}

		virtual void Stop() override
		{
			if (bStopped.exchange(true, std::memory_order_acq_rel))
			{
				return;
			}

			bStopRequested.store(true, std::memory_order_relaxed);
			if (Thread != nullptr)
			{
				Thread->Kill(true);
				delete Thread;
				Thread = nullptr;
			}
		}

	private:
		bool bPsn = true;
		int32 Port = 0;
		int32 Trackers = 1;
		float Hz = 100.f;
		float Duration = 10.f;

		FRunnableThread* Thread = nullptr;
		std::atomic<bool> bStopRequested{ false };
		std::atomic<bool> bStopped{ false };
		std::atomic<uint64> Sent{ 0 };
	};

	/** Etat du banc de tracking en cours. */
	struct FScenoTrackingMeasurement
	{
		TUniquePtr<FScenoTrackingSenderThread> Sender;
		TWeakObjectPtr<AActor> TargetActor;
		UScenoTrackingSubsystem* Subsystem = nullptr;
		bool bPsn = true;
		int32 Trackers = 1;
		float Hz = 100.f;
		float Duration = 10.f;
		double StartSeconds = 0.0;
		FTransform LastTransform = FTransform::Identity;
		bool bHasTransform = false;
		int32 SceneTransformUpdates = 0;
	};

	TUniquePtr<FScenoTrackingMeasurement> CurrentMeasurement;

	void CopyTransformCallback(FScenoTrackingMeasurement* Measurement, const FTransform& Transform)
	{
		Measurement->LastTransform = Transform;
		Measurement->bHasTransform = true;
		++Measurement->SceneTransformUpdates;
	}

	void StartTrackingMeasurement(const TArray<FString>& Args)
	{
		if (CurrentMeasurement.IsValid() || (Args.Num() > 0 && Args[0].Equals(TEXT("false"), ESearchCase::IgnoreCase)))
		{
			return;
		}

		UWorld* World = FindGameWorld_Probe();
		UScenoTrackingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoTrackingSubsystem>() : nullptr;
		if (Subsystem == nullptr)
		{
			UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoTracking] Aucun monde de jeu : banc impossible."));
			return;
		}

		const bool bPsn = Args.Num() == 0 || !Args[0].Equals(TEXT("rttrpm"), ESearchCase::IgnoreCase);
		const float Duration = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 10.f;
		const float Hz = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 100.f;
		const int32 Trackers = Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 1;

		CurrentMeasurement = MakeUnique<FScenoTrackingMeasurement>();
		CurrentMeasurement->bPsn = bPsn;
		CurrentMeasurement->Trackers = Trackers;
		CurrentMeasurement->Hz = Hz;
		CurrentMeasurement->Duration = Duration;
		CurrentMeasurement->Subsystem = Subsystem;
		CurrentMeasurement->StartSeconds = FPlatformTime::Seconds();

		Subsystem->ResetStats();
		Subsystem->StartReceivers(FScenoPsnParser::DefaultPort, FScenoRttrpmParser::DefaultPort);

		// Un acteur par tracker mesure : la pose est poussee sur le game thread.
		if (UWorld* GameWorld = World)
		{
			FActorSpawnParameters SpawnParameters;
			SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AStaticMeshActor* Actor = GameWorld->SpawnActor<AStaticMeshActor>(
				AStaticMeshActor::StaticClass(), FTransform::Identity, SpawnParameters);
			if (Actor != nullptr)
			{
				Actor->SetMobility(EComponentMobility::Movable);
				if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
				{
					Actor->GetStaticMeshComponent()->SetStaticMesh(Cube);
					Actor->SetActorScale3D(FVector(0.3));
				}
				CurrentMeasurement->TargetActor = Actor;
			}
		}

		FScenoTrackingMeasurement* Measurement = CurrentMeasurement.Get();
		for (int32 Index = 0; Index < Trackers; ++Index)
		{
			const FName Key = bPsn
				? FName(*FString::Printf(TEXT("PSN.%d"), Index + 1))
				: FName(*FString::Printf(TEXT("RTTRPM.%d"), Index + 1));

			Subsystem->BindTracker(Key, [Measurement](const FTransform& Transform)
			{
				CopyTransformCallback(Measurement, Transform);
				if (Measurement->TargetActor.IsValid())
				{
					Measurement->TargetActor->SetActorTransform(Transform);
				}
			});
		}

		CurrentMeasurement->Sender = MakeUnique<FScenoTrackingSenderThread>(bPsn, bPsn
			? FScenoPsnParser::DefaultPort
			: FScenoRttrpmParser::DefaultPort, Trackers, Hz, Duration);
		CurrentMeasurement->Sender->StartThread();

		UE_LOG(LogScenoTracking, Display,
			TEXT("[ScenoTracking] BANC demarre protocole=%s duree=%.1fs hz=%.0f trackers=%d."),
			bPsn ? TEXT("PSN") : TEXT("RTTRPM"), Duration, Hz, Trackers);

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) -> bool
		{
			if (!CurrentMeasurement.IsValid())
			{
				return false;
			}

			const double Elapsed = FPlatformTime::Seconds() - CurrentMeasurement->StartSeconds;
			if (Elapsed < CurrentMeasurement->Duration)
			{
				return true;
			}

			const FScenoTrackingStats Stats = CurrentMeasurement->Subsystem->GetStats();
			const uint64 SentPackets = CurrentMeasurement->Sender->GetSent();
			const uint64 ReceivedPackets = CurrentMeasurement->bPsn ? Stats.PsnPackets : Stats.RttrpmPackets;
			const double Loss = SentPackets > 0
				? FMath::Max(0.0, static_cast<double>(SentPackets - ReceivedPackets) / SentPackets * 100.0)
				: 0.0;

			UE_LOG(LogScenoTracking, Display,
				TEXT("[ScenoTracking] RESULTAT protocole=%s duree=%.1fs hz=%.0f trackers=%d envoyes=%llu recus=%llu perte=%.3f%% ")
				TEXT("malformes=%lld mises_a_jour_modele=%lld mises_a_jour_scene=%lld latence_modele_moy=%.3fms p99=%.3fms max=%.3fms ")
				TEXT("latence_scene_moy=%.2fms p99=%.2fms max=%.2fms"),
				CurrentMeasurement->bPsn ? TEXT("PSN") : TEXT("RTTRPM"),
				CurrentMeasurement->Duration, CurrentMeasurement->Hz, CurrentMeasurement->Trackers,
				static_cast<unsigned long long>(SentPackets), static_cast<unsigned long long>(ReceivedPackets), Loss,
				Stats.MalformedPackets, Stats.ModelUpdates, Stats.SceneUpdates,
				Stats.ModelLatencyMeanMs, Stats.ModelLatencyP99Ms, Stats.ModelLatencyMaxMs,
				Stats.SceneLatencyMeanMs, Stats.SceneLatencyP99Ms, Stats.SceneLatencyMaxMs);

			if (CurrentMeasurement->bHasTransform)
			{
				const FVector Location = CurrentMeasurement->LastTransform.GetLocation();
				UE_LOG(LogScenoTracking, Display,
					TEXT("[ScenoTracking] DERNIERE POSE %s = (%.1f, %.1f, %.1f) cm, %d applications scene."),
					CurrentMeasurement->bPsn ? TEXT("PSN.1") : TEXT("RTTRPM.1"),
					Location.X, Location.Y, Location.Z, CurrentMeasurement->SceneTransformUpdates);
			}

			CurrentMeasurement->Sender->Stop();
			CurrentMeasurement->Sender.Reset();
			CurrentMeasurement->Subsystem->StopReceivers();
			CurrentMeasurement.Reset();

			ExitWhenDone();
			return false;
		}), 0.25f);
	}

	/** Auto-test enregistrement puis rejeu d'une session courte. */
	struct FScenoReplaySelfTest
	{
		TUniquePtr<FScenoTrackingSenderThread> Sender;
		UScenoTrackingSubsystem* Subsystem = nullptr;
		FString Path;
		FTransform LastRecorded = FTransform::Identity;
		bool bHasRecorded = false;
		int32 Phase = 0;
		double PhaseStart = 0.0;
		int32 ReplayUpdates = 0;
		FTransform LastReplayed = FTransform::Identity;
	};

	TUniquePtr<FScenoReplaySelfTest> CurrentReplayTest;

	void StartReplaySelfTest(const TArray<FString>& Args)
	{
		UWorld* World = FindGameWorld_Probe();
		UScenoTrackingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoTrackingSubsystem>() : nullptr;
		if (Subsystem == nullptr || CurrentReplayTest.IsValid())
		{
			return;
		}

		CurrentReplayTest = MakeUnique<FScenoReplaySelfTest>();
		FScenoReplaySelfTest* Test = CurrentReplayTest.Get();
		Test->Subsystem = Subsystem;
		Test->Path = FPaths::ProjectSavedDir() / TEXT("ScenoCapture/TrackingSession.txt");
		Test->PhaseStart = FPlatformTime::Seconds();

		Subsystem->ResetStats();
		Subsystem->StartReceivers(FScenoPsnParser::DefaultPort, FScenoRttrpmParser::DefaultPort);

		Subsystem->BindTracker(FName(TEXT("PSN.1")), [Test](const FTransform& Transform)
		{
			if (Test->Phase == 0)
			{
				Test->LastRecorded = Transform;
				Test->bHasRecorded = true;
			}
			else
			{
				++Test->ReplayUpdates;
				Test->LastReplayed = Transform;
			}
		});

		if (!Subsystem->StartRecording(Test->Path))
		{
			CurrentReplayTest.Reset();
			return;
		}

		Test->Sender = MakeUnique<FScenoTrackingSenderThread>(true, FScenoPsnParser::DefaultPort, 1, 100.f, 2.5f);
		Test->Sender->StartThread();

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) -> bool
		{
			if (!CurrentReplayTest.IsValid())
			{
				return false;
			}

			FScenoReplaySelfTest* Test = CurrentReplayTest.Get();
			const double Elapsed = FPlatformTime::Seconds() - Test->PhaseStart;

			if (Test->Phase == 0 && Elapsed >= 2.6)
			{
				if (Test->Sender.IsValid())
				{
					Test->Sender->Stop();
					Test->Sender.Reset();
				}
				Test->Subsystem->StopRecording();
				Test->Subsystem->StopReceivers();

				const bool bStarted = Test->Subsystem->StartReplay(Test->Path);
				UE_LOG(LogScenoTracking, Display, TEXT("[ScenoTracking] REJEU : enregistrement termine (%s), rejeu %s."),
					*Test->Path, bStarted ? TEXT("demarre") : TEXT("impossible"));

				Test->Phase = 1;
				Test->PhaseStart = FPlatformTime::Seconds();
				return true;
			}

			if (Test->Phase == 1 && Elapsed >= 3.0)
		{
			const FScenoTrackingStats Stats = Test->Subsystem->GetStats();
			const float Distance = Test->bHasRecorded
				? static_cast<float>(FVector::Dist(Test->LastRecorded.GetLocation(), Test->LastReplayed.GetLocation()))
				: -1.f;

			UE_LOG(LogScenoTracking, Display,
				TEXT("[ScenoTracking] REJEU RESULTAT poses_enregistrees=%d poses_rejouees=%d applications_scene=%d ")
				TEXT("ecart_derniere_pose=%.3fcm trackers=%d"),
				Stats.RecordedSamples, Stats.ReplayedSamples, Test->ReplayUpdates, Distance, Stats.ActiveTrackers);

			Test->Subsystem->StopReplay();
			CurrentReplayTest.Reset();
			ExitWhenDone();
			return false;
		}

			return true;
		}), 0.1f);
	}

	void LogTrackingStatus(const TArray<FString>& Args)
	{
		UWorld* World = FindGameWorld_Probe();
		UScenoTrackingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoTrackingSubsystem>() : nullptr;
		if (Subsystem == nullptr)
		{
			return;
		}

		const FScenoTrackingStats Stats = Subsystem->GetStats();
		UE_LOG(LogScenoTracking, Display,
			TEXT("[ScenoTracking] ETAT trackers=%d lies=%d psn=%lld rttrpm=%lld malformes=%lld modele=%lld scene=%lld ")
			TEXT("latence_modele=%.3f/%.3f/%.3fms latence_scene=%.2f/%.2f/%.2fms enregistrement=%s rejeu=%s poses_enregistrees=%d"),
			Stats.ActiveTrackers, Stats.BoundTrackers, Stats.PsnPackets, Stats.RttrpmPackets, Stats.MalformedPackets,
			Stats.ModelUpdates, Stats.SceneUpdates,
			Stats.ModelLatencyMeanMs, Stats.ModelLatencyP99Ms, Stats.ModelLatencyMaxMs,
			Stats.SceneLatencyMeanMs, Stats.SceneLatencyP99Ms, Stats.SceneLatencyMaxMs,
			Stats.bRecording ? TEXT("oui") : TEXT("non"), Stats.bReplaying ? TEXT("oui") : TEXT("non"),
			Stats.RecordedSamples);
	}

	/** Etat du banc video. */
	struct FScenoVideoMeasurement
	{
		TUniquePtr<FScenoSyntheticVideoSource> Source;
		FTSTicker::FDelegateHandle Ticker;
		double StartSeconds = 0.0;
		double MaxFlushMs = 0.0;
		double SumFlushMs = 0.0;
		int32 Frames = 0;
		int32 PushFailures = 0;
		int32 Width = 1920;
		int32 Height = 1080;
		float Duration = 10.f;
	};

	TUniquePtr<FScenoVideoMeasurement> CurrentVideoMeasurement;

	void StartVideoMeasurement(const TArray<FString>& Args)
	{
		if (CurrentVideoMeasurement.IsValid())
		{
			return;
		}

		if (FindGameWorld_Probe() == nullptr)
		{
			return;
		}

		FScenoVideoMeasurement* Measurement = new FScenoVideoMeasurement();
		CurrentVideoMeasurement.Reset(Measurement);

		Measurement->Duration = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 10.f;
		Measurement->Width = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1920;
		Measurement->Height = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1080;
		const float Hz = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 60.f;

		Measurement->Source = MakeUnique<FScenoSyntheticVideoSource>(Measurement->Width, Measurement->Height, Hz);
		FString Error;
		if (!Measurement->Source->Start(Error))
		{
			UE_LOG(LogScenoVideo, Warning, TEXT("[ScenoVideo] BANC video impossible : %s"), *Error);
			CurrentVideoMeasurement.Reset();
			return;
		}

		Measurement->StartSeconds = FPlatformTime::Seconds();
		UE_LOG(LogScenoVideo, Display, TEXT("[ScenoVideo] BANC video demarre %dx%d a %.0f Hz pendant %.1fs."),
			Measurement->Width, Measurement->Height, Hz, Measurement->Duration);

		Measurement->Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) -> bool
		{
			if (!CurrentVideoMeasurement.IsValid())
			{
				return false;
			}

			FScenoVideoSink& Sink = CurrentVideoMeasurement->Source->GetSink();

			// Derniere image : elle est copiee avant la publication vers la texture (sinon la
			// frame a deja ete consommee par le flush de ce tick).
			const double TickElapsed = FPlatformTime::Seconds() - CurrentVideoMeasurement->StartSeconds;
			const bool bLastTick = TickElapsed >= CurrentVideoMeasurement->Duration;
			TArray<uint8> LastFrame;
			int32 LastWidth = 0;
			int32 LastHeight = 0;
			if (bLastTick)
			{
				Sink.CopyLatestFrame(LastFrame, LastWidth, LastHeight);
			}

			const double FlushStart = FPlatformTime::Seconds();
			Sink.FlushToTexture();
			const double FlushMs = (FPlatformTime::Seconds() - FlushStart) * 1000.0;

			CurrentVideoMeasurement->SumFlushMs += FlushMs;
			CurrentVideoMeasurement->MaxFlushMs = FMath::Max(CurrentVideoMeasurement->MaxFlushMs, FlushMs);
			++CurrentVideoMeasurement->Frames;

			const double Elapsed = FPlatformTime::Seconds() - CurrentVideoMeasurement->StartSeconds;
			if (Elapsed < CurrentVideoMeasurement->Duration)
			{
				return true;
			}

			FScenoSinkStatsSnapshot Stats;
			Stats.Pushed = Sink.GetPushedFrames();
			Stats.Consumed = Sink.GetConsumedFrames();
			Stats.Dropped = Sink.GetDroppedFrames();
			Stats.Overwritten = Sink.GetOverwrittenFrames();
			Stats.SkippedUploads = Sink.GetSkippedUploads();

			const double Rate = CurrentVideoMeasurement->Frames / Elapsed;
			const double MeanFlush = CurrentVideoMeasurement->Frames > 0
				? CurrentVideoMeasurement->SumFlushMs / CurrentVideoMeasurement->Frames
				: 0.0;

			UE_LOG(LogScenoVideo, Display,
				TEXT("[ScenoVideo] RESULTAT video=%dx%d duree=%.1fs fps_scene=%.1f fps_source=%.1f ")
				TEXT("poussees=%llu consommees=%llu ecrasees=%llu abandonnees=%llu uploads_sautes=%llu ")
				TEXT("latence_source_texture_moy=%.2fms derniere=%.2fms flush_moy=%.2fms flush_max=%.2fms ")
				TEXT("generation_moy=%.2fms cpu_generation=%.2f%%"),
				CurrentVideoMeasurement->Width, CurrentVideoMeasurement->Height, Elapsed,
				Rate, CurrentVideoMeasurement->Source->GetGeneratedFrames() / Elapsed,
				static_cast<unsigned long long>(Stats.Pushed), static_cast<unsigned long long>(Stats.Consumed),
				static_cast<unsigned long long>(Stats.Overwritten), static_cast<unsigned long long>(Stats.Dropped),
				static_cast<unsigned long long>(Stats.SkippedUploads),
				Sink.GetMeanLatencyMs(), Sink.GetLastLatencyMs(), MeanFlush, CurrentVideoMeasurement->MaxFlushMs,
				CurrentVideoMeasurement->Source->GetMeanGenerateMs(),
				CurrentVideoMeasurement->Source->GetCpuFraction() * 100.f);

			// Controle visuel : derniere frame source ecrite en BMP.
			if (LastFrame.Num() > 0)
			{
				const FString Path = FPaths::ProjectSavedDir() / TEXT("ScenoFrames/VideoSource.bmp");
				if (ScenoVideoFrames::SaveBmp(Path, LastFrame.GetData(), LastWidth, LastHeight))
				{
					UE_LOG(LogScenoVideo, Display, TEXT("[ScenoVideo] Frame source ecrite : %s"), *Path);
				}
			}

			CurrentVideoMeasurement->Source->Stop();
			CurrentVideoMeasurement->Source.Reset();
			CurrentVideoMeasurement.Reset();

			ExitWhenDone();
			return false;
		}), 0.f);
	}

	void RunVideoMappingDemo(const TArray<FString>& Args)
	{
		UWorld* World = FindGameWorld_Probe();
		if (World == nullptr)
		{
			return;
		}

		const int32 Width = 1024;
		const int32 Height = 576;
		TArray<uint8> Frame;
		Frame.SetNumUninitialized(Width * Height * 4);
		ScenoVideoFrames::BuildTestPattern(Frame.GetData(), Width, Height);

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SpawnParameters);
		if (Holder == nullptr)
		{
			return;
		}

		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("SurfaceRoot"));
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		Holder->SetActorLocation(FVector(0.0, 0.0, 300.0));

		UScenoVideoSurfaceComponent* Surface = NewObject<UScenoVideoSurfaceComponent>(Holder, TEXT("LedWall"));
		Surface->SetupAttachment(Root);
		Surface->RegisterComponent();
		Surface->MappingKey = TEXT("Step10LedWall");
		Surface->SurfaceResolution = FIntPoint(640, 360);
		Surface->EdgeFeather = 0.04f;
		Surface->BlendWeight = 1.f;

		// Mur LED local : 1280 x 720 cm, face a l'axe X.
		const TArray<FVector> Corners = {
			FVector(0.0, -320.0, 180.0), FVector(0.0, 320.0, 180.0),
			FVector(0.0, 320.0, -180.0), FVector(0.0, -320.0, -180.0) };
		Surface->SetCorners(Corners);
		Surface->SetSourceFrame(Frame.GetData(), Width, Height);

		// Mire mesuree : coins du mur releves avec une petite erreur d'operateur.
		const FTransform HolderTransform = Holder->GetActorTransform();
		const FVector Offsets[4] = {
			FVector(0.0, 0.6, 0.4), FVector(0.0, -0.5, 0.3), FVector(0.0, -0.4, 0.6), FVector(0.0, 0.7, -0.4) };
		TArray<FVector> Mire;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Mire.Add(HolderTransform.TransformPosition(Corners[Index] + Offsets[Index]));
		}

		const float ErrorBefore = Surface->CalibrateToMire(Mire);
		const float RoundTrip = Surface->GetRoundTripErrorCm();
		const float RebuildMs = Surface->GetLastRebuildMs();

		const bool bSaved = Surface->SaveMapping();
		const bool bLoaded = Surface->LoadMapping();
		const float LoadedRoundTrip = Surface->GetRoundTripErrorCm();

		// Controles visuels : source et rendu deforme.
		const FString Folder = FPaths::ProjectSavedDir() / TEXT("ScenoFrames");
		IFileManager::Get().MakeDirectory(*Folder, true);
		ScenoVideoFrames::SaveBmp(Folder / TEXT("MappingSource.bmp"), Frame.GetData(), Width, Height);
		const TArray<uint8>& Warped = Surface->GetWarpedFrame();
		if (Warped.Num() > 0)
		{
			ScenoVideoFrames::SaveBmp(Folder / TEXT("MappingWarped.bmp"),
				Warped.GetData(), Surface->SurfaceResolution.X, Surface->SurfaceResolution.Y);
		}

		// Verite terrain : un point de la mire doit retomber sur la meme UV dans la source.
		FVector2D ProbeUV(0.0, 0.0);
		const FVector ProbePoint = HolderTransform.TransformPosition(FVector(0.0, 0.0, 0.0));
		const bool bHasProbe = Surface->GetQuad().PointToUV(
			HolderTransform.InverseTransformPosition(ProbePoint), ProbeUV);

		UE_LOG(LogScenoVideo, Display,
			TEXT("[ScenoVideo] MAPPING RESULTAT surface=%dx%d source=%dx%d erreur_mire_avant=%.3fcm aller_retour=%.3fcm ")
			TEXT("apres_rechargement=%.3fcm reconstruction=%.2fms uv_centre=(%.4f;%.4f) valide=%s sauvegarde=%s chargement=%s"),
			Surface->SurfaceResolution.X, Surface->SurfaceResolution.Y, Width, Height,
			ErrorBefore, RoundTrip, LoadedRoundTrip, RebuildMs, ProbeUV.X, ProbeUV.Y,
			bHasProbe ? TEXT("oui") : TEXT("non"), bSaved ? TEXT("oui") : TEXT("non"), bLoaded ? TEXT("oui") : TEXT("non"));

		UE_LOG(LogScenoVideo, Display, TEXT("[ScenoVideo] Images de controle : %s"), *Folder);

		ExitWhenDone();
	}

	/** Banc Live Link : publie les poses des trackers et relit les sujets par le client Live Link. */
	TUniquePtr<FScenoTrackingSenderThread> LiveLinkBenchSender;

	void RunLiveLinkBench(const TArray<FString>& Args)
	{
		UWorld* World = FindGameWorld_Probe();
		UScenoTrackingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoTrackingSubsystem>() : nullptr;
		if (Subsystem == nullptr || LiveLinkBenchSender.IsValid())
		{
			return;
		}

		ILiveLinkClient* Client = FScenoLiveLinkSource::GetLiveLinkClient();
		UE_LOG(LogScenoTracking, Display, TEXT("[ScenoLiveLink] Client Live Link %s."),
			Client != nullptr ? TEXT("present") : TEXT("absent (plugin Live Link non charge)"));

		const float Duration = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 3.f;
		const int32 Trackers = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 2;

		Subsystem->ResetStats();
		Subsystem->StartReceivers(FScenoPsnParser::DefaultPort, FScenoRttrpmParser::DefaultPort);
		Subsystem->BindTracker(FName(TEXT("PSN.1")), [](const FTransform&) {});

		LiveLinkBenchSender = MakeUnique<FScenoTrackingSenderThread>(
			true, FScenoPsnParser::DefaultPort, Trackers, 100.f, Duration);
		LiveLinkBenchSender->StartThread();

		const double StartSeconds = FPlatformTime::Seconds();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Subsystem, Duration, StartSeconds, Trackers](float) -> bool
		{
			if (FPlatformTime::Seconds() - StartSeconds < Duration + 0.5)
			{
				return true;
			}

			const FScenoTrackingStats Stats = Subsystem->GetStats();
			ILiveLinkClient* Client = FScenoLiveLinkSource::GetLiveLinkClient();
			const int32 Subjects = Client != nullptr ? Client->GetSubjects(false, false).Num() : 0;

			// Relecture par le client : la pose publiee doit correspondre au modele.
			float ErrorCm = -1.f;
			if (Client != nullptr)
			{
				FLiveLinkSubjectFrameData Frame;
				if (Client->EvaluateFrame_AnyThread(FLiveLinkSubjectName(FName(TEXT("PSN.1"))),
					ULiveLinkTransformRole::StaticClass(), Frame))
				{
					if (const FLiveLinkTransformFrameData* LiveData = Frame.FrameData.Cast<FLiveLinkTransformFrameData>())
					{
						bool bModelValid = false;
						const FTransform Model = Subsystem->GetTrackerTransform(FName(TEXT("PSN.1")), bModelValid);
						if (bModelValid)
						{
							ErrorCm = static_cast<float>(FVector::Dist(Model.GetLocation(), LiveData->Transform.GetLocation()));
						}
					}
				}
			}

			UE_LOG(LogScenoTracking, Display,
				TEXT("[ScenoLiveLink] RESULTAT client=%s trackers=%d sujets=%d frames_publiees=%lld frames_modele=%lld ecart_pose=%.3fcm"),
				Client != nullptr ? TEXT("present") : TEXT("absent"), Trackers, Subjects,
				Stats.LiveLinkFrames, Stats.ModelUpdates, ErrorCm);

			if (LiveLinkBenchSender.IsValid())
			{
				LiveLinkBenchSender->Stop();
				LiveLinkBenchSender.Reset();
			}
			Subsystem->StopReceivers();
			ExitWhenDone();
			return false;
		}), 0.1f);
	}

	/**
	 * Banc Live Link de bout en bout : un acteur de la carte porte un ULiveLinkComponentController
	 * abonne au sujet « PSN.<n> ». Le composant ecrit lui-meme la pose recue sur son composant
	 * pilote, et le banc compare cette pose au modele du sous-systeme a chaque frame.
	 */
	struct FScenoLiveLinkComponentBench
	{
		TUniquePtr<FScenoTrackingSenderThread> Sender;
		UScenoTrackingSubsystem* Subsystem = nullptr;
		AActor* Actor = nullptr;
		ULiveLinkComponentController* Controller = nullptr;
		FDelegateHandle TickedHandle;
		FName Subject;
		double StartSeconds = 0.0;
		float Duration = 3.f;
		int32 Trackers = 1;
		/** Frames evaluees par le composant (donnees valides seulement). */
		int32 Frames = 0;
		/** Frames ou la pose de l'acteur a effectivement change. */
		int32 MovedFrames = 0;
		/** Ecart acteur <-> modele au meme instant (latence de livraison incluse). */
		double SumErrorCm = 0.0;
		double MaxErrorCm = 0.0;
		/** Ecart acteur <-> pose recue : doit rester nul si le controleur applique correctement. */
		double SumFrameErrorCm = 0.0;
		double MaxFrameErrorCm = 0.0;
		/** Age de la pose consommee : reception du paquet -> application par le composant. */
		double SumAgeMs = 0.0;
		double MaxAgeMs = 0.0;
		FVector LastActorLocation = FVector::ZeroVector;
		FVector LastModelLocation = FVector::ZeroVector;
		bool bHasPose = false;
	};

	TUniquePtr<FScenoLiveLinkComponentBench> CurrentLiveLinkComponentBench;

	void StartLiveLinkComponentBench(const TArray<FString>& Args)
	{
		UWorld* World = FindGameWorld_Probe();
		UScenoTrackingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoTrackingSubsystem>() : nullptr;
		if (Subsystem == nullptr || CurrentLiveLinkComponentBench.IsValid())
		{
			return;
		}

		if (FScenoLiveLinkSource::GetLiveLinkClient() == nullptr)
		{
			UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoLiveLink] Plugin Live Link absent : composant non testable."));
			ExitWhenDone();
			return;
		}

		FScenoLiveLinkComponentBench* Bench = new FScenoLiveLinkComponentBench();
		CurrentLiveLinkComponentBench.Reset(Bench);
		Bench->Subsystem = Subsystem;
		Bench->Duration = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 3.f;
		Bench->Trackers = Args.Num() > 1 ? FMath::Max(1, FCString::Atoi(*Args[1])) : 1;
		Bench->Subject = FName(TEXT("PSN.1"));

		// Acteur de la carte, pilote par le composant Live Link.
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(), FTransform::Identity, SpawnParameters);
		if (Actor == nullptr)
		{
			CurrentLiveLinkComponentBench.Reset();
			return;
		}

		Actor->SetMobility(EComponentMobility::Movable);
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Actor->GetStaticMeshComponent()->SetStaticMesh(Cube);
			Actor->SetActorScale3D(FVector(0.3));
		}
		Bench->Actor = Actor;

		ULiveLinkComponentController* Controller = NewObject<ULiveLinkComponentController>(
			Actor, TEXT("LiveLinkConsumer"));
		Controller->bUpdateInEditor = false;
		Controller->RegisterComponent();
		Controller->SetSubjectRepresentation(FLiveLinkSubjectRepresentation(
			FLiveLinkSubjectName(Bench->Subject), ULiveLinkTransformRole::StaticClass()));
		Controller->SetControllerClassForRole(
			ULiveLinkTransformRole::StaticClass(), ULiveLinkTransformController::StaticClass());
		Controller->SetControlledComponent(ULiveLinkTransformRole::StaticClass(), Actor->GetStaticMeshComponent());
		Bench->Controller = Controller;

		ULiveLinkTransformController* TransformController = Cast<ULiveLinkTransformController>(
			Controller->ControllerMap.FindRef(ULiveLinkTransformRole::StaticClass()));
		if (TransformController != nullptr)
		{
			// Le sujet ne publie pas d'echelle : le controleur ne doit pas l'ecraser.
			TransformController->TransformData.bUseScale = false;
		}

		UActorComponent* Driven = Controller->GetControlledComponent(ULiveLinkTransformRole::StaticClass());
		UE_LOG(LogScenoTracking, Display,
			TEXT("[ScenoLiveLink] COMPOSANT acteur=%s sujet=%s composant_pilote=%s controleur=%s"),
			*Actor->GetName(), *Bench->Subject.ToString(),
			Driven != nullptr ? *Driven->GetName() : TEXT("aucun"),
			TransformController != nullptr ? *TransformController->GetClass()->GetName() : TEXT("aucun"));

		Bench->TickedHandle = Controller->OnLiveLinkControllersTicked().AddLambda(
			[Bench, Subsystem](const ULiveLinkComponentController* const, const FLiveLinkSubjectFrameData& SubjectData)
		{
			const FLiveLinkTransformFrameData* LiveData = SubjectData.FrameData.Cast<FLiveLinkTransformFrameData>();
			if (LiveData == nullptr || Bench->Actor == nullptr)
			{
				return;
			}

			++Bench->Frames;

			const double AgeMs = (FPlatformTime::Seconds() - LiveData->WorldTime.GetSourceTime()) * 1000.0;
			Bench->SumAgeMs += AgeMs;
			Bench->MaxAgeMs = FMath::Max(Bench->MaxAgeMs, AgeMs);

			const FVector ActorLocation = Bench->Actor->GetActorLocation();
			const double FrameErrorCm = FVector::Dist(ActorLocation, LiveData->Transform.GetLocation());
			Bench->SumFrameErrorCm += FrameErrorCm;
			Bench->MaxFrameErrorCm = FMath::Max(Bench->MaxFrameErrorCm, FrameErrorCm);

			bool bModelValid = false;
			const FTransform Model = Subsystem->GetTrackerTransform(Bench->Subject, bModelValid);
			if (bModelValid)
			{
				const double ErrorCm = FVector::Dist(ActorLocation, Model.GetLocation());
				Bench->SumErrorCm += ErrorCm;
				Bench->MaxErrorCm = FMath::Max(Bench->MaxErrorCm, ErrorCm);
				Bench->LastModelLocation = Model.GetLocation();
			}

			if (Bench->bHasPose && FVector::Dist(ActorLocation, Bench->LastActorLocation) > 0.01)
			{
				++Bench->MovedFrames;
			}
			Bench->LastActorLocation = ActorLocation;
			Bench->bHasPose = true;
		});

		Subsystem->ResetStats();
		Subsystem->StartReceivers(FScenoPsnParser::DefaultPort, FScenoRttrpmParser::DefaultPort);
		Bench->StartSeconds = FPlatformTime::Seconds();
		Bench->Sender = MakeUnique<FScenoTrackingSenderThread>(
			true, FScenoPsnParser::DefaultPort, Bench->Trackers, 100.f, Bench->Duration);
		Bench->Sender->StartThread();

		UE_LOG(LogScenoTracking, Display,
			TEXT("[ScenoLiveLink] BANC composant demarre duree=%.1fs trackers=%d sujet=%s."),
			Bench->Duration, Bench->Trackers, *Bench->Subject.ToString());

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) -> bool
		{
			if (!CurrentLiveLinkComponentBench.IsValid())
			{
				return false;
			}

			FScenoLiveLinkComponentBench* Bench = CurrentLiveLinkComponentBench.Get();
			if (FPlatformTime::Seconds() - Bench->StartSeconds < Bench->Duration + 0.5)
			{
				return true;
			}

			Bench->Controller->OnLiveLinkControllersTicked().Remove(Bench->TickedHandle);

			const FScenoTrackingStats Stats = Bench->Subsystem->GetStats();
			const double MeanErrorCm = Bench->Frames > 0 ? Bench->SumErrorCm / Bench->Frames : -1.0;
			const double MeanFrameErrorCm = Bench->Frames > 0 ? Bench->SumFrameErrorCm / Bench->Frames : -1.0;
			const double MeanAgeMs = Bench->Frames > 0 ? Bench->SumAgeMs / Bench->Frames : -1.0;

			UE_LOG(LogScenoTracking, Display,
				TEXT("[ScenoLiveLink] COMPOSANT RESULTAT duree=%.1fs trackers=%d sujet=%s frames_composant=%d frames_deplacees=%d ")
				TEXT("ecart_pose_recue_moy=%.3fcm max=%.3fcm ecart_modele_moy=%.3fcm max=%.3fcm ")
				TEXT("age_pose_moy=%.2fms max=%.2fms ")
				TEXT("acteur=(%.1f;%.1f;%.1f) modele=(%.1f;%.1f;%.1f) frames_publiees=%lld sujets=%d"),
				Bench->Duration, Bench->Trackers, *Bench->Subject.ToString(),
				Bench->Frames, Bench->MovedFrames,
				MeanFrameErrorCm, Bench->MaxFrameErrorCm, MeanErrorCm, Bench->MaxErrorCm,
				MeanAgeMs, Bench->MaxAgeMs,
				Bench->LastActorLocation.X, Bench->LastActorLocation.Y, Bench->LastActorLocation.Z,
				Bench->LastModelLocation.X, Bench->LastModelLocation.Y, Bench->LastModelLocation.Z,
				Stats.LiveLinkFrames, Stats.LiveLinkSubjects);

			if (Bench->Sender.IsValid())
			{
				Bench->Sender->Stop();
				Bench->Sender.Reset();
			}
			Bench->Subsystem->StopReceivers();
			CurrentLiveLinkComponentBench.Reset();

			ExitWhenDone();
			return false;
		}), 0.1f);
	}

	void LogLiveLinkStatus(const TArray<FString>& Args)
	{
		UWorld* World = FindGameWorld_Probe();
		UScenoTrackingSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoTrackingSubsystem>() : nullptr;
		const FScenoTrackingStats Stats = Subsystem != nullptr ? Subsystem->GetStats() : FScenoTrackingStats();

		UE_LOG(LogScenoTracking, Display,
			TEXT("[ScenoLiveLink] ETAT client=%s sujets=%d frames_publiees=%lld trackers=%d lies=%d"),
			FScenoLiveLinkSource::GetLiveLinkClient() != nullptr ? TEXT("present") : TEXT("absent"),
			Stats.LiveLinkSubjects, Stats.LiveLinkFrames, Stats.ActiveTrackers, Stats.BoundTrackers);
	}

	void LogVideoSources(const TArray<FString>& Args)
	{
		FScenoNdiReceiver Ndi;
		FScenoSpoutReceiver Spout;
		FString NdiRuntime;
		FString SpoutRuntime;
		Ndi.Discover(NdiRuntime);
		Spout.Discover(SpoutRuntime);

		UE_LOG(LogScenoVideo, Display, TEXT("[ScenoVideo] SOURCES NDI=%s | Spout=%s"),
			*Ndi.GetStatus(), *Spout.GetStatus());
	}
}

static FAutoConsoleCommand ScenoMeasurePsnCommand(
	TEXT("Sceno.MeasurePsn"),
	TEXT("Mesure le tracking PSN : Sceno.MeasurePsn <secondes> <hz> <trackers>."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		TArray<FString> Forward;
		Forward.Add(TEXT("psn"));
		Forward.Append(Args);
		StartTrackingMeasurement(Forward);
	}));

static FAutoConsoleCommand ScenoMeasureRttrpmCommand(
	TEXT("Sceno.MeasureRttrpm"),
	TEXT("Mesure le tracking RTTrPM : Sceno.MeasureRttrpm <secondes> <hz> <trackers>."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		TArray<FString> Forward;
		Forward.Add(TEXT("rttrpm"));
		Forward.Append(Args);
		StartTrackingMeasurement(Forward);
	}));

static FAutoConsoleCommand ScenoTrackingReplayCommand(
	TEXT("Sceno.TrackingReplay"),
	TEXT("Auto-test enregistrement PSN puis rejeu de la session."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&StartReplaySelfTest));

static FAutoConsoleCommand ScenoTrackingStatusCommand(
	TEXT("Sceno.TrackingStatus"),
	TEXT("Affiche l'etat du tracking (trackers, latences, enregistrement)."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&LogTrackingStatus));

static FAutoConsoleCommand ScenoMeasureVideoCommand(
	TEXT("Sceno.MeasureVideo"),
	TEXT("Mesure la chaine video : Sceno.MeasureVideo <secondes> <largeur> <hauteur> <hz>."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&StartVideoMeasurement));

static FAutoConsoleCommand ScenoVideoMappingDemoCommand(
	TEXT("Sceno.VideoMappingDemo"),
	TEXT("Calibration 4 points + mapping video : ecrit les images de controle dans Saved/ScenoFrames."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RunVideoMappingDemo));

static FAutoConsoleCommand ScenoLiveLinkBenchCommand(
	TEXT("Sceno.MeasureLiveLink"),
	TEXT("Publie des poses PSN vers Live Link et relit les sujets : Sceno.MeasureLiveLink <secondes> <trackers>."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RunLiveLinkBench));

static FAutoConsoleCommand ScenoLiveLinkComponentCommand(
	TEXT("Sceno.MeasureLiveLinkComponent"),
	TEXT("Consomme Live Link par un LiveLinkComponentController : Sceno.MeasureLiveLinkComponent <secondes> <trackers>."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&StartLiveLinkComponentBench));

static FAutoConsoleCommand ScenoLiveLinkStatusCommand(
	TEXT("Sceno.LiveLinkStatus"),
	TEXT("Affiche l'etat de la source Live Link (client, sujets, frames publiees)."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&LogLiveLinkStatus));

static FAutoConsoleCommand ScenoVideoSourcesCommand(
	TEXT("Sceno.VideoSources"),
	TEXT("Affiche l'etat des sources NDI et Spout."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&LogVideoSources));
