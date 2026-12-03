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
#include "Scene/ScenoCableLabels.h"
#include "Viewport/SScenoViewport.h"
#include "Viewport/ScenoViewportClient.h"
#include "ScenoViewportBridge.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Binding/ScenoChangeBus.h"
#include "Widgets/SWindow.h"

namespace
{
	/** Capture d'un widget Slate en PNG (defini plus bas, utilise par les preuves). */
	bool SaveWidgetShot(const TSharedRef<SWidget>& Widget, const FString& Path);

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

		// P1 : etiquettes de cables lisibles au milieu du trace, capturees par `-ScenoProofLabels`.
		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProofLabels")))
		{
			const TSharedRef<SScenoViewport> LabelViewport =
				StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
			const TSharedPtr<FScenoViewportClient> LabelClient = LabelViewport->GetClient();
			if (LabelClient.IsValid())
			{
				LabelClient->GenerateDemoScene(6, 200.0);
				TArray<FScenoViewportCable> LabelCables = LabelClient->GetCables();
				TArray<FString> UsedLabels;
				for (FScenoViewportCable& Cable : LabelCables)
				{
					// Meme regle qu'a la creation : prefixe du calque de depart, jamais de reemploi.
					Cable.Label = ScenoCableLabels::NextLabel(UsedLabels,
						UsedLabels.Num() < 3 ? TEXT("Cour") : TEXT("Jardin"));
					UsedLabels.Add(Cable.Label);
				}
				LabelClient->SetCables(LabelCables);
				LabelClient->SetLabelsVisible(true);
				UE_LOG(LogTemp, Display, TEXT("[ScenoProofLabels] %d fixtures, %d cables etiquetes"),
					LabelClient->GetFixtureCount(), LabelCables.Num());
			}
		}

		// Vue 3D : six familles de materiel cote a cote, capturees par `-ScenoProofGear`.
		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProofGear")))
		{
			const TSharedRef<SScenoViewport> GearViewport =
				StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
			const TSharedPtr<FScenoViewportClient> GearClient = GearViewport->GetClient();
			if (GearClient.IsValid())
			{
				TArray<FScenoViewportFixture> GearFixtures;
				static const TCHAR* const GearCategories[] = { TEXT("Moving head"), TEXT("PAR"),
					TEXT("Strobe"), TEXT("Wash bar"), TEXT("Profile"), TEXT("Moving head") };
				static const TCHAR* const GearLabels[] = { TEXT("Lyre 1"), TEXT("PAR 2"),
					TEXT("Strobe 3"), TEXT("Barre 4"), TEXT("Decoupe 5"), TEXT("Lyre 6") };
				for (int32 Index = 0; Index < UE_ARRAY_COUNT(GearCategories); ++Index)
				{
					FScenoViewportFixture Fixture;
					Fixture.Position = FVector(0.0, (Index - 2.5) * 130.0, 0.0);
					Fixture.Category = GearCategories[Index];
					Fixture.Label = GearLabels[Index];
					Fixture.Color = FLinearColor(0.55f, 0.60f, 0.68f);
					Fixture.SizeCm = 22.0f;
					Fixture.WidthCm = 42.0f;
					Fixture.DepthCm = 38.0f;
					Fixture.HeightCm = 62.0f;
					GearFixtures.Add(Fixture);
				}
				GearClient->SetFixtures(GearFixtures);
				GearClient->SetLabelsVisible(true);
				// Les marqueurs feraient double emploi avec les volumes : la capture montre le rendu 3D.
				GearClient->SetFixtureMarkersVisible(false);
				// Cadrage rapproche : la silhouette de chaque famille doit se lire sur la capture.
				FScenoViewportCamera GearCamera = GearClient->GetCamera();
				GearCamera.Target = FVector(0.0, 0.0, 40.0);
				GearCamera.Distance = 620.0;
				GearCamera.Pitch = -20.0;
				GearCamera.Yaw = 32.0;
				GearClient->SetCamera(GearCamera);
				UE_LOG(LogTemp, Display, TEXT("[ScenoProofGear] %d familles"), GearFixtures.Num());

				const double GearStart = FPlatformTime::Seconds();
				const FString GearShots = FPaths::ProjectSavedDir() / TEXT("Screenshots");
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
					[GearStart, GearShots](float) mutable
					{
						static bool bGearShot = false;
						const double Elapsed = FPlatformTime::Seconds() - GearStart;
						if (Elapsed > 6.0 && !bGearShot)
						{
							bGearShot = true;
							if (GScenoViewportWindow.IsValid())
							{
								SaveWidgetShot(GScenoViewportWindow->GetContent(),
									GearShots / TEXT("gear-3d.png"));
							}
							UE_LOG(LogTemp, Display, TEXT("[ScenoProofGear] capture apres %.1f s"), Elapsed);
							return false;
						}
						return Elapsed < 25.0;
					}), 0.5f);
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

