// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Panels/SScenoPanels.h"
#include "Scene/ScenoAccessoryWorkspace.h"
#include "Viewport/SScenoViewport.h"
#include "Viewport/ScenoViewportClient.h"
#include "ScenoViewportBridge.h"
#include "Db/ScenoDatabase.h"
#include "Binding/ScenoChangeBus.h"
#include "Widgets/SWindow.h"

namespace
{
	/** Etat de la preuve automatisee (`-ScenoProof`) : captures et cadence, sans clic. */
	double GScenoProofStart = 0.0;
	bool GScenoProofViewportShot = false;
	bool GScenoProofPanelShot = false;
	bool GScenoProofMeasured = false;
	bool GScenoProofMvrShot = false;
	double GScenoProofFrameSum = 0.0;
	int32 GScenoProofFrameCount = 0;

	/** Fenetre de demonstration : une seule a la fois, ramenee au premier plan si on la redemande. */
	TSharedPtr<SWindow> GScenoViewportWindow;

	/** Fenetre des panneaux (E15, E13) et l'espace de travail qu'elle affiche. */
	TSharedPtr<SWindow> GScenoPanelWindow;
	TSharedPtr<FScenoAccessoryWorkspace> GScenoPanelWorkspace;

	void OpenScenoViewportWindow()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}

		if (GScenoViewportWindow.IsValid())
		{
			GScenoViewportWindow->BringToFront(true);
			return;
		}

		GScenoViewportWindow = SNew(SWindow)
			.Title(FText::FromString(TEXT("ScenoSuite - Viewport 3D (T7)")))
			.ClientSize(FVector2D(1280.0, 720.0))
			.SizingRule(ESizingRule::UserSized)
			.SupportsMinimize(true)
			.SupportsMaximize(true)
			[
				SNew(SScenoViewport)
			];

		// E18 : scene de demonstration (300 fixtures + cables) si -ScenoProof.
		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProof")))
		{
			const TSharedRef<SScenoViewport> VP =
				StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
			const TSharedPtr<FScenoViewportClient> Cli = VP->GetClient();
			if (Cli.IsValid())
			{
				Cli->GenerateDemoScene(300, 200.0);
				UE_LOG(LogTemp, Display, TEXT("[ScenoProof] scene demo : %d fixtures, %d cables"),
					Cli->GetFixtureCount(), Cli->GetCableCount());
			}
		}

		FSlateApplication::Get().AddWindow(GScenoViewportWindow.ToSharedRef());
	}

	void CloseScenoViewportWindow()
	{
		if (GScenoViewportWindow.IsValid())
		{
			GScenoViewportWindow->RequestDestroyWindow();
			GScenoViewportWindow.Reset();
		}
	}

	void OpenScenoPanelsWindow()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}

		if (GScenoPanelWindow.IsValid())
		{
			GScenoPanelWindow->BringToFront(true);
			return;
		}

		GScenoPanelWorkspace = MakeShared<FScenoAccessoryWorkspace>();
		FString Error;
		const FString DatabasePath = FPaths::ProjectSavedDir() / TEXT("ScenoSuite/Panels/accessoires.db");
		if (!GScenoPanelWorkspace->Open(DatabasePath, TEXT("Démo accessoires"), true, Error))
		{
			UE_LOG(LogTemp, Error, TEXT("[ScenoPanels] ouverture impossible : %s"), *Error);
			GScenoPanelWorkspace.Reset();
			return;
		}

		const FString MvrPath = FPaths::ConvertRelativePathToFull(
			FPaths::ProjectPluginsDir() / TEXT("ScenoCAD/TestData/MVR/FestivalGrandMA3.mvr"));

		GScenoPanelWindow = SNew(SWindow)
			.Title(FText::FromString(TEXT("ScenoSuite - Accessoires et import MVR (E15/E13)")))
			.ClientSize(FVector2D(1180.0, 760.0))
			.SizingRule(ESizingRule::UserSized)
			.SupportsMinimize(true)
			.SupportsMaximize(true)
			[
				SNew(SSCenoPanels)
				.Workspace(GScenoPanelWorkspace)
				.InitialMvrPath(MvrPath)
			];

		FSlateApplication::Get().AddWindow(GScenoPanelWindow.ToSharedRef());
	}

	/** Capture un widget Slate dans un PNG : preuve sans dependre d'un handle de bureau. */
	bool SaveWidgetShot(const TSharedRef<SWidget>& Widget, const FString& Path)
	{
		TArray<FColor> Colors;
		FIntVector Size;
		if (!FSlateApplication::Get().TakeScreenshot(Widget, Colors, Size) || Size.X <= 0 || Size.Y <= 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[ScenoProof] capture impossible : %s"), *Path);
			return false;
		}

		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y,
			TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png);

		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		const bool bSaved = FFileHelper::SaveArrayToFile(Png, *Path);
		UE_LOG(LogTemp, Display, TEXT("[ScenoProof] %s %dx%d %s"),
			*FPaths::GetCleanFilename(Path), Size.X, Size.Y, bSaved ? TEXT("ecrite") : TEXT("ECHEC"));
		return bSaved;
	}

	void LogViewportFps(const TCHAR* When)
	{
		if (!GScenoViewportWindow.IsValid())
		{
			UE_LOG(LogTemp, Display, TEXT("[ScenoProof] %s : pas de fenetre de viewport"), When);
			return;
		}

		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		const TSharedPtr<FScenoViewportClient> Client = Viewport->GetClient();
		if (!Client.IsValid())
		{
			UE_LOG(LogTemp, Display, TEXT("[ScenoProof] %s : client absent"), When);
			return;
		}

		UE_LOG(LogTemp, Display, TEXT("[ScenoProof] %s : %s · %d seg · %d vol · %d fixt · %d cabl · %.3f ms 3D · %dx%d"),
			When, *Client->GetFrameStats().Describe(), Client->GetLastGridSegments(),
			Client->GetLastVolumeCount(), Client->GetLastFixtureCount(), Client->GetLastCableCount(),
			Client->GetLastPreviewMs(),
			FMath::RoundToInt(Client->GetViewportSize().X), FMath::RoundToInt(Client->GetViewportSize().Y));
	}

	void StartProofTicker()
	{
		GScenoProofStart = FPlatformTime::Seconds();
		GScenoProofViewportShot = false;
		GScenoProofPanelShot = false;
		GScenoProofMeasured = false;
		GScenoProofMvrShot = false;
		GScenoProofFrameSum = 0.0;
		GScenoProofFrameCount = 0;

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float DeltaSeconds)
		{
			const double Elapsed = FPlatformTime::Seconds() - GScenoProofStart;
			const FString Screenshots = FPaths::ProjectSavedDir() / TEXT("Screenshots");
			GScenoProofFrameSum += DeltaSeconds;
			++GScenoProofFrameCount;

			if (Elapsed > 8.0 && !GScenoProofViewportShot)
			{
				GScenoProofViewportShot = true;
				if (GScenoViewportWindow.IsValid())
				{
					SaveWidgetShot(GScenoViewportWindow->GetContent(),
						Screenshots / TEXT("auto-viewport.png"));
				}
				LogViewportFps(TEXT("apres 8 s"));
			}

			if (Elapsed > 12.0 && !GScenoProofPanelShot)
			{
				GScenoProofPanelShot = true;
				if (GScenoPanelWindow.IsValid())
				{
					SaveWidgetShot(GScenoPanelWindow->GetContent(),
						Screenshots / TEXT("auto-panels.png"));

					// Puis l'onglet MVR : l'apercu du fichier reel du grandMA3.
					const TSharedPtr<SSCenoPanels> Panels = StaticCastSharedPtr<SSCenoPanels>(
						GScenoPanelWindow->GetContent().ToSharedPtr());
					if (Panels.IsValid())
					{
						Panels->ShowMvrTab();
						Panels->AnalyzeCurrentMvr();
					}
				}
			}

			if (Elapsed > 14.0 && GScenoProofPanelShot && !GScenoProofMvrShot)
			{
				GScenoProofMvrShot = true;
				if (GScenoPanelWindow.IsValid())
				{
					SaveWidgetShot(GScenoPanelWindow->GetContent(),
						Screenshots / TEXT("auto-panels-mvr.png"));
				}
			}

			if (Elapsed > 24.0 && !GScenoProofMeasured)
			{
				GScenoProofMeasured = true;
				LogViewportFps(TEXT("apres 24 s"));
				UE_LOG(LogTemp, Display, TEXT("[ScenoProof] boucle moteur : %.1f fps sur %d images"),
					GScenoProofFrameSum > 0.0 ? GScenoProofFrameCount / GScenoProofFrameSum : 0.0,
					GScenoProofFrameCount);
			}

			return Elapsed < 30.0;
		}), 0.5f);
	}

	void CloseScenoPanelsWindow()
	{
		if (GScenoPanelWindow.IsValid())
		{
			GScenoPanelWindow->RequestDestroyWindow();
			GScenoPanelWindow.Reset();
		}
		if (GScenoPanelWorkspace.IsValid())
		{
			GScenoPanelWorkspace->Close();
			GScenoPanelWorkspace.Reset();
		}
	}
}