	// --- Preuve du menu de placement (T13) ---------------------------------
	// `-ScenoProofMenu` ouvre une base de demonstration, branche le viewport dessus, puis rejoue
	// recherche, filtre, favori et clics en capturant l'image rendue a chaque etape. Les entrees
	// passent par les memes methodes que Slate (`OnKeyDown`, `OnMouseButtonDown`) : c'est le
	// chemin reel, pas une simulation a cote.

	TUniquePtr<FScenoDatabase> GProofMenuDb;

	FScenoViewportClient* ProofMenuClient()
	{
		if (!GScenoViewportWindow.IsValid())
		{
			return nullptr;
		}
		const TSharedRef<SScenoViewport> Viewport =
			StaticCastSharedRef<SScenoViewport>(GScenoViewportWindow->GetContent());
		return Viewport->GetClient().Get();
	}

	void SeedProofTypes(FScenoDatabase& Database)
	{
		FScenoFixtureRepo Repo(Database);
		struct FDemoType
		{
			const TCHAR* Id;
			const TCHAR* Manufacturer;
			const TCHAR* Name;
			const TCHAR* Category;
			int32 Footprint;
			double Width;
			double Height;
			double Depth;
			double Weight;
			double Power;
			const TCHAR* Connectors;
		};
		// Six modeles, deux fabricants, trois classes, des valeurs manquantes volontairement.
		const FDemoType Demo[] =
		{
			{TEXT("type.par.etc"), TEXT("ETC"), TEXT("ColorSource PAR"), TEXT("PAR"), 7, 20.0, 25.0, 20.0, 3.2, 120.0, TEXT("PowerCON / XLR5")},
			{TEXT("type.luciole"), TEXT("ETC"), TEXT("Luciole"), TEXT("Projecteur"), 3, 0.0, 0.0, 0.0, 2.0, 0.0, TEXT("XLR3")},
			{TEXT("type.mover"), TEXT("Clay Paky"), TEXT("Moving Head 300"), TEXT("Moving head"), 24, 39.0, 54.0, 34.0, 21.4, 480.0, TEXT("PowerCON TRUE1 / XLR5")},
			{TEXT("type.sharpy"), TEXT("Clay Paky"), TEXT("Sharpy"), TEXT("Moving head"), 16, 33.0, 47.0, 27.0, 18.0, 350.0, TEXT("PowerCON / XLR5")},
			{TEXT("type.strobe"), TEXT("Martin"), TEXT("Atomic 3000"), TEXT("Strobe"), 4, 34.0, 24.0, 22.0, 8.7, 1500.0, TEXT("PowerCON TRUE1")},
			{TEXT("type.fresnel"), TEXT("Robert Juliat"), TEXT("Fresnel 2 kW"), TEXT("Projecteur"), 0, 0.0, 0.0, 0.0, 0.0, 0.0, TEXT("")},
		};

		for (const FDemoType& Entry : Demo)
		{
			FScenoFixtureTypeRow Type;
			Type.Id = Entry.Id;
			Type.Manufacturer = Entry.Manufacturer;
			Type.Name = Entry.Name;
			Type.Category = Entry.Category;
			Type.Footprint = Entry.Footprint;
			Type.WidthCm = Entry.Width;
			Type.HeightCm = Entry.Height;
			Type.DepthCm = Entry.Depth;
			Type.WeightKg = Entry.Weight;
			Type.PowerWatts = Entry.Power;
			Type.Connectors = Entry.Connectors;
			if (!Repo.UpsertType(Type))
			{
				UE_LOG(LogTemp, Warning, TEXT("[ScenoProofMenu] type non ecrit : %s"), Entry.Id);
			}
		}
	}