namespace ScenoViewportBridge
{
	SCENOVIEWPORT_API void ConnectToProject(FScenoDatabase& Database, const FString& ProjectId, FScenoChangeBus* Bus)
	{
		if (!GScenoViewportWindow.IsValid())
		{
			UE_LOG(LogTemp, Display, TEXT("[ScenoViewportBridge] pas de fenetre de viewport ouverte"));
			return;
		}

		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		const TSharedPtr<FScenoViewportClient> Client = Viewport->GetClient();
		if (Client.IsValid())
		{
			Client->SetDatabase(&Database, ProjectId, Bus);
			UE_LOG(LogTemp, Display, TEXT("[ScenoViewportBridge] viewport branche sur le projet %s (%d fixtures, %d cables)"),
				*ProjectId, Client->GetFixtureCount(), Client->GetCableCount());
		}
	}

	SCENOVIEWPORT_API void DisconnectFromProject()
	{
		if (!GScenoViewportWindow.IsValid())
		{
			return;
		}

		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		const TSharedPtr<FScenoViewportClient> Client = Viewport->GetClient();
		if (Client.IsValid())
		{
			Client->SetDatabase(nullptr, FString(), nullptr);
		}
	}

	SCENOVIEWPORT_API bool IsConnectedToProject()
	{
		if (!GScenoViewportWindow.IsValid())
		{
			return false;
		}

		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		const TSharedPtr<FScenoViewportClient> Client = Viewport->GetClient();
		return Client.IsValid() && Client->IsConnectedToProject();
	}