	void LogPlacementMenu(FScenoViewportClient& Client, const TCHAR* When)
	{
		UE_LOG(LogTemp, Display,
			TEXT("[ScenoProofMenu] %s : ouvert=%d · requete='%s' · fabricant='%s' · classe='%s' ")
			TEXT("· visibles=%d/%d · choisi=%s · favoris=%d · lignes=%d · fixtures=%d"),
			When, Client.IsPlacementMenuOpen() ? 1 : 0, *Client.GetPlacementQuery(),
			*Client.GetPlacementManufacturer(), *Client.GetPlacementCategory(),
			Client.GetPlacementMatches().Num(), Client.GetFixtureTypes().Num(),
			*Client.GetPlacementTypeId(), Client.GetPlacementFavorites().Num(),
			Client.GetPlacementRowScreenPos().Num(), Client.GetFixtureCount());
	}

	void SetupProofMenu()
	{
		FScenoViewportClient* Client = ProofMenuClient();
		if (Client == nullptr)
		{
			UE_LOG(LogTemp, Error, TEXT("[ScenoProofMenu] pas de client de viewport"));
			return;
		}

		const FString DbPath = FPaths::ProjectSavedDir() / TEXT("ScenoData/ProofPlacement.db");
		IFileManager::Get().Delete(*DbPath, false, true, true);
		GProofMenuDb = MakeUnique<FScenoDatabase>();
		FString Error;
		if (!GProofMenuDb->Open(DbPath, Error))
		{
			UE_LOG(LogTemp, Error, TEXT("[ScenoProofMenu] base impossible : %s"), *Error);
			GProofMenuDb.Reset();
			return;
		}
		SeedProofTypes(*GProofMenuDb);

		Client->SetDatabase(GProofMenuDb.Get(), TEXT("proof"), nullptr);
		Client->GenerateDemoScene(120, 150.0);
		Client->LoadFixtureTypes();
		Client->TogglePlacementMenu();
		UE_LOG(LogTemp, Display, TEXT("[ScenoProofMenu] base prete : %d types, menu ouvert=%d"),
			Client->GetFixtureTypes().Num(), Client->IsPlacementMenuOpen() ? 1 : 0);
	}

	void ClickAt(FScenoViewportClient& Client, const FVector2D& Position)
	{
		Client.OnMouseButtonDown(0, Position);
		Client.OnMouseButtonUp(0);
	}

	void StartPlacementProofTicker()
	{
		const double Start = FPlatformTime::Seconds();
		const FString Shots = FPaths::ProjectSavedDir() / TEXT("Screenshots");
		double NextAction = 6.0;
		int32 Action = 0;

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Start, NextAction, Action, Shots](float) mutable
		{
				const double Elapsed = FPlatformTime::Seconds() - Start;
				if (Elapsed < 40.0 && Elapsed >= NextAction)
				{
					NextAction += 1.0;
					FScenoViewportClient* Client = ProofMenuClient();
					if (Client == nullptr)
					{
						return false;
					}
					// Une etape d'entree, puis une etape de capture : l'image montre l'etat rendu.
					switch (Action++)
					{
					case 0:
						SetupProofMenu();
						break;
					case 1:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-01-ouvert.png"));
						}
						LogPlacementMenu(*Client, TEXT("ouvert"));
						break;
					case 2:
						for (const TCHAR* Ch : { TEXT("m"), TEXT("o"), TEXT("v"), TEXT("i"), TEXT("n"), TEXT("g") })
						{
							Client->OnKeyDown(Ch);
						}
						break;
					case 3:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-02-recherche.png"));
						}
						LogPlacementMenu(*Client, TEXT("recherche moving"));
						break;
					case 4:
						for (int32 Index = 0; Index < 6; ++Index)
						{
							Client->OnKeyDown(TEXT("backspace"));
						}
						Client->OnKeyDown(TEXT("tab"));
						break;
					case 5:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-03-filtre.png"));
						}
						LogPlacementMenu(*Client, TEXT("Tab fabricant"));
						break;
					case 6:
					{
						const TArray<FVector2D>& Stars = Client->GetPlacementStarScreenPos();
						if (Stars.Num() > 0)
						{
							ClickAt(*Client, Stars[0] + FVector2D(4.0, 4.0));
						}
						break;
					}
					case 7:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-04-favori.png"));
						}
						LogPlacementMenu(*Client, TEXT("clic etoile"));
						break;
					case 8:
					{
						const TArray<FVector2D>& Chips = Client->GetPlacementFacetScreenPos();
						if (Chips.Num() > 1)
						{
							ClickAt(*Client, Chips[1] + FVector2D(40.0, 4.0));
						}
						break;
					}
					case 9:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-05-clic-classe.png"));
						}
						LogPlacementMenu(*Client, TEXT("clic classe"));
						break;
					case 10:
					{
						const TArray<FVector2D>& Rows = Client->GetPlacementRowScreenPos();
						if (Rows.Num() > 1)
						{
							ClickAt(*Client, Rows[1] + FVector2D(200.0, 4.0));
						}
						break;
					}
					case 11:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-06-choix.png"));
						}
						LogPlacementMenu(*Client, TEXT("clic ligne"));
						break;
					case 12:
						Client->OnKeyDown(TEXT("m"));
						ClickAt(*Client, FVector2D(420.0, 600.0));
						break;
					case 13:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-07-placement.png"));
						}
						LogPlacementMenu(*Client, TEXT("clic sol"));
						break;
					case 14:
						// Meme etat, une seconde plus tard : distingue une image transitoire d'un fantome.
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-08-stable.png"));
						}
						break;
					case 15:
						Client->OnKeyDown(TEXT("escape"));
						break;
					case 16:
						if (GScenoViewportWindow.IsValid())
						{
							SaveWidgetShot(GScenoViewportWindow->GetContent(), Shots / TEXT("menu-09-ferme.png"));
						}
						LogPlacementMenu(*Client, TEXT("echap"));
						break;
					default:
						return false;
					}
				}
				return Elapsed < 40.0;
			}), 0.25f);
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

	/** Preuve P1 : capture le viewport avec les etiquettes de cables affichees. */
	void StartLabelProofTicker()
	{
		const double Start = FPlatformTime::Seconds();
		const FString Shots = FPaths::ProjectSavedDir() / TEXT("Screenshots");

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Start, Shots](float) mutable
			{
				static bool bShot = false;
				const double Elapsed = FPlatformTime::Seconds() - Start;
				if (Elapsed > 6.0 && !bShot)
				{
					bShot = true;
					if (GScenoViewportWindow.IsValid())
					{
						SaveWidgetShot(GScenoViewportWindow->GetContent(),
							Shots / TEXT("labels-viewport.png"));
					}
					UE_LOG(LogTemp, Display, TEXT("[ScenoProofLabels] capture apres %.1f s"), Elapsed);
					return false;
				}
				return Elapsed < 20.0;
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
			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProofMenu")))
			{
				// Preuve du menu de placement (T13) : entrees reelles et captures a chaque etape.
				OpenScenoViewportWindow();
				StartPlacementProofTicker();
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProofLabels")))
			{
				// Preuve de l'etiquette de cable (P1) : scene courte, etiquettes visibles, capture.
				OpenScenoViewportWindow();
				StartLabelProofTicker();
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProofGear")))
			{
				// Preuve de la vue 3D : six familles de materiel, capture du viewport.
				OpenScenoViewportWindow();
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