	SCENOVIEWPORT_API bool SetRoom(const FScenoRoom& Room)
	{
		if (!GScenoViewportWindow.IsValid())
		{
			return false;
		}

		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		const TSharedPtr<FScenoViewportClient> Client = Viewport->GetClient();
		if (!Client.IsValid())
		{
			return false;
		}
		Client->SetRoom(Room);
		return true;
	}

	SCENOVIEWPORT_API void ClearRoom()
	{
		if (!GScenoViewportWindow.IsValid())
		{
			return;
		}

		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		const TSharedPtr<FScenoViewportClient> Client = Viewport->GetClient();
		if (Client.IsValid())
		{
			Client->ClearRoom();
		}
	}

	SCENOVIEWPORT_API void ReloadScene()
	{
		if (!GScenoViewportWindow.IsValid())
		{
			return;
		}

		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		const TSharedPtr<FScenoViewportClient> Client = Viewport->GetClient();
		if (Client.IsValid())
		{
			Client->LoadFixtureTypes();
			Client->LoadScene();
			Client->LoadRoom();
		}
	}
}

/**
 * Module runtime du viewport et des panneaux (E17, E15, E13). Aucune dependance a UnrealEd :
 * le viewport et les panneaux doivent exister dans un build de jeu comme dans l'editeur.
 *
 * Quatre façons de montrer les fenetres : les commandes `ScenoViewport.Open` et
 * `ScenoViewport.Panels` (console), et les options `-ScenoViewportWindow`, `-ScenoPanelWindow`
 * au demarrage. C'est ce qui permet de verifier a l'ecran ce que les tests verifient en nombres.
 */
class FScenoViewportModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		OpenCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScenoViewport.Open"),
			TEXT("Ouvre la fenetre de viewport ScenoSuite (camera orbitale, grille metrique)."),
			FConsoleCommandDelegate::CreateStatic(&OpenScenoViewportWindow));

		CloseCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScenoViewport.Close"),
			TEXT("Ferme la fenetre de viewport ScenoSuite."),
			FConsoleCommandDelegate::CreateStatic(&CloseScenoViewportWindow));

		OpenPanelsCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScenoViewport.Panels"),
			TEXT("Ouvre les panneaux Accessoires (E15) et Import MVR (E13)."),
			FConsoleCommandDelegate::CreateStatic(&OpenScenoPanelsWindow));

		ClosePanelsCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScenoViewport.ClosePanels"),
			TEXT("Ferme les panneaux Accessoires et Import MVR."),
			FConsoleCommandDelegate::CreateStatic(&CloseScenoPanelsWindow));

		PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddLambda([]()
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoViewportWindow")))
			{
				OpenScenoViewportWindow();
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoPanelWindow")))
			{
				OpenScenoPanelsWindow();
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProof")))
			{
				// Preuve automatisee : ouvre les deux fenetres, capture et mesure sans intervention.
				OpenScenoViewportWindow();
				OpenScenoPanelsWindow();
				StartProofTicker();
			}
		});
	}

	virtual void ShutdownModule() override
	{
		CloseScenoPanelsWindow();
		CloseScenoViewportWindow();

		if (PostEngineInitHandle.IsValid())
		{
			FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
			PostEngineInitHandle.Reset();
		}
		if (OpenCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(OpenCommand);
			OpenCommand = nullptr;
		}
		if (CloseCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(CloseCommand);
			CloseCommand = nullptr;
		}
		if (OpenPanelsCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(OpenPanelsCommand);
			OpenPanelsCommand = nullptr;
		}
		if (ClosePanelsCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(ClosePanelsCommand);
			ClosePanelsCommand = nullptr;
		}
	}

private:
	IConsoleCommand* OpenCommand = nullptr;
	IConsoleCommand* CloseCommand = nullptr;
	IConsoleCommand* OpenPanelsCommand = nullptr;
	IConsoleCommand* ClosePanelsCommand = nullptr;
	FDelegateHandle PostEngineInitHandle;
};

IMPLEMENT_MODULE(FScenoViewportModule, ScenoViewport)
