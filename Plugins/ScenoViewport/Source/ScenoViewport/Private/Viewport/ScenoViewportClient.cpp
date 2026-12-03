// Copyright Epic Games, Inc. All Rights Reserved.

#include "Viewport/ScenoViewportClient.h"

#include "CanvasItem.h"
#include "RenderUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Engine/Canvas.h"
#include "Repo/ScenoViewportCameraRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoTypeModes.h"
#include "Patch/ScenoPatchAllocator.h"
#include "Scene/ScenoCableCommands.h"
#include "Scene/ScenoCabling.h"
#include "Scene/ScenoPlacementMenu.h"
#include "Scene/ScenoPreview3D.h"
#include "Scene/ScenoRoomPersistence.h"
#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoViewport, Log, All);

namespace
{
	// Couleurs du plan : gris neutre pour la grille, axes du monde en rouge et vert.
	const FLinearColor GridColor(0.35f, 0.36f, 0.38f, 0.55f);
	const FLinearColor AxisXColor(0.85f, 0.25f, 0.25f, 0.90f);
	const FLinearColor AxisYColor(0.30f, 0.80f, 0.35f, 0.90f);
	constexpr uint8 GridAxisNone = 0;
	constexpr uint8 GridAxisX = 1;
	constexpr uint8 GridAxisY = 2;

	bool KeyIs(const FString& Key, const TCHAR* Name)
	{
		return Key == Name;
	}

	/** Raccourcis affiches sous le menu de placement : leur nombre entre dans la geometrie. */
	const TCHAR* const PlacementHintLines[] =
	{
		TEXT("Taper pour rechercher  ·  Retour arriere pour effacer"),
		TEXT("Fleches haut/bas pour choisir  ·  Entree pour valider le modele"),
		TEXT("Tab : fabricant suivant  ·  clic sur * : favori"),
		TEXT("Clic sur le sol pour placer  ·  Echap pour fermer")
	};
	constexpr int32 PlacementHintCount = UE_ARRAY_COUNT(PlacementHintLines);

	/**
	 * Lignes de fiche technique communes au menu de placement et a l'inspecteur (T3).
	 *
	 * Le texte vient de `ScenoPlacementMenu::DescribeType` (T13) : une seule source pour les
	 * deux affichages, donc pas de divergence entre le menu et l'inspecteur.
	 */
	TArray<FString> MakeTypeDetailLines(const FScenoFixtureTypeRow& Type)
	{
		TArray<FString> Lines;
		ScenoPlacementMenu::DescribeType(Type, Lines);
		return Lines;
	}

	double DistanceToSegment2D(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D Segment = B - A;
		const double LengthSquared = Segment.SizeSquared();
		if (LengthSquared <= 1e-9)
		{
			return FVector2D::Distance(Point, A);
		}
		const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, Segment) / LengthSquared, 0.0, 1.0);
		return FVector2D::Distance(Point, A + Segment * T);
	}

	FLinearColor CableColor(const FString& Connector)
	{
		switch (ScenoCabling::ConnectorKind(Connector))
		{
		case EScenoConnectorKind::Dmx:
			return FLinearColor(0.25f, 0.75f, 1.0f, 0.95f);
		case EScenoConnectorKind::Power:
			return FLinearColor(1.0f, 0.45f, 0.20f, 0.95f);
		case EScenoConnectorKind::Network:
			return FLinearColor(0.35f, 0.95f, 0.55f, 0.95f);
		default:
			return FLinearColor(0.75f, 0.75f, 0.80f, 0.90f);
		}
	}

	/** Valeurs completes d'une ligne fixture, pour qu'un undo/redo puisse la recreer. */
	TMap<FName, FString> MakeFixtureCreatedValues(const FScenoFixture& Fixture)
	{
		TMap<FName, FString> Values;
		Values.Add(TEXT("project_id"), Fixture.ProjectId);
		Values.Add(TEXT("layer_id"), Fixture.LayerId);
		Values.Add(TEXT("type_id"), Fixture.TypeId);
		Values.Add(TEXT("dmx_mode"), Fixture.DmxMode);
		Values.Add(TEXT("universe"), FString::FromInt(Fixture.Universe));
		Values.Add(TEXT("address"), FString::FromInt(Fixture.Address));
		Values.Add(TEXT("pos_x"), FString::SanitizeFloat(Fixture.Location.X));
		Values.Add(TEXT("pos_y"), FString::SanitizeFloat(Fixture.Location.Y));
		Values.Add(TEXT("pos_z"), FString::SanitizeFloat(Fixture.Location.Z));
		Values.Add(TEXT("rot_pitch"), FString::SanitizeFloat(Fixture.Rotation.Pitch));
		Values.Add(TEXT("rot_yaw"), FString::SanitizeFloat(Fixture.Rotation.Yaw));
		Values.Add(TEXT("rot_roll"), FString::SanitizeFloat(Fixture.Rotation.Roll));
		Values.Add(TEXT("circuit_id"), Fixture.CircuitId);
		Values.Add(TEXT("meta_json"), Fixture.MetaJson);
		return Values;
	}
}

// ---------------------------------------------------------------------------
// E20 : parsing couleur/taille depuis MetaJson (methodes statiques).
// ---------------------------------------------------------------------------
FLinearColor FScenoViewportClient::ColorFromString(const FString& Name)
{
	const FString Lower = Name.ToLower().TrimStartAndEnd();
	if (Lower.IsEmpty())
	{
		return FLinearColor::White;
	}
	// Code hex (#RRGGBB ou #RRGGBBAA).
	if (Lower.StartsWith(TEXT("#")))
	{
		const FColor Parsed = FColor::FromHex(Lower);
		if (Lower.Len() == 7 || Lower.Len() == 9)
		{
			return FLinearColor(Parsed);
		}
	}
	// Noms courants.
	if (Lower == TEXT("white"))  return FLinearColor::White;
	if (Lower == TEXT("red"))    return FLinearColor::Red;
	if (Lower == TEXT("green"))  return FLinearColor::Green;
	if (Lower == TEXT("blue"))   return FLinearColor::Blue;
	if (Lower == TEXT("yellow")) return FLinearColor::Yellow;
	if (Lower == TEXT("black"))  return FLinearColor::Black;
	if (Lower == TEXT("gray") || Lower == TEXT("grey")) return FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);
	if (Lower == TEXT("orange")) return FLinearColor(1.0f, 0.5f, 0.0f, 1.0f);
	if (Lower == TEXT("cyan"))   return FLinearColor(0.0f, 1.0f, 1.0f, 1.0f);
	if (Lower == TEXT("magenta")) return FLinearColor(1.0f, 0.0f, 1.0f, 1.0f);
	if (Lower == TEXT("purple")) return FLinearColor(0.5f, 0.0f, 0.5f, 1.0f);
	// Couleur deterministe a partir du nom (hash) pour les types inconnus.
	const uint32 Hash = GetTypeHash(Lower);
	const float Hue = (float)(Hash % 360) / 360.0f;
	return FLinearColor::MakeFromHSV8((uint8)(Hue * 255.0f), 200, 230);
}

void FScenoViewportClient::ParseMetaJson(const FString& MetaJson, FLinearColor& OutColor, float& OutSizeCm)
{
	OutColor = FLinearColor::White;
	OutSizeCm = 15.0f;

	if (MetaJson.IsEmpty())
	{
		return;
	}

	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(MetaJson);
	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		return;
	}

	FString ColorStr;
	if (JsonObject->TryGetStringField(TEXT("color"), ColorStr))
	{
		OutColor = FScenoViewportClient::ColorFromString(ColorStr);
	}

	double SizeVal = 0.0;
	if (JsonObject->TryGetNumberField(TEXT("size"), SizeVal)
		|| JsonObject->TryGetNumberField(TEXT("sizeCm"), SizeVal)
		|| JsonObject->TryGetNumberField(TEXT("size_cm"), SizeVal))
	{
		if (SizeVal > 0.0)
		{
			OutSizeCm = (float)SizeVal;
		}
	}
}

FScenoViewportClient::FScenoViewportClient()
	: Camera(ScenoViewport::MakeDefault())
{
	// Vue 3/4 par defaut : a l'horizon exact, la grille du sol se reduit a une seule ligne et
	// on ne voit pas qu'elle est metrique.
	Camera.Pitch = -20.0;
	Camera.Yaw = 35.0;
}

FScenoViewportClient::~FScenoViewportClient()
{
	if (ChangeBus != nullptr && ChangeBusHandle.IsValid())
	{
		ChangeBus->Unsubscribe(FScenoChangeBus::AllChannel, ChangeBusHandle);
		ChangeBusHandle.Reset();
	}
}

void FScenoViewportClient::SetCamera(const FScenoViewportCamera& InCamera)
{
	Camera = InCamera;
	NormalizeCamera();
}

const FScenoGearMesh& FScenoViewportClient::GetGearMesh(EScenoGearKind Kind, float WidthCm,
	float DepthCm, float HeightCm, int32 Lod)
{
	// Dimensions quantifiees au centimetre : deux fixtures du meme type partagent le mesh.
	const int32 Width = FMath::Clamp(FMath::RoundToInt(WidthCm), 1, 60000);
	const int32 Depth = FMath::Clamp(FMath::RoundToInt(DepthCm), 1, 60000);
	const int32 Height = FMath::Clamp(FMath::RoundToInt(HeightCm), 1, 60000);
	const int32 Level = FMath::Clamp(Lod, 0, 3);
	const uint64 Key = static_cast<uint64>(static_cast<uint8>(Kind))
		| (static_cast<uint64>(Width) << 8)
		| (static_cast<uint64>(Depth) << 24)
		| (static_cast<uint64>(Height) << 40)
		| (static_cast<uint64>(Level) << 56);
	if (const FScenoGearMesh* Found = GearMeshCache.Find(Key))
	{
		return *Found;
	}

	FScenoGearOptions Options;
	Options.Segments = Level <= 0 ? 12 : (Level == 1 ? 8 : 6);
	Options.bDetail = Level <= 1;
	// Au-dela du dernier palier, la boite suffit : la fixture tient en quelques pixels.
	const EScenoGearKind Effective = Level >= 3 ? EScenoGearKind::Generic : Kind;
	FScenoGearMesh Mesh = ScenoGear::MakeMesh(Effective, Width, Depth, Height, Options);
	return GearMeshCache.Add(Key, MoveTemp(Mesh));
}

void FScenoViewportClient::SetFixtures(const TArray<FScenoViewportFixture>& InFixtures)
{
	Fixtures = InFixtures;
	ClearHistory();
}

void FScenoViewportClient::SetCables(const TArray<FScenoViewportCable>& InCables)
{
	Cables = InCables;
	ClearHistory();
}

bool FScenoViewportClient::FocusSelection()
{
	if (!Fixtures.IsValidIndex(SelectedFixtureIndex))
	{
		return false;
	}

	const FScenoViewportFixture& Fixture = Fixtures[SelectedFixtureIndex];
	const FScenoPreviewBox Box = ScenoPreview::MakeBox(Fixture.Position, Fixture.Rotation,
		Fixture.WidthCm, Fixture.DepthCm, Fixture.HeightCm, Fixture.SizeCm);
	Camera.Target = Box.Center;
	Camera.Distance = ScenoPreview::SuggestFocusDistance(Box);
	if (Camera.bOrtho)
	{
		Camera.OrthoWidth = ScenoViewport::OrthoWidthFor(Camera.Distance);
	}
	NormalizeCamera();
	LastActionMessage = Fixture.Label.IsEmpty()
		? FString(TEXT("Cadrage sur la fixture selectionnee."))
		: FString::Printf(TEXT("Cadrage sur %s."), *Fixture.Label);
	return true;
}

void FScenoViewportClient::GenerateDemoScene(int32 FixtureCount, double SpacingCm)
{
	Fixtures.Empty();
	Cables.Empty();
	ClearHistory();

	// Disposition en grille carree centree sur l'origine.
	const int32 Side = FMath::CeilToInt(FMath::Sqrt((float)FixtureCount));
	const double Half = (Side - 1) * SpacingCm * 0.5;

	TArray<int32> Indices;
	Indices.Reserve(FixtureCount);
	for (int32 i = 0; i < FixtureCount; ++i)
	{
		const int32 X = i % Side;
		const int32 Y = i / Side;
		FScenoViewportFixture F;
		F.Position = FVector(X * SpacingCm - Half, Y * SpacingCm - Half, 0.0);
		// Couleur variee par ligne pour distinguer les rangs.
		const float Hue = (float)(X + Y) / (float)(Side * 2);
		F.Color = FLinearColor::MakeFromHSV8((uint8)(Hue * 255.0f), 200, 230);
		F.SizeCm = 15.0f;
		F.WidthCm = 30.0f;
		F.DepthCm = 30.0f;
		F.HeightCm = 40.0f;
		F.Label = FString::Printf(TEXT("F%d"), i + 1);
		// Categories en rotation : la scene de demonstration montre toutes les familles.
		static const TCHAR* const DemoCategories[] = { TEXT("Moving head"), TEXT("PAR"),
			TEXT("Strobe"), TEXT("Wash bar"), TEXT("Profile") };
		F.Category = DemoCategories[i % UE_ARRAY_COUNT(DemoCategories)];
		Fixtures.Add(F);
		Indices.Add(i);
	}

	// Cables : connecter chaque fixture a ses voisins (droite et bas) pour former un reseau.
	for (int32 i = 0; i < FixtureCount; ++i)
	{
		const int32 X = i % Side;
		const int32 Y = i / Side;
		// Cable vers le voisin de droite.
		if (X + 1 < Side && i + 1 < FixtureCount)
		{
			FScenoViewportCable C;
			C.Start = Fixtures[i].Position;
			C.End = Fixtures[i + 1].Position;
			C.Color = FLinearColor(0.6f, 0.6f, 0.6f, 0.7f);
			Cables.Add(C);
		}
		// Cable vers le voisin du bas.
		if (Y + 1 < Side && i + Side < FixtureCount)
		{
			FScenoViewportCable C;
			C.Start = Fixtures[i].Position;
			C.End = Fixtures[i + Side].Position;
			C.Color = FLinearColor(0.6f, 0.6f, 0.6f, 0.7f);
			Cables.Add(C);
		}
	}
}

void FScenoViewportClient::NormalizeCamera()
{
	ScenoViewport::Sanitize(Camera);
}

void FScenoViewportClient::SetCameraRepo(FScenoViewportCameraRepo* InRepo,
	const FString& InProjectId)
{
	CameraRepoRaw = InRepo;
	ProjectId = InProjectId;
}

void FScenoViewportClient::SetDatabase(FScenoDatabase* InDatabase, const FString& InProjectId,
	FScenoChangeBus* InBus)
{
	// Desabonnement de l'ancien bus.
	if (ChangeBus != nullptr && ChangeBusHandle.IsValid())
	{
		ChangeBus->Unsubscribe(FScenoChangeBus::AllChannel, ChangeBusHandle);
		ChangeBusHandle.Reset();
	}

	Database = InDatabase;
	ProjectId = InProjectId;

	// L'historique vient de ScenoData : le viewport ne maintient plus sa propre pile.
	UndoStack.Reset();
	OwnedBus.Reset();
	ActiveBus = InBus;
	if (Database != nullptr && Database->IsOpen())
	{
		if (ActiveBus == nullptr)
		{
			OwnedBus = MakeUnique<FScenoChangeBus>();
			ActiveBus = OwnedBus.Get();
		}
		UndoStack = MakeUnique<FScenoUndoStack>(*Database, *ActiveBus);
	}

	ChangeBus = ActiveBus;

	// Abonnement au nouveau bus pour le rafraichissement automatique.
	if (ChangeBus != nullptr)
	{
		ChangeBusHandle = ChangeBus->Subscribe(FScenoChangeBus::AllChannel,
			FScenoChangeDelegate::FDelegate::CreateRaw(this, &FScenoViewportClient::OnChangeSetReceived));
	}

	LoadFixtureTypes();
	LoadScene();
	LoadRoom();
}

void FScenoViewportClient::SetRoom(const FScenoRoom& InRoom)
{
	Room = InRoom;
	bHasRoom = true;
}

void FScenoViewportClient::ClearRoom()
{
	Room = FScenoRoom();
	bHasRoom = false;
	LastRoomObstacleCount = 0;
}

void FScenoViewportClient::LoadRoom()
{
	if (Database == nullptr || ProjectId.IsEmpty() || !Database->IsOpen())
	{
		ClearRoom();
		return;
	}

	FScenoRoom Loaded;
	FString Error;
	if (ScenoRoomPersistence::LoadActive(*Database, ProjectId, Loaded, Error))
	{
		SetRoom(Loaded);
	}
	else
	{
		ClearRoom();
	}
}

void FScenoViewportClient::LoadScene()
{
	if (Database == nullptr || ProjectId.IsEmpty() || !Database->IsOpen())
	{
		ClearScene();
		return;
	}

	FScenoFixtureRepo FixtureRepo(*Database);
	FScenoCableRepo CableRepo(*Database);

	TArray<FScenoFixture> DbFixtures;
	FixtureRepo.ListByProject(ProjectId, DbFixtures);

	TArray<FScenoCable> DbCables;
	CableRepo.ListByProject(ProjectId, DbCables);

	// Conversion des fixtures.
	TArray<FScenoViewportFixture> ViewportFixtures;
	TMap<FString, int32> FixtureIndexById;
	ViewportFixtures.Reserve(DbFixtures.Num());
	for (int32 i = 0; i < DbFixtures.Num(); ++i)
	{
		FScenoViewportFixture VF;
		VF.Id = DbFixtures[i].Id;
		VF.Position = DbFixtures[i].Location;
		VF.Rotation = DbFixtures[i].Rotation;
		VF.TypeId = DbFixtures[i].TypeId;
		VF.Universe = DbFixtures[i].Universe;
		VF.Address = DbFixtures[i].Address;
		VF.DmxMode = DbFixtures[i].DmxMode;
		FScenoFixtureTypeRow Type;
		if (FindFixtureType(DbFixtures[i].TypeId, Type))
		{
			VF.Footprint = ScenoTypeModes::ResolveFootprint(Type.ModesJson, DbFixtures[i].DmxMode,
				Type.Footprint);
			VF.WidthCm = static_cast<float>(Type.WidthCm);
			VF.DepthCm = static_cast<float>(Type.DepthCm);
			VF.HeightCm = static_cast<float>(Type.HeightCm);
			VF.Label = Type.Name.IsEmpty() ? Type.Id : Type.Name;
			VF.Category = Type.Category;
		}
		if (VF.Footprint <= 0)
		{
			VF.Footprint = 1;
		}

		// Couleur et taille depuis MetaJson, avec repli sur le TypeId pour la couleur.
		FLinearColor ParsedColor = FLinearColor::White;
		float ParsedSize = 15.0f;
		ParseMetaJson(DbFixtures[i].MetaJson, ParsedColor, ParsedSize);

		// Si MetaJson ne fournit pas de couleur, deriver une couleur stable du TypeId.
		if (DbFixtures[i].MetaJson.IsEmpty() || !DbFixtures[i].MetaJson.Contains(TEXT("color")))
		{
			if (!DbFixtures[i].TypeId.IsEmpty())
			{
				ParsedColor = ColorFromString(DbFixtures[i].TypeId);
			}
		}

		VF.Color = ParsedColor;
		VF.SizeCm = ParsedSize;
		if (VF.Label.IsEmpty())
		{
			VF.Label = DbFixtures[i].Id.Left(8);
		}
		ViewportFixtures.Add(VF);
		FixtureIndexById.Add(DbFixtures[i].Id, i);
	}

	// Conversion des cables (resolution des positions via les fixtures).
	TArray<FScenoViewportCable> ViewportCables;
	ViewportCables.Reserve(DbCables.Num());
	for (const FScenoCable& DbCable : DbCables)
	{
		const int32* FromIdx = FixtureIndexById.Find(DbCable.FromFixture);
		const int32* ToIdx = FixtureIndexById.Find(DbCable.ToFixture);
		if (FromIdx != nullptr && ToIdx != nullptr)
		{
			FScenoViewportCable VC;
			VC.Id = DbCable.Id;
			VC.FromFixture = DbCable.FromFixture;
			VC.ToFixture = DbCable.ToFixture;
			VC.Connector = DbCable.Connector;
			VC.LengthM = DbCable.LengthM;
			VC.Notes = DbCable.Notes;
			VC.Label = DbCable.Label;
			VC.Start = ViewportFixtures[*FromIdx].Position;
			VC.End = ViewportFixtures[*ToIdx].Position;
			VC.Color = CableColor(DbCable.Connector);
			ViewportCables.Add(VC);
		}
	}

	Fixtures = MoveTemp(ViewportFixtures);
	Cables = MoveTemp(ViewportCables);

	// La selection est portee par l'Id : la liste est rechargee triee par univers/adresse.
	SelectedFixtureIndex = -1;
	if (!SelectedFixtureId.IsEmpty())
	{
		for (int32 i = 0; i < Fixtures.Num(); ++i)
		{
			if (Fixtures[i].Id == SelectedFixtureId)
			{
				SelectedFixtureIndex = i;
				break;
			}
		}
		if (SelectedFixtureIndex < 0)
		{
			SelectedFixtureId.Empty();
		}
	}
	SelectedCableIndex = -1;
	if (!SelectedCableId.IsEmpty())
	{
		for (int32 i = 0; i < Cables.Num(); ++i)
		{
			if (Cables[i].Id == SelectedCableId)
			{
				SelectedCableIndex = i;
				break;
			}
		}
		if (SelectedCableIndex < 0)
		{
			SelectedCableId.Empty();
		}
	}
}

void FScenoViewportClient::ClearScene()
{
	Fixtures.Empty();
	Cables.Empty();
	FixtureTypes.Empty();
	bPlacementMenuOpen = false;
	PlacementTypeId.Empty();
	PlacementQuery.Empty();
	PlacementManufacturer.Empty();
	PlacementCategory.Empty();
	PlacementFilteredIndices.Reset();
	PlacementSelectedIndex = 0;
	SelectedFixtureIndex = -1;
	SelectedFixtureId.Empty();
	SelectedCableIndex = -1;
	SelectedCableId.Empty();
	bCableMode = false;
	PendingCableFromId.Empty();
	LastActionMessage.Empty();
	ClearHistory();
	ClearRoom();
}

// ---------------------------------------------------------------------------
// E21 : menu de placement, selection, duplication, rotation.
// ---------------------------------------------------------------------------

void FScenoViewportClient::LoadFixtureTypes()
{
	FixtureTypes.Empty();
	if (Database == nullptr || !Database->IsOpen())
	{
		return;
	}
	FScenoFixtureRepo Repo(*Database);
	Repo.ListTypes(FixtureTypes);

	// Tri par classe (fabricant puis nom) pour un menu lisible.
	FixtureTypes.Sort([](const FScenoFixtureTypeRow& A, const FScenoFixtureTypeRow& B)
	{
		const int32 Mfg = A.Manufacturer.Compare(B.Manufacturer, ESearchCase::IgnoreCase);
		if (Mfg != 0)
		{
			return Mfg < 0;
		}
		return A.Name.Compare(B.Name, ESearchCase::IgnoreCase) < 0;
	});

	// La bibliotheque a change (import, suppression) : le menu ouvert suit.
	if (bPlacementMenuOpen)
	{
		RefreshPlacementFilter();
	}
}

bool FScenoViewportClient::FindFixtureType(const FString& TypeId, FScenoFixtureTypeRow& OutType) const
{
	for (const FScenoFixtureTypeRow& Type : FixtureTypes)
	{
		if (Type.Id == TypeId)
		{
			OutType = Type;
			return true;
		}
	}
	return false;
}

bool FScenoViewportClient::GetSelectedFixtureType(FScenoFixtureTypeRow& OutType) const
{
	if (!Fixtures.IsValidIndex(SelectedFixtureIndex))
	{
		return false;
	}
	return FindFixtureType(Fixtures[SelectedFixtureIndex].TypeId, OutType);
}

// ---------------------------------------------------------------------------
// T1 : historique d'edition.
// ---------------------------------------------------------------------------

bool FScenoViewportClient::IsSceneEditable() const
{
	return Database != nullptr && !ProjectId.IsEmpty() && Database->IsOpen();
}

void FScenoViewportClient::ClearHistory()
{
	if (UndoStack.IsValid())
	{
		UndoStack->Clear();
	}
}

bool FScenoViewportClient::CanUndo() const
{
	return UndoStack.IsValid() && UndoStack->CanUndo();
}

bool FScenoViewportClient::CanRedo() const
{
	return UndoStack.IsValid() && UndoStack->CanRedo();
}

int32 FScenoViewportClient::GetUndoCount() const
{
	return UndoStack.IsValid() ? UndoStack->NumUndo() : 0;
}

int32 FScenoViewportClient::GetRedoCount() const
{
	return UndoStack.IsValid() ? UndoStack->NumRedo() : 0;
}

bool FScenoViewportClient::Undo()
{
	if (!IsSceneEditable() || !UndoStack.IsValid())
	{
		return false;
	}

	FString Error;
	bPublishingLocalChange = true;
	const bool bUndone = UndoStack->Undo(Error);
	bPublishingLocalChange = false;
	if (!bUndone)
	{
		return false;
	}
	LoadScene();
	return true;
}

bool FScenoViewportClient::Redo()
{
	if (!IsSceneEditable() || !UndoStack.IsValid())
	{
		return false;
	}

	FString Error;
	bPublishingLocalChange = true;
	const bool bRedone = UndoStack->Redo(Error);
	bPublishingLocalChange = false;
	if (!bRedone)
	{
		return false;
	}
	LoadScene();
	return true;
}

bool FScenoViewportClient::PublishLocalChangeSet(const FScenoChangeSet& ChangeSet)
{
	if (ActiveBus == nullptr)
	{
		return false;
	}

	// Le bus est synchrone : le drapeau evite que notre propre publication efface la pile.
	bPublishingLocalChange = true;
	const bool bPublished = ActiveBus->Publish(ChangeSet);
	bPublishingLocalChange = false;
	return bPublished;
}

bool FScenoViewportClient::RecordCreatedFixture(const FScenoFixture& Fixture)
{
	if (!UndoStack.IsValid() || Fixture.Id.IsEmpty())
	{
		return false;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(EScenoChangeOrigin::Viewport3D,
		EScenoEntityKind::Fixture, Fixture.Revision);
	ChangeSet.AddCreatedEntity(Fixture.Id, TArray<FScenoFieldChange>(),
		MakeFixtureCreatedValues(Fixture));
	UndoStack->Record(ChangeSet);
	PublishLocalChangeSet(ChangeSet);
	return true;
}

bool FScenoViewportClient::RecordDeletedFixture(const FScenoFixture& Fixture)
{
	if (!UndoStack.IsValid() || Fixture.Id.IsEmpty())
	{
		return false;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(EScenoChangeOrigin::Viewport3D,
		EScenoEntityKind::Fixture, Fixture.Revision);
	ChangeSet.AddRemovedEntity(Fixture.Id, MakeFixtureCreatedValues(Fixture));
	UndoStack->Record(ChangeSet);
	PublishLocalChangeSet(ChangeSet);
	return true;
}

void FScenoViewportClient::SelectFixtureById(const FString& Id)
{
	if (Id.IsEmpty())
	{
		SelectFixture(-1);
		return;
	}
	for (int32 i = 0; i < Fixtures.Num(); ++i)
	{
		if (Fixtures[i].Id == Id)
		{
			SelectFixture(i);
			return;
		}
	}
	SelectFixture(-1);
}

void FScenoViewportClient::SetGridVisible(bool bVisible)
{
	bGridVisible = bVisible;
}

void FScenoViewportClient::SetSnapEnabled(bool bEnabled)
{
	bSnapEnabled = bEnabled;
	if (!bSnapEnabled)
	{
		ClearSnapGuides();
	}
}

void FScenoViewportClient::SetSnapToGrid(bool bEnabled)
{
	bSnapToGrid = bEnabled;
}

void FScenoViewportClient::SetSnapToFixtures(bool bEnabled)
{
	bSnapToFixtures = bEnabled;
}

void FScenoViewportClient::SetSnapToleranceCm(float InTolerance)
{
	SnapToleranceCm = FMath::Max(0.0f, InTolerance);
}

void FScenoViewportClient::SetGridSnapStepCm(float InStepCm)
{
	GridSnapStepCm = FMath::Max(0.0f, InStepCm);
}

float FScenoViewportClient::GetEffectiveGridStepCm() const
{
	if (GridSnapStepCm > 0.0f)
	{
		return GridSnapStepCm;
	}
	if (LastGridStepCm > 0.0)
	{
		return static_cast<float>(LastGridStepCm);
	}
	return static_cast<float>(ScenoViewport::GridStepCm(Camera.Distance));
}

FScenoSnapResult FScenoViewportClient::SnapPosition(const FVector& InPosition,
	int32 IgnoreFixtureIndex) const
{
	FScenoSnapResult Result;
	Result.Position = InPosition;
	if (!bSnapEnabled)
	{
		return Result;
	}

	// 1. Grille : arrondi au pas effectif, dans le plan du sol.
	const double Step = GetEffectiveGridStepCm();
	if (bSnapToGrid && Step > 0.0)
	{
		const double SnappedX = FMath::RoundToDouble(InPosition.X / Step) * Step;
		const double SnappedY = FMath::RoundToDouble(InPosition.Y / Step) * Step;
		Result.Position.X = SnappedX;
		Result.Position.Y = SnappedY;
		Result.bGridSnapped = !FMath::IsNearlyEqual(SnappedX, InPosition.X, 1e-6)
			|| !FMath::IsNearlyEqual(SnappedY, InPosition.Y, 1e-6);
	}

	// 2. Fixtures : aligne chaque axe sur la fixture la plus proche dans la tolerance.
	if (bSnapToFixtures && SnapToleranceCm > 0.0f)
	{
		double BestXDist = SnapToleranceCm;
		double BestYDist = SnapToleranceCm;
		int32 BestX = -1;
		int32 BestY = -1;
		for (int32 Index = 0; Index < Fixtures.Num(); ++Index)
		{
			if (Index == IgnoreFixtureIndex)
			{
				continue;
			}
			const double Dx = FMath::Abs(Result.Position.X - Fixtures[Index].Position.X);
			if (Dx < BestXDist)
			{
				BestXDist = Dx;
				BestX = Index;
			}
			const double Dy = FMath::Abs(Result.Position.Y - Fixtures[Index].Position.Y);
			if (Dy < BestYDist)
			{
				BestYDist = Dy;
				BestY = Index;
			}
		}

		const double HalfLength = FMath::Max(500.0, Camera.Distance * 0.75);
		if (BestX >= 0)
		{
			Result.Position.X = Fixtures[BestX].Position.X;
			Result.bFixtureSnapped = true;
			FScenoSnapGuide Guide;
			Guide.Start = FVector(Result.Position.X, Result.Position.Y - HalfLength, 0.0);
			Guide.End = FVector(Result.Position.X, Result.Position.Y + HalfLength, 0.0);
			Result.Guides.Add(Guide);
		}
		if (BestY >= 0)
		{
			Result.Position.Y = Fixtures[BestY].Position.Y;
			Result.bFixtureSnapped = true;
			FScenoSnapGuide Guide;
			Guide.Start = FVector(Result.Position.X - HalfLength, Result.Position.Y, 0.0);
			Guide.End = FVector(Result.Position.X + HalfLength, Result.Position.Y, 0.0);
			Result.Guides.Add(Guide);
		}
	}

	return Result;
}

void FScenoViewportClient::ClearSnapGuides()
{
	SnapGuides.Reset();
}

void FScenoViewportClient::TogglePlacementMenu()
{
	bPlacementMenuOpen = !bPlacementMenuOpen;
	if (bPlacementMenuOpen)
	{
		LoadFixtureTypes();
		LoadPlacementFavorites();
		RefreshPlacementFilter();
	}
}

FScenoPlacementFilter FScenoViewportClient::GetPlacementFilter() const
{
	FScenoPlacementFilter Filter;
	Filter.Query = PlacementQuery;
	Filter.Manufacturer = PlacementManufacturer;
	Filter.Category = PlacementCategory;
	Filter.Favorites = PlacementFavorites;
	return Filter;
}

void FScenoViewportClient::RefreshPlacementFilter()
{
	ScenoPlacementMenu::CollectMatches(FixtureTypes, GetPlacementFilter(),
		PlacementFilteredIndices);

	// La selection suit le type choisi s'il est encore visible, sinon le premier resultat.
	int32 Selected = INDEX_NONE;
	for (int32 Index = 0; Index < PlacementFilteredIndices.Num(); ++Index)
	{
		const int32 TypeIndex = PlacementFilteredIndices[Index];
		if (FixtureTypes.IsValidIndex(TypeIndex) && FixtureTypes[TypeIndex].Id == PlacementTypeId)
		{
			Selected = Index;
			break;
		}
	}

	if (Selected == INDEX_NONE)
	{
		Selected = PlacementFilteredIndices.Num() > 0 ? 0 : INDEX_NONE;
		PlacementTypeId = Selected != INDEX_NONE
			? FixtureTypes[PlacementFilteredIndices[Selected]].Id : FString();
	}
	PlacementSelectedIndex = Selected;

	// Geometrie : le dessin et les clics la lisent, donc une ligne cliquable est bien celle
	// qui est affichee. La fiche n'a de lignes que si un type est selectionne.
	int32 DetailCount = 0;
	FScenoFixtureTypeRow SelectedType;
	if (!PlacementTypeId.IsEmpty() && FindFixtureType(PlacementTypeId, SelectedType))
	{
		TArray<FString> DetailLines;
		ScenoPlacementMenu::DescribeType(SelectedType, DetailLines);
		DetailCount = DetailLines.Num();
	}
	PlacementLayout = ScenoPlacementMenu::BuildLayout(PlacementFilteredIndices.Num(), DetailCount,
		PlacementHintCount);
	MenuItemScreenPos = PlacementLayout.RowPositions;
	PlacementFacetScreenPos = PlacementLayout.FacetPositions;
	PlacementStarScreenPos = PlacementLayout.StarPositions;
}

void FScenoViewportClient::MovePlacementSelection(int32 Delta)
{
	if (PlacementFilteredIndices.Num() == 0)
	{
		return;
	}
	const int32 Count = PlacementFilteredIndices.Num();
	PlacementSelectedIndex = ((PlacementSelectedIndex + Delta) % Count + Count) % Count;
	PlacementTypeId = FixtureTypes[PlacementFilteredIndices[PlacementSelectedIndex]].Id;
}

bool FScenoViewportClient::TogglePlacementFavorite()
{
	if (PlacementTypeId.IsEmpty())
	{
		return false;
	}
	const bool bFavorite = ScenoPlacementMenu::ToggleFavorite(PlacementFavorites, PlacementTypeId);
	SavePlacementFavorites();
	// L'ordre change : les favoris passent en tete, la selection est recadree sur le meme type.
	RefreshPlacementFilter();
	LastActionMessage = bFavorite ? TEXT("Modele ajoute aux favoris.") : TEXT("Modele retire des favoris.");
	return bFavorite;
}

void FScenoViewportClient::CyclePlacementManufacturer()
{
	TArray<FString> Values;
	ScenoPlacementMenu::CollectManufacturers(FixtureTypes, Values);
	PlacementManufacturer = ScenoPlacementMenu::CycleFacet(Values, PlacementManufacturer);
	RefreshPlacementFilter();
}

void FScenoViewportClient::CyclePlacementCategory()
{
	TArray<FString> Values;
	ScenoPlacementMenu::CollectCategories(FixtureTypes, Values);
	PlacementCategory = ScenoPlacementMenu::CycleFacet(Values, PlacementCategory);
	RefreshPlacementFilter();
}

void FScenoViewportClient::LoadPlacementFavorites()
{
	FString Error;
	if (!ScenoPlacementMenu::LoadFavorites(ScenoPlacementMenu::GetFavoritesPath(),
		PlacementFavorites, Error))
	{
		PlacementFavorites.Reset();
		LastActionMessage = FString::Printf(TEXT("Favoris ignores : %s"), *Error);
	}
}

void FScenoViewportClient::SavePlacementFavorites()
{
	FString Error;
	if (!ScenoPlacementMenu::SaveFavorites(ScenoPlacementMenu::GetFavoritesPath(),
		PlacementFavorites, Error))
	{
		LastActionMessage = FString::Printf(TEXT("Favoris non enregistres : %s"), *Error);
	}
}

bool FScenoViewportClient::PlaceFixture(const FVector& Position)
{
	if (!IsSceneEditable() || !UndoStack.IsValid() || PlacementTypeId.IsEmpty())
	{
		return false;
	}

	FScenoFixture Fixture;
	Fixture.Id = FGuid::NewGuid().ToString();
	Fixture.ProjectId = ProjectId;
	Fixture.TypeId = PlacementTypeId;
	const FScenoSnapResult Snap = SnapPosition(Position, -1);
	SnapGuides = Snap.Guides;
	if (!IsInsideActiveRoom(Snap.Position))
	{
		LastActionMessage = TEXT("Placement refuse : hors des limites de la salle.");
		return false;
	}
	Fixture.Location = Snap.Position;
	Fixture.Rotation = FRotator::ZeroRotator;
	Fixture.Universe = 1;
	Fixture.Address = 1;

	FScenoFixtureRepo Repo(*Database);
	if (!Repo.Insert(Fixture))
	{
		return false;
	}

	RecordCreatedFixture(Fixture);
	LoadScene();
	return true;
}

bool FScenoViewportClient::IsInsideActiveRoom(const FVector& Point) const
{
	return !bHasRoom || Room.ContainsXY(Point);
}

void FScenoViewportClient::SelectFixture(int32 Index)
{
	if (Index >= 0 && Index < Fixtures.Num())
	{
		SelectedFixtureIndex = Index;
		SelectedFixtureId = Fixtures[Index].Id;
		SelectedCableIndex = -1;
		SelectedCableId.Empty();
	}
	else
	{
		SelectedFixtureIndex = -1;
		SelectedFixtureId.Empty();
	}
}

void FScenoViewportClient::SelectCable(int32 Index)
{
	if (Index >= 0 && Index < Cables.Num())
	{
		SelectedCableIndex = Index;
		SelectedCableId = Cables[Index].Id;
		SelectedFixtureIndex = -1;
		SelectedFixtureId.Empty();
	}
	else
	{
		SelectedCableIndex = -1;
		SelectedCableId.Empty();
	}
}

void FScenoViewportClient::SelectCableById(const FString& Id)
{
	if (Id.IsEmpty())
	{
		SelectCable(-1);
		return;
	}
	for (int32 Index = 0; Index < Cables.Num(); ++Index)
	{
		if (Cables[Index].Id == Id)
		{
			SelectCable(Index);
			return;
		}
	}
	SelectCable(-1);
}

bool FScenoViewportClient::BeginCableFromSelected()
{
	if (!Fixtures.IsValidIndex(SelectedFixtureIndex))
	{
		return false;
	}
	SelectCable(-1);
	PendingCableFromId = Fixtures[SelectedFixtureIndex].Id;
	bCableMode = true;
	return true;
}

void FScenoViewportClient::CancelCable()
{
	bCableMode = false;
	PendingCableFromId.Empty();
}

bool FScenoViewportClient::CreateCableBetween(int32 FromIndex, int32 ToIndex,
	const FString& Connector, FString& OutError)
{
	OutError.Reset();
	if (!IsSceneEditable() || !UndoStack.IsValid() || ActiveBus == nullptr)
	{
		OutError = TEXT("viewport non branche sur un projet editable");
		return false;
	}
	if (!Fixtures.IsValidIndex(FromIndex) || !Fixtures.IsValidIndex(ToIndex))
	{
		OutError = TEXT("fixture d'extremite introuvable");
		return false;
	}
	if (FromIndex == ToIndex)
	{
		OutError = TEXT("un cable ne relie pas une fixture a elle-meme");
		return false;
	}
	if (Connector.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("connecteur vide");
		return false;
	}

	FScenoCable Cable;
	Cable.ProjectId = ProjectId;
	Cable.FromFixture = Fixtures[FromIndex].Id;
	Cable.ToFixture = Fixtures[ToIndex].Id;
	Cable.Connector = Connector;

	FScenoCableCommands Commands(*Database, *ActiveBus);
	Commands.SetUndoStack(UndoStack.Get());

	// La publication du cable est locale : elle ne doit pas vider la pile d'undo.
	bPublishingLocalChange = true;
	const EScenoCommandStatus Status = Commands.CreateCable(Cable,
		EScenoChangeOrigin::Viewport3D, OutError);
	bPublishingLocalChange = false;

	if (Status != EScenoCommandStatus::Applied)
	{
		return false;
	}

	SelectedCableId = Cable.Id;
	bCableMode = false;
	PendingCableFromId.Empty();
	LoadScene();
	return true;
}

bool FScenoViewportClient::DeleteSelectedCable()
{
	if (!IsSceneEditable() || !UndoStack.IsValid() || ActiveBus == nullptr || SelectedCableId.IsEmpty())
	{
		return false;
	}

	FScenoCableCommands Commands(*Database, *ActiveBus);
	Commands.SetUndoStack(UndoStack.Get());
	FString Error;
	bPublishingLocalChange = true;
	const EScenoCommandStatus Status = Commands.DeleteCable(SelectedCableId,
		EScenoChangeOrigin::Viewport3D, Error);
	bPublishingLocalChange = false;
	if (Status != EScenoCommandStatus::Applied)
	{
		return false;
	}

	SelectedCableId.Empty();
	SelectedCableIndex = -1;
	LoadScene();
	return true;
}

TArray<FString> FScenoViewportClient::GetDmxConflicts() const
{
	TArray<FScenoPatchSlot> Slots;
	Slots.Reserve(Fixtures.Num());
	for (const FScenoViewportFixture& Fixture : Fixtures)
	{
		FScenoPatchSlot Slot;
		Slot.FixtureId = Fixture.Id;
		Slot.Universe = Fixture.Universe;
		Slot.Address = Fixture.Address;
		Slot.Footprint = Fixture.Footprint > 0 ? Fixture.Footprint : 1;
		Slots.Add(Slot);
	}
	return FScenoPatchAllocator::Conflicts(Slots);
}

bool FScenoViewportClient::AutoPatchDmx(FString& OutError, int32 FirstUniverse, int32 LastUniverse)
{
	OutError.Reset();
	if (!IsSceneEditable() || !UndoStack.IsValid() || ActiveBus == nullptr)
	{
		OutError = TEXT("viewport non branche sur un projet editable");
		return false;
	}

	FScenoFixtureCommands Commands(*Database, *ActiveBus);
	Commands.SetUndoStack(UndoStack.Get());
	bPublishingLocalChange = true;
	const EScenoCommandStatus Status = Commands.AutoPatch(ProjectId, FirstUniverse, LastUniverse,
		EScenoChangeOrigin::Patch, OutError);
	bPublishingLocalChange = false;
	if (Status != EScenoCommandStatus::Applied)
	{
		return false;
	}
	LoadScene();
	return true;
}

bool FScenoViewportClient::SetSelectedDmx(int32 Universe, int32 Address, FString& OutError)
{
	OutError.Reset();
	if (!Fixtures.IsValidIndex(SelectedFixtureIndex) || !IsSceneEditable()
		|| !UndoStack.IsValid() || ActiveBus == nullptr)
	{
		OutError = TEXT("aucune fixture selectionnee dans un projet editable");
		return false;
	}

	FScenoFixtureCommands Commands(*Database, *ActiveBus);
	Commands.SetUndoStack(UndoStack.Get());
	bPublishingLocalChange = true;
	const EScenoCommandStatus Status = Commands.SetAddress(Fixtures[SelectedFixtureIndex].Id,
		Universe, Address, EScenoChangeOrigin::Patch, OutError);
	bPublishingLocalChange = false;
	if (Status != EScenoCommandStatus::Applied)
	{
		return false;
	}
	LoadScene();
	return true;
}

bool FScenoViewportClient::DuplicateSelected()
{
	if (SelectedFixtureIndex < 0 || SelectedFixtureIndex >= Fixtures.Num())
	{
		return false;
	}
	if (!IsSceneEditable() || !UndoStack.IsValid())
	{
		return false;
	}

	const FScenoViewportFixture& Src = Fixtures[SelectedFixtureIndex];

	FScenoFixture Fixture;
	FScenoFixtureRepo Repo(*Database);
	if (!Repo.GetById(Src.Id, Fixture))
	{
		return false;
	}

	Fixture.Id = FGuid::NewGuid().ToString();
	Fixture.Location += FVector(50.0, 50.0, 0.0); // decalage pour visibilite
	if (!IsInsideActiveRoom(Fixture.Location))
	{
		LastActionMessage = TEXT("Duplication refusee : hors des limites de la salle.");
		return false;
	}

	if (!Repo.Insert(Fixture))
	{
		return false;
	}

	const FString NewFixtureId = Fixture.Id;
	RecordCreatedFixture(Fixture);
	LoadScene();
	SelectFixtureById(NewFixtureId);
	return true;
}

bool FScenoViewportClient::RotateSelected(float DeltaDegres)
{
	if (SelectedFixtureIndex < 0 || SelectedFixtureIndex >= Fixtures.Num())
	{
		return false;
	}
	if (!IsSceneEditable() || !UndoStack.IsValid())
	{
		return false;
	}

	const FScenoViewportFixture& Src = Fixtures[SelectedFixtureIndex];
	const FString FixtureId = Src.Id;

	FScenoFixture Fixture;
	FScenoFixtureRepo Repo(*Database);
	if (!Repo.GetById(Src.Id, Fixture))
	{
		return false;
	}

	const FRotator OldRotation = Fixture.Rotation;
	Fixture.Rotation.Yaw += DeltaDegres;
	const FRotator NewRotation = Fixture.Rotation;

	int32 NewRev = 0;
	EScenoWriteResult Result = Repo.UpdateOptimistic(Fixture, NewRev);
	if (Result != EScenoWriteResult::Ok)
	{
		// Fallback : Update simple
		if (!Repo.Update(Fixture))
		{
			return false;
		}
		NewRev = Fixture.Revision + 1;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(EScenoChangeOrigin::Viewport3D,
		EScenoEntityKind::Fixture, NewRev);
	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("rot_yaw"),
		FString::SanitizeFloat(OldRotation.Yaw), FString::SanitizeFloat(NewRotation.Yaw)));
	ChangeSet.AddEntity(FixtureId, MoveTemp(Changes));
	UndoStack->Record(ChangeSet);
	PublishLocalChangeSet(ChangeSet);

	LoadScene();
	SelectFixtureById(FixtureId);
	return true;
}

bool FScenoViewportClient::MoveSelected(const FVector& Delta)
{
	if (SelectedFixtureIndex < 0 || SelectedFixtureIndex >= Fixtures.Num() || !IsSceneEditable()
		|| !UndoStack.IsValid())
	{
		return false;
	}

	const FScenoViewportFixture& Src = Fixtures[SelectedFixtureIndex];
	const FString FixtureId = Src.Id;
	const FVector OldLocation = Src.Position;
	const FScenoSnapResult Snap = SnapPosition(OldLocation + Delta, SelectedFixtureIndex);
	SnapGuides = Snap.Guides;
	const FVector NewLocation = Snap.Position;
	if (!IsInsideActiveRoom(NewLocation))
	{
		LastActionMessage = TEXT("Deplacement refuse : hors des limites de la salle.");
		return false;
	}
	if (NewLocation.Equals(OldLocation, 0.001))
	{
		return true;
	}

	FScenoFixture Fixture;
	FScenoFixtureRepo Repo(*Database);
	if (!Repo.GetById(FixtureId, Fixture))
	{
		return false;
	}
	Fixture.Location = NewLocation;
	if (!Repo.Update(Fixture))
	{
		return false;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(EScenoChangeOrigin::Viewport3D,
		EScenoEntityKind::Fixture, Fixture.Revision + 1);
	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("pos_x"),
		FString::SanitizeFloat(OldLocation.X), FString::SanitizeFloat(NewLocation.X)));
	Changes.Add(FScenoFieldChange(TEXT("pos_y"),
		FString::SanitizeFloat(OldLocation.Y), FString::SanitizeFloat(NewLocation.Y)));
	Changes.Add(FScenoFieldChange(TEXT("pos_z"),
		FString::SanitizeFloat(OldLocation.Z), FString::SanitizeFloat(NewLocation.Z)));
	ChangeSet.AddEntity(FixtureId, MoveTemp(Changes));
	UndoStack->Record(ChangeSet);
	PublishLocalChangeSet(ChangeSet);

	LoadScene();
	SelectFixtureById(FixtureId);
	return true;
}

bool FScenoViewportClient::MoveSelectedByKey(const FString& KeyName, float StepCm)
{
	if (StepCm <= 0.0f)
	{
		return false;
	}

	// Deplacement dans le plan du sol, relatif a la camera : W avance, D va a droite.
	FVector Forward = ScenoViewport::CameraDirection(Camera);
	Forward.Z = 0.0;
	if (!Forward.Normalize())
	{
		return false;
	}
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();

	const FString Key = KeyName.ToLower();
	FVector Delta = FVector::ZeroVector;
	if (KeyIs(Key, TEXT("w")) || KeyIs(Key, TEXT("z")))
	{
		Delta = Forward * StepCm;
	}
	else if (KeyIs(Key, TEXT("s")))
	{
		Delta = -Forward * StepCm;
	}
	else if (KeyIs(Key, TEXT("d")))
	{
		Delta = Right * StepCm;
	}
	else if (KeyIs(Key, TEXT("a")) || KeyIs(Key, TEXT("q")))
	{
		Delta = -Right * StepCm;
	}
	else
	{
		return false;
	}

	return MoveSelected(Delta);
}

bool FScenoViewportClient::DeleteSelected()
{
	if (SelectedCableIndex >= 0 || !SelectedCableId.IsEmpty())
	{
		return DeleteSelectedCable();
	}

	if (SelectedFixtureIndex < 0 || SelectedFixtureIndex >= Fixtures.Num() || !IsSceneEditable()
		|| !UndoStack.IsValid())
	{
		return false;
	}

	const FScenoViewportFixture& Src = Fixtures[SelectedFixtureIndex];
	FScenoFixture RepoFixture;
	FScenoFixtureRepo Repo(*Database);
	if (!Repo.GetById(Src.Id, RepoFixture))
	{
		return false;
	}
	if (!Repo.Delete(RepoFixture.Id))
	{
		return false;
	}
	RecordDeletedFixture(RepoFixture);
	LoadScene();
	SelectFixture(-1);
	return true;
}

bool FScenoViewportClient::ScreenToWorld(const FVector2D& ScreenPos, FVector& OutWorld) const
{
	// Rayon depuis la camera vers le point ecran, intersection avec le plan Z=0.
	const FVector CamLoc = ScenoViewport::CameraLocation(Camera);
	const FVector CamDir = ScenoViewport::CameraDirection(Camera);

	// Calculer la direction du rayon vers le point ecran.
	// Approximation : utiliser les angles de la camera + offset ecran.
	const double FovRad = FMath::DegreesToRadians(ScenoViewport::DefaultFov);
	const double Aspect = ViewportSize.X / FMath::Max(ViewportSize.Y, 1.0);
	const double HalfFov = FMath::Tan(FovRad * 0.5);

	// Normaliser les coordonnees ecran en [-1, 1].
	const double Nx = (ScreenPos.X / ViewportSize.X) * 2.0 - 1.0;
	const double Ny = 1.0 - (ScreenPos.Y / ViewportSize.Y) * 2.0; // Y inverse

	// Direction dans l'espace camera.
	const FVector Right = FVector::CrossProduct(CamDir, FVector::UpVector).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(Right, CamDir).GetSafeNormal();

	FVector RayDir = CamDir + Right * (Nx * HalfFov * Aspect) + Up * (Ny * HalfFov);
	RayDir.Normalize();

	// Intersection rayon-plan Z=0.
	if (FMath::Abs(RayDir.Z) < 1e-6)
	{
		return false;
	}
	const double T = -CamLoc.Z / RayDir.Z;
	if (T < 0.0)
	{
		return false;
	}
	OutWorld = CamLoc + RayDir * T;
	return true;
}

void FScenoViewportClient::OnChangeSetReceived(const FScenoChangeSet& ChangeSet)
{
	// Rafraichir sur tout changement de fixture, cable ou projet.
	if (ChangeSet.Kind == EScenoEntityKind::Fixture
		|| ChangeSet.Kind == EScenoEntityKind::Cable
		|| ChangeSet.Kind == EScenoEntityKind::Project
		|| ChangeSet.Kind == EScenoEntityKind::Layer)
	{
		// Une modification externe invalide les commandes en attente ; nos propres
		// publications (actions et undo/redo) laissent la pile intacte.
		if (!bPublishingLocalChange)
		{
			ClearHistory();
		}
		LoadScene();
	}
}

void FScenoViewportClient::SaveCamera()
{
	if (CameraRepoRaw != nullptr && !ProjectId.IsEmpty())
	{
		CameraRepoRaw->Save(ProjectId, Camera);
	}
}

bool FScenoViewportClient::LoadCamera()
{
	if (CameraRepoRaw == nullptr || ProjectId.IsEmpty())
	{
		return false;
	}

	FScenoViewportCamera Loaded;
	if (!CameraRepoRaw->Load(ProjectId, Loaded))
	{
		return false;
	}
	Camera = Loaded;
	NormalizeCamera();
	return true;
}

void FScenoViewportClient::OnMouseButtonDown(int32 Button, const FVector2D& Position)
{
	LastMousePosition = Position;
	SnapGuides.Reset();

	// Mode cable : premier clic = extremite de depart, second clic = arrivee.
	if (Button == 0 && bCableMode)
	{
		int32 ClickedIndex = -1;
		double BestDistance = 20.0;
		for (int32 Index = 0; Index < Fixtures.Num(); ++Index)
		{
			FVector2D Screen;
			double Depth;
			if (ScenoViewport::ProjectToScreen(Camera, Fixtures[Index].Position, ViewportSize,
				ScenoViewport::DefaultFov, Screen, Depth) && Depth > ScenoViewport::NearClipCm)
			{
				const double Distance = FVector2D::Distance(Screen, Position);
				if (Distance < BestDistance)
				{
					BestDistance = Distance;
					ClickedIndex = Index;
				}
			}
		}

		if (ClickedIndex < 0)
		{
			CancelCable();
			LastActionMessage = TEXT("Cable annule : aucune fixture sous le clic.");
			return;
		}

		if (PendingCableFromId.IsEmpty())
		{
			PendingCableFromId = Fixtures[ClickedIndex].Id;
			LastActionMessage = TEXT("Cable : cliquez la fixture de destination (Echap pour annuler).");
			return;
		}

		const int32 FromIndex = Fixtures.IndexOfByPredicate([this](const FScenoViewportFixture& Fixture)
		{
			return Fixture.Id == PendingCableFromId;
		});
		const FString FromLabel = Fixtures.IsValidIndex(FromIndex) ? Fixtures[FromIndex].Id.Left(8) : FString();
		const FString ToLabel = Fixtures[ClickedIndex].Id.Left(8);
		FString Error;
		if (FromIndex >= 0 && CreateCableBetween(FromIndex, ClickedIndex, TEXT("XLR5"), Error))
		{
			LastActionMessage = FString::Printf(TEXT("Cable cree : %s -> %s."),
				*FromLabel, *ToLabel);
		}
		else
		{
			LastActionMessage = Error.IsEmpty() ? TEXT("Cable refuse.") : Error;
		}
		return;
	}

	// Mode placement : clic sur un item du menu selectionne le type.
	if (Button == 0 && bPlacementMenuOpen)
	{
		// Les zones viennent de la meme geometrie que le dessin (ScenoPlacementMenu::BuildLayout).
		const int32 FacetIndex = ScenoPlacementMenu::HitTestFacet(PlacementLayout, Position);
		if (FacetIndex >= 0)
		{
			if (FacetIndex == 0)
			{
				CyclePlacementManufacturer();
			}
			else
			{
				CyclePlacementCategory();
			}
			return;
		}

		const int32 RowIndex = ScenoPlacementMenu::HitTestRow(PlacementLayout, Position);
		if (RowIndex >= 0 && PlacementFilteredIndices.IsValidIndex(RowIndex))
		{
			PlacementSelectedIndex = RowIndex;
			if (FixtureTypes.IsValidIndex(PlacementFilteredIndices[RowIndex]))
			{
				PlacementTypeId = FixtureTypes[PlacementFilteredIndices[RowIndex]].Id;
			}

			// Clic sur l'etoile du debut de ligne : le favori bascule, le menu reste ouvert.
			if (ScenoPlacementMenu::HitTestStar(PlacementLayout, RowIndex, Position))
			{
				TogglePlacementFavorite();
				return;
			}

			// Retour a l'ecran principal de modelisation.
			bPlacementMenuOpen = false;
			return;
		}

		// Clic ailleurs : place une fixture.
		FVector WorldPos;
		if (ScreenToWorld(Position, WorldPos))
		{
			PlaceFixture(WorldPos);
		}
		return;
	}

	// Selection : clic gauche sur une fixture existante.
	if (Button == 0 && !bPlacementMenuOpen)
	{
		// Trouver la fixture la plus proche du clic.
		int32 BestIndex = -1;
		double BestDist = 20.0; // pixels
		for (int32 i = 0; i < Fixtures.Num(); ++i)
		{
			FVector2D Screen;
			double Depth;
			if (ScenoViewport::ProjectToScreen(Camera, Fixtures[i].Position, ViewportSize,
				ScenoViewport::DefaultFov, Screen, Depth) && Depth > ScenoViewport::NearClipCm)
			{
				const double Dist = FVector2D::Distance(Screen, Position);
				if (Dist < BestDist)
				{
					BestDist = Dist;
					BestIndex = i;
				}
			}
		}
		if (BestIndex >= 0)
		{
			SelectFixture(BestIndex);
		}
		else
		{
			// Pas de fixture sous le clic : tenter un cable (8 px de tolerance).
			int32 BestCableIndex = -1;
			double BestCableDistance = 8.0;
			for (int32 Index = 0; Index < Cables.Num(); ++Index)
			{
				FVector2D StartScreen;
				FVector2D EndScreen;
				double StartDepth = 0.0;
				double EndDepth = 0.0;
				if (ScenoViewport::ProjectToScreen(Camera, Cables[Index].Start, ViewportSize,
					ScenoViewport::DefaultFov, StartScreen, StartDepth)
					&& ScenoViewport::ProjectToScreen(Camera, Cables[Index].End, ViewportSize,
						ScenoViewport::DefaultFov, EndScreen, EndDepth)
					&& StartDepth > ScenoViewport::NearClipCm && EndDepth > ScenoViewport::NearClipCm)
				{
					const double Distance = DistanceToSegment2D(Position, StartScreen, EndScreen);
					if (Distance < BestCableDistance)
					{
						BestCableDistance = Distance;
						BestCableIndex = Index;
					}
				}
			}
			if (BestCableIndex >= 0)
			{
				SelectCable(BestCableIndex);
			}
			else
			{
				SelectFixture(-1);
				SelectCable(-1);
			}
		}
	}

	const EScenoViewportDrag NewDrag = ScenoViewportInput::DragForButton(Button);
	if (NewDrag != EScenoViewportDrag::None)
	{
		Drag = NewDrag;
	}
}

void FScenoViewportClient::OnMouseButtonUp(int32 Button)
{
	// Relacher n'importe quel bouton termine le geste : un glissement perdu laisserait la
	// camera coller au curseur.
	if (ScenoViewportInput::DragForButton(Button) == Drag)
	{
		Drag = EScenoViewportDrag::None;
	}
}

void FScenoViewportClient::OnMouseMove(const FVector2D& Position)
{
	if (Drag == EScenoViewportDrag::None)
	{
		// Apercu des guides pendant le placement : la position visee est snappee avant le clic.
		if (bPlacementMenuOpen)
		{
			FVector WorldPosition;
			if (ScreenToWorld(Position, WorldPosition))
			{
				SnapGuides = SnapPosition(WorldPosition, -1).Guides;
			}
			else
			{
				SnapGuides.Reset();
			}
		}
		LastMousePosition = Position;
		return;
	}

	const FVector2D Delta = Position - LastMousePosition;
	LastMousePosition = Position;
	ScenoViewportInput::ApplyDrag(Camera, Drag, Delta, ViewportSize);
	NormalizeCamera();
}

void FScenoViewportClient::OnMouseWheel(double Delta)
{
	ScenoViewportInput::ApplyWheel(Camera, Delta);
	NormalizeCamera();
}

bool FScenoViewportClient::OnKeyDown(const FString& KeyName)
{
	// Menu de placement ouvert : les touches servent la saisie et la navigation. Les vues
	// predefinies (pave numerique, et `7` du pave principal) ne s'appliquent donc pas, sinon
	// taper « 3000 » changerait la camera au milieu d'une recherche.
	if (!bPlacementMenuOpen)
	{
		EScenoViewPreset Preset;
		if (ScenoViewportInput::PresetForKeyName(KeyName, Preset))
		{
			ScenoViewport::SetPreset(Camera, Preset);
			NormalizeCamera();
			return true;
		}
	}

	const FString Key = KeyName.ToLower();
	// "m" = touche M (QWERTY et AZERTY via caractere). "comma" = position physique QWERTY
	// de la touche marquee M sur un clavier AZERTY (UE envoie le nom de la touche physique).
	// Menu ferme seulement : ouvert, M est une lettre de recherche comme une autre (« moving »),
	// et ce sont Echap / Entree qui ferment le menu.
	if (!bPlacementMenuOpen && (KeyIs(Key, TEXT("m")) || KeyIs(Key, TEXT("comma"))))
	{
		TogglePlacementMenu();
		return true;
	}
	if (KeyIs(Key, TEXT("k")))
	{
		if (bCableMode)
		{
			CancelCable();
			LastActionMessage = TEXT("Mode cable annule.");
		}
		else if (BeginCableFromSelected())
		{
			LastActionMessage = TEXT("Cable : selectionnez la fixture de destination.");
		}
		else
		{
			LastActionMessage = TEXT("Selectionnez d'abord une fixture pour tracer un cable.");
		}
		return true;
	}
	if (KeyIs(Key, TEXT("escape")))
	{
		bPlacementMenuOpen = false;
		CancelCable();
		SelectFixture(-1);
		SelectCable(-1);
		ClearSnapGuides();
		LastActionMessage.Empty();
		return true;
	}

	// T13 : menu de placement ouvert, il capte le clavier (la saisie prime sur les raccourcis).
	if (bPlacementMenuOpen)
	{
		if (KeyIs(Key, TEXT("backspace")))
		{
			if (!PlacementQuery.IsEmpty())
			{
				PlacementQuery.LeftChopInline(1);
				RefreshPlacementFilter();
			}
			return true;
		}
		if (KeyIs(Key, TEXT("up")) || KeyIs(Key, TEXT("down")))
		{
			MovePlacementSelection(KeyIs(Key, TEXT("up")) ? -1 : 1);
			return true;
		}
		if (KeyIs(Key, TEXT("tab")))
		{
			CyclePlacementManufacturer();
			return true;
		}
		if (KeyIs(Key, TEXT("enter")))
		{
			// Le modele est deja choisi : Entree ferme le menu, le clic sur le sol place.
			bPlacementMenuOpen = false;
			LastActionMessage = PlacementTypeId.IsEmpty()
				? TEXT("Aucun modele selectionne.") : TEXT("Clic sur le sol pour placer.");
			return true;
		}
		if (Key.Len() == 1 && ScenoPlacementMenu::IsSearchableCharacter(Key[0]))
		{
			PlacementQuery.AppendChar(Key[0]);
			RefreshPlacementFilter();
			return true;
		}
		// Les favoris se basculent au clic sur l'etoile : une lettre tapee va a la recherche, donc
		// aucune lettre ne peut servir de raccourci tant que la saisie est prioritaire.
		// Menu modal : les autres raccourcis de scene ne s'appliquent pas tant qu'il est ouvert.
		return true;
	}
	if (KeyIs(Key, TEXT("g"))) { return DuplicateSelected(); }
	if (KeyIs(Key, TEXT("r"))) { return RotateSelected(15.0f); }
	if (KeyIs(Key, TEXT("f"))) { return FocusSelection(); }
	if (KeyIs(Key, TEXT("p")))
	{
		bPreview3DEnabled = !bPreview3DEnabled;
		LastActionMessage = bPreview3DEnabled ? TEXT("Volumes 3D affiches.") : TEXT("Volumes 3D masques.");
		return true;
	}
	if (KeyIs(Key, TEXT("l")))
	{
		bLabelsVisible = !bLabelsVisible;
		LastActionMessage = bLabelsVisible ? TEXT("Etiquettes affichees.") : TEXT("Etiquettes masquees.");
		return true;
	}
	if (KeyIs(Key, TEXT("left"))) { return RotateSelected(-5.0f); }
	if (KeyIs(Key, TEXT("right"))) { return RotateSelected(5.0f); }
	if (KeyIs(Key, TEXT("delete"))) { return DeleteSelected(); }
	if (KeyIs(Key, TEXT("w")) || KeyIs(Key, TEXT("z"))) { Keys.bForward = true; return true; }
	if (KeyIs(Key, TEXT("s"))) { Keys.bBack = true; return true; }
	if (KeyIs(Key, TEXT("a")) || KeyIs(Key, TEXT("q"))) { Keys.bLeft = true; return true; }
	if (KeyIs(Key, TEXT("d"))) { Keys.bRight = true; return true; }
	if (KeyIs(Key, TEXT("e"))) { Keys.bUp = true; return true; }
	if (KeyIs(Key, TEXT("c"))) { Keys.bDown = true; return true; }
	return false;
}

void FScenoViewportClient::OnKeyUp(const FString& KeyName)
{
	const FString Key = KeyName.ToLower();
	if (KeyIs(Key, TEXT("w")) || KeyIs(Key, TEXT("z"))) { Keys.bForward = false; }
	else if (KeyIs(Key, TEXT("s"))) { Keys.bBack = false; }
	else if (KeyIs(Key, TEXT("a")) || KeyIs(Key, TEXT("q"))) { Keys.bLeft = false; }
	else if (KeyIs(Key, TEXT("d"))) { Keys.bRight = false; }
	else if (KeyIs(Key, TEXT("e"))) { Keys.bUp = false; }
	else if (KeyIs(Key, TEXT("c"))) { Keys.bDown = false; }
}

void FScenoViewportClient::Tick(float DeltaSeconds)
{
	if (!Keys.Any())
	{
		return;
	}

	ScenoViewportInput::ApplyKeyMovement(Camera, Keys.bForward, Keys.bBack, Keys.bLeft,
		Keys.bRight, Keys.bUp, Keys.bDown, DeltaSeconds);
	NormalizeCamera();
}

static TAutoConsoleVariable<int32> CVarScenoViewportDrawGrid(
	TEXT("ScenoViewport.DrawGrid"),
	1,
	TEXT("0 = ne dessine pas la grille (pour isoler le goulot de rendu). 1 = dessin normal."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarScenoViewportDrawVolumes(
	TEXT("ScenoViewport.DrawVolumes"),
	1,
	TEXT("0 = masque les volumes 3D des fixtures (T7). 1 = dessin normal."),
	ECVF_Default);

void FScenoViewportClient::Draw(FViewport* InViewport, FCanvas* Canvas)
{
	if (Canvas == nullptr)
	{
		return;
	}

	const double TDrawStart = FPlatformTime::Seconds();

	// Mesure de cadence : chaque Draw est une image dessinee.
	FrameStats.AddFrame(TDrawStart);
	const double TAfterFrameStats = FPlatformTime::Seconds();

	if (InViewport != nullptr && InViewport->GetSizeXY().X > 0 && InViewport->GetSizeXY().Y > 0)
	{
		ViewportSize = FVector2D(InViewport->GetSizeXY().X, InViewport->GetSizeXY().Y);
	}
	if (ViewportSize.X <= 0.0 || ViewportSize.Y <= 0.0)
	{
		return;
	}

	// Le viewport ne nettoie pas son fond entre deux images : ce qui a ete dessine reste.
	// Sans cet aplat, un panneau qui retrecit (menu de placement filtre) laisse ses anciennes
	// lignes visibles sous les nouvelles.
	{
		FCanvasTileItem BackgroundTile(FVector2D::ZeroVector, ViewportSize, FLinearColor::Black);
		BackgroundTile.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(BackgroundTile);
	}

	// T12 : une seule matrice de vue pour toute l'image (grille, guides, cables, volumes).
	ScenoViewport::FScenoScreenProjector FrameProjector;
	FrameProjector.Init(Camera, ViewportSize, ScenoViewport::DefaultFov);

	const double TGridStart = FPlatformTime::Seconds();
	FScenoGrid Grid;
	const bool bDrawGridNow = bGridVisible && CVarScenoViewportDrawGrid.GetValueOnGameThread() != 0;
	if (bDrawGridNow)
	{
		Grid = ScenoViewport::BuildGrid(Camera, ViewportSize, ScenoViewport::DefaultFov, 0,
			GetGridSnapStepCm());
		LastGridSegments = Grid.Segments.Num();
		LastGridStepCm = Grid.StepCm;
	}
	else
	{
		LastGridSegments = 0;
	}
	const double TGridEnd = FPlatformTime::Seconds();

	const double TCanvasStart = FPlatformTime::Seconds();
	if (bDrawGridNow)
	{
		for (const FScenoGridSegment& Segment : Grid.Segments)
		{
			FCanvasLineItem Item(Segment.Start, Segment.End);
			Item.SetColor(Segment.Axis == GridAxisX ? AxisXColor
				: Segment.Axis == GridAxisY ? AxisYColor : GridColor);
			Item.LineThickness = Segment.Axis != GridAxisNone ? 1.5f : 1.0f;
			Canvas->DrawItem(Item);
		}
	}

	// --- Salle (T9) : limites, obstacles et zones techniques ------------------
	LastRoomObstacleCount = 0;
	if (bHasRoom && bRoomVisible)
	{
		auto DrawRoomBox = [this, Canvas](const FScenoPreviewBox& Box, const FLinearColor& Color,
			float Thickness) -> bool
		{
			FScenoPreviewProjectedBox Projected;
			if (!ScenoPreview::ProjectBox(Camera, ViewportSize, ScenoViewport::DefaultFov, Box, Projected))
			{
				return false;
			}
			bool bDrew = false;
			for (const FIntPoint& Edge : ScenoPreview::GetBoxEdges())
			{
				if (!Projected.Depths.IsValidIndex(Edge.X) || !Projected.Depths.IsValidIndex(Edge.Y)
					|| Projected.Depths[Edge.X] <= ScenoViewport::NearClipCm
					|| Projected.Depths[Edge.Y] <= ScenoViewport::NearClipCm)
				{
					continue;
				}
				FCanvasLineItem Line(Projected.Corners[Edge.X], Projected.Corners[Edge.Y]);
				Line.SetColor(Color);
				Line.LineThickness = Thickness;
				Canvas->DrawItem(Line);
				bDrew = true;
			}
			return bDrew;
		};

		const FScenoPreviewBox RoomBox = ScenoPreview::MakeBox(FVector::ZeroVector,
			FRotator::ZeroRotator, Room.WidthCm, Room.DepthCm, Room.HeightCm, 100.0);
		DrawRoomBox(RoomBox, FLinearColor(0.25f, 0.65f, 1.0f, 0.72f), 2.0f);

		for (const FScenoRoomObstacle& Obstacle : Room.Obstacles)
		{
			FLinearColor Color(0.85f, 0.80f, 0.35f, 0.85f);
			switch (Obstacle.Kind)
			{
			case EScenoRoomObstacleKind::Wall: Color = FLinearColor(0.55f, 0.55f, 0.62f, 0.85f); break;
			case EScenoRoomObstacleKind::Column: Color = FLinearColor(0.95f, 0.35f, 0.25f, 0.90f); break;
			case EScenoRoomObstacleKind::Stage: Color = FLinearColor(1.0f, 0.55f, 0.20f, 0.85f); break;
			case EScenoRoomObstacleKind::Riser: Color = FLinearColor(0.95f, 0.70f, 0.25f, 0.85f); break;
			case EScenoRoomObstacleKind::TechnicalZone: Color = FLinearColor(0.15f, 0.85f, 0.85f, 0.80f); break;
			default: break;
			}

			const FVector Anchor = Obstacle.Center - FVector(0.0, 0.0, Obstacle.SizeCm.Z * 0.5);
			const FScenoPreviewBox Box = ScenoPreview::MakeBox(Anchor,
				FRotator(0.0, Obstacle.RotationYaw, 0.0), Obstacle.SizeCm.X, Obstacle.SizeCm.Y,
				Obstacle.SizeCm.Z, 10.0);
			if (DrawRoomBox(Box, Color, Obstacle.Kind == EScenoRoomObstacleKind::TechnicalZone ? 1.0f : 1.5f))
			{
				++LastRoomObstacleCount;
			}
		}
	}

	// --- Guides d'alignement (T2) : lignes claires sur le sol -----------------
	for (const FScenoSnapGuide& Guide : SnapGuides)
	{
		FVector2D GuideStart;
		FVector2D GuideEnd;
		double StartDepth = 0.0;
		double EndDepth = 0.0;
		if (FrameProjector.Project(Guide.Start, GuideStart, StartDepth)
			&& FrameProjector.Project(Guide.End, GuideEnd, EndDepth)
			&& StartDepth > ScenoViewport::NearClipCm && EndDepth > ScenoViewport::NearClipCm)
		{
			FCanvasLineItem Item(GuideStart, GuideEnd);
			Item.SetColor(FLinearColor(0.10f, 0.85f, 1.0f, 0.95f));
			Item.LineThickness = 1.5f;
			Canvas->DrawItem(Item);
		}
	}

	// --- Cables (E18) : lignes entre fixtures -----------------------------
	int32 DrawnCables = 0;
	if (bCablesVisible)
	{
		for (int32 CableIndex = 0; CableIndex < Cables.Num(); ++CableIndex)
		{
			const FScenoViewportCable& Cable = Cables[CableIndex];
			FVector2D StartScreen, EndScreen;
			double StartDepth, EndDepth;
			if (FrameProjector.Project(Cable.Start, StartScreen, StartDepth)
				&& FrameProjector.Project(Cable.End, EndScreen, EndDepth)
				&& StartDepth > ScenoViewport::NearClipCm && EndDepth > ScenoViewport::NearClipCm)
			{
				FCanvasLineItem Item(StartScreen, EndScreen);
				Item.SetColor(CableIndex == SelectedCableIndex
					? FLinearColor(1.0f, 0.95f, 0.25f, 1.0f) : Cable.Color);
				Item.LineThickness = CableIndex == SelectedCableIndex ? 3.0f : 1.0f;
				Canvas->DrawItem(Item);

				// P1 : etiquette terrain au milieu du cable, pour lire le repere sans la fiche.
				if (bLabelsVisible && !Cable.Label.IsEmpty())
				{
					const FVector2D Middle = (StartScreen + EndScreen) * 0.5;
					FCanvasTextItem LabelItem(Middle + FVector2D(6.0, -8.0), FText::FromString(Cable.Label),
						GEngine->GetSmallFont(), CableIndex == SelectedCableIndex
							? FLinearColor::Yellow : FLinearColor(0.92f, 0.92f, 0.92f, 1.0f));
					LabelItem.EnableShadow(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
					Canvas->DrawItem(LabelItem);
				}
				++DrawnCables;
			}
		}
	}

	// Aperçu du cable en cours : de la premiere extremite au curseur.
	if (bCableMode && !PendingCableFromId.IsEmpty())
	{
		for (const FScenoViewportFixture& Fixture : Fixtures)
		{
			if (Fixture.Id != PendingCableFromId)
			{
				continue;
			}
			FVector2D StartScreen;
			double Depth = 0.0;
			if (FrameProjector.Project(Fixture.Position, StartScreen, Depth)
				&& Depth > ScenoViewport::NearClipCm)
			{
				FCanvasLineItem Preview(StartScreen, LastMousePosition);
				Preview.SetColor(FLinearColor(1.0f, 0.95f, 0.25f, 0.85f));
				Preview.LineThickness = 2.0f;
				Canvas->DrawItem(Preview);
			}
			break;
		}
	}

	// --- Volumes 3D des fixtures (T7) : boites orientees, triees en profondeur -----
	const double TPreviewStart = FPlatformTime::Seconds();
	LastVolumeCount = 0;
	if (bPreview3DEnabled && CVarScenoViewportDrawVolumes.GetValueOnGameThread() != 0)
	{
		// Le lot garde sa memoire d'une image a l'autre : plus d'allocation par fixture (T12).
		VolumeBatch.Begin(Camera, ViewportSize, ScenoViewport::DefaultFov, Fixtures.Num());
		for (const FScenoViewportFixture& Fixture : Fixtures)
		{
			VolumeBatch.AddBox(Fixture.Position, Fixture.Rotation, Fixture.WidthCm,
				Fixture.DepthCm, Fixture.HeightCm, Fixture.SizeCm);
		}
		// --- Vraie vue 3D : meshes eclaires a la place des aretes de boites ---------
		// Les volumes ci-dessus ne servent plus qu'a l'ordre de dessin, a la distance (niveau
		// de detail) et au contour de selection : ce qui est peint, ce sont des triangles.
		GearTriangles.Reset();
		TArray<TPair<FVector2D, TPair<FString, FLinearColor>>> Labels;
		Labels.Reserve(bLabelsVisible ? VolumeBatch.DrawOrder.Num() : 0);
		const TArray<FIntPoint>& Edges = ScenoPreview::GetBoxEdges();
		for (const int32 BoxIndex : VolumeBatch.DrawOrder)
		{
			if (!Fixtures.IsValidIndex(BoxIndex))
			{
				continue;
			}
			const FScenoViewportFixture& Fixture = Fixtures[BoxIndex];
			const bool bSelected = BoxIndex == SelectedFixtureIndex;
			const FLinearColor Base = Fixture.Color;
			const FLinearColor EdgeColor = FLinearColor(1.0f, 0.92f, 0.2f, 1.0f);

			// Niveau de detail : plein pres, allege au loin, boite au-dela. Une salle de 300
			// fixtures reste ainsi dans le budget d'une image sans perdre sa silhouette.
			const double Distance = VolumeBatch.CenterDistance.IsValidIndex(BoxIndex)
				? VolumeBatch.CenterDistance[BoxIndex]
				: FVector::Dist(Camera.Target, Fixture.Position);
			int32 Lod = Distance < 600.0 ? 0 : (Distance < 1500.0 ? 1 : (Distance < 4500.0 ? 2 : 3));
			if (Fixtures.Num() > 200 && Lod < 3)
			{
				++Lod;
			}
			const EScenoGearKind Kind = ScenoGear::KindFromCategory(Fixture.Category, Fixture.Label);
			const FScenoGearMesh& Mesh = GetGearMesh(Kind, Fixture.WidthCm, Fixture.DepthCm,
				Fixture.HeightCm, Lod);
			const FScenoGearRenderOptions GearOptions = ScenoGearRender::MakeOptions(Base, bSelected);
			const int32 Added = ScenoGearRender::Build(Mesh, Fixture.Position, Fixture.Rotation,
				FrameProjector, GearOptions, GearTriangles);
			if (Added <= 0)
			{
				continue;
			}
			++LastVolumeCount;

			// Contour de selection : la teinte seule ne suffit pas sur un volume proche.
			if (bSelected)
			{
				const int32 FirstCorner = BoxIndex * ScenoPreview::BoxCornerCount;
				for (const FIntPoint& Edge : Edges)
				{
					const int32 CornerA = FirstCorner + Edge.X;
					const int32 CornerB = FirstCorner + Edge.Y;
					if (!VolumeBatch.CornerDepth.IsValidIndex(CornerA)
						|| !VolumeBatch.CornerDepth.IsValidIndex(CornerB)
						|| VolumeBatch.CornerDepth[CornerA] <= ScenoViewport::NearClipCm
						|| VolumeBatch.CornerDepth[CornerB] <= ScenoViewport::NearClipCm)
					{
						continue;
					}
					FCanvasLineItem Line(VolumeBatch.CornerScreen[CornerA],
						VolumeBatch.CornerScreen[CornerB]);
					Line.SetColor(EdgeColor);
					Line.LineThickness = 2.0f;
					Canvas->DrawItem(Line);
				}
			}

			if (bLabelsVisible && !Fixture.Label.IsEmpty())
			{
				Labels.Add(TPair<FVector2D, TPair<FString, FLinearColor>>(
					VolumeBatch.CenterScreen[BoxIndex],
					TPair<FString, FLinearColor>(Fixture.Label, EdgeColor)));
			}
		}

		// Un seul lot de triangles pour toute la scene : moins d'appels de dessin qu'une boite
		// filaire par fixture, et l'ordre peintre est deja global.
		if (GearTriangles.Num() > 0)
		{
			ScenoGearRender::SortBackToFront(GearTriangles);
			TArray<FCanvasUVTri> CanvasTriangles;
			CanvasTriangles.Reserve(GearTriangles.Num());
			for (const FScenoShadedTriangle& Triangle : GearTriangles)
			{
				FCanvasUVTri& Item = CanvasTriangles.AddDefaulted_GetRef();
				Item.V0_Pos = Triangle.A;
				Item.V1_Pos = Triangle.B;
				Item.V2_Pos = Triangle.C;
				Item.V0_UV = FVector2D::ZeroVector;
				Item.V1_UV = FVector2D::ZeroVector;
				Item.V2_UV = FVector2D::ZeroVector;
				Item.V0_Color = Triangle.Color;
				Item.V1_Color = Triangle.Color;
				Item.V2_Color = Triangle.Color;
			}
			FCanvasTriangleItem TriangleItem(CanvasTriangles, GWhiteTexture);
			TriangleItem.BlendMode = SE_BLEND_Opaque;
			Canvas->DrawItem(TriangleItem);
		}

		for (const TPair<FVector2D, TPair<FString, FLinearColor>>& Label : Labels)
		{
			FCanvasTextItem TextItem(Label.Key + FVector2D(6.0, -10.0), FText::FromString(Label.Value.Key),
				GEngine->GetSmallFont(), Label.Value.Value);
			TextItem.EnableShadow(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
			Canvas->DrawItem(TextItem);
		}
	}
	LastPreviewMs = (FPlatformTime::Seconds() - TPreviewStart) * 1000.0;

	// --- Fixtures (E18) : carres colores ----------------------------------
	int32 DrawnFixtures = 0;
	for (const FScenoViewportFixture& Fixture : Fixtures)
	{
		if (!bFixtureMarkersVisible)
		{
			break;
		}
		FVector2D Screen;
		double Depth;
		if (FrameProjector.Project(Fixture.Position, Screen, Depth)
			&& Depth > ScenoViewport::NearClipCm)
		{
			// Taille en pixels proportionnelle a SizeCm (15 cm -> 6 px).
			const float PxSize = FMath::Clamp(Fixture.SizeCm / 15.0f * 6.0f, 3.0f, 20.0f);
			FCanvasTileItem Tile(FVector2D(Screen.X - PxSize, Screen.Y - PxSize),
				FVector2D(PxSize * 2.0f, PxSize * 2.0f), Fixture.Color);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
			++DrawnFixtures;
		}
	}
	LastFixtureCount = DrawnFixtures;
	LastCableCount = DrawnCables;

	// --- Menu de placement (E21) : liste des types de fixtures ---------------
	// La geometrie vient de `PlacementLayout` (T14) : les clics testent les memes rectangles.
	if (bPlacementMenuOpen)
	{
		const FScenoPlacementLayout& Layout = PlacementLayout;
		TArray<FString> DetailLines;
		FScenoFixtureTypeRow SelectedType;
		if (!PlacementTypeId.IsEmpty() && FindFixtureType(PlacementTypeId, SelectedType))
		{
			DetailLines = MakeTypeDetailLines(SelectedType);
		}

		// Fond quasi opaque et sombre : en translucide, la grille claire traverse le panneau et
		// rend les lignes secondaires (fiche, raccourcis) illisibles ; en gris moyen, le texte
		// blanc perd son contraste.
		FCanvasTileItem Bg(FVector2D(Layout.PanelX, Layout.PanelY),
			FVector2D(Layout.PanelWidth, Layout.PanelHeight),
			FLinearColor(0.006f, 0.008f, 0.014f, 0.98f));
		Bg.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Bg);

		const float TextX = Layout.PanelX + 5.0f;
		FCanvasTextItem Title(FVector2D(TextX, Layout.TitleY),
			FText::FromString(TEXT("Modeles — recherche et filtres")),
			GEngine->GetSmallFont(), FLinearColor::White);
		Canvas->DrawItem(Title);

		// Recherche : la saisie va directement dans la requete, sans champ a cliquer.
		const FString QueryLine = PlacementQuery.IsEmpty()
			? FString(TEXT("Recherche : (tapez pour filtrer)"))
			: FString::Printf(TEXT("Recherche : %s_"), *PlacementQuery);
		FCanvasTextItem QueryItem(FVector2D(TextX, Layout.QueryY), FText::FromString(QueryLine),
			GEngine->GetSmallFont(),
			PlacementQuery.IsEmpty() ? FLinearColor(0.74f, 0.78f, 0.82f) : FLinearColor(0.95f, 0.95f, 0.6f));
		Canvas->DrawItem(QueryItem);

		// Filtres cliquables : « tous » puis chaque valeur, en boucle.
		FCanvasTextItem ManufacturerChip(FVector2D(TextX, Layout.ManufacturerY),
			FText::FromString(ScenoPlacementMenu::DescribeFacet(TEXT("Fabricant"), PlacementManufacturer)),
			GEngine->GetSmallFont(),
			PlacementManufacturer.IsEmpty() ? FLinearColor(0.74f, 0.78f, 0.82f) : FLinearColor(0.55f, 0.85f, 1.0f));
		Canvas->DrawItem(ManufacturerChip);

		FCanvasTextItem CategoryChip(FVector2D(TextX, Layout.CategoryY),
			FText::FromString(ScenoPlacementMenu::DescribeFacet(TEXT("Classe"), PlacementCategory)),
			GEngine->GetSmallFont(),
			PlacementCategory.IsEmpty() ? FLinearColor(0.74f, 0.78f, 0.82f) : FLinearColor(0.55f, 0.85f, 1.0f));
		Canvas->DrawItem(CategoryChip);

		const FString CountLine = ScenoPlacementMenu::DescribeCount(PlacementFilteredIndices.Num(),
			FixtureTypes.Num());
		FCanvasTextItem CountItem(FVector2D(TextX, Layout.CountY), FText::FromString(CountLine),
			GEngine->GetSmallFont(), FLinearColor(0.82f, 0.84f, 0.88f));
		Canvas->DrawItem(CountItem);

		for (int32 Index = 0; Index < PlacementFilteredIndices.Num(); ++Index)
		{
			const int32 TypeIndex = PlacementFilteredIndices[Index];
			if (!FixtureTypes.IsValidIndex(TypeIndex) || !Layout.RowPositions.IsValidIndex(Index))
			{
				continue;
			}
			const FScenoFixtureTypeRow& Type = FixtureTypes[TypeIndex];
			const bool bSelected = Index == PlacementSelectedIndex;
			const bool bFavorite = PlacementFavorites.Contains(Type.Id);
			const FLinearColor RowColor = bSelected ? FLinearColor::Yellow
				: bFavorite ? FLinearColor(0.95f, 0.85f, 0.40f) : FLinearColor::White;

			const FString CategorySuffix = Type.Category.IsEmpty()
				? FString() : FString::Printf(TEXT("  [%s]"), *Type.Category);
			const FString Label = FString::Printf(TEXT("%s %s - %s%s"),
				bFavorite ? TEXT("*") : TEXT(" "), *Type.Manufacturer, *Type.Name, *CategorySuffix);

			FCanvasTextItem Item(FVector2D(TextX, Layout.RowPositions[Index].Y),
				FText::FromString(Label), GEngine->GetSmallFont(), RowColor);
			Canvas->DrawItem(Item);
		}

		if (PlacementFilteredIndices.Num() == 0)
		{
			FCanvasTextItem EmptyItem(FVector2D(TextX, Layout.RowsTop),
				FText::FromString(TEXT("Aucun modele ne correspond.")), GEngine->GetSmallFont(),
				FLinearColor(0.85f, 0.70f, 0.70f));
			Canvas->DrawItem(EmptyItem);
		}

		// Fiche technique du type selectionne (T3, texte commun a l'inspecteur).
		float Y = Layout.DetailsTop;
		for (const FString& Line : DetailLines)
		{
			FCanvasTextItem Detail(FVector2D(TextX, Y), FText::FromString(Line),
				GEngine->GetSmallFont(), FLinearColor(0.78f, 0.90f, 1.0f, 1.0f));
			Canvas->DrawItem(Detail);
			Y += Layout.DetailHeight;
		}

		// Raccourcis, affiches pour ne pas avoir a les deviner.
		Y = Layout.HintsTop;
		for (const TCHAR* Hint : PlacementHintLines)
		{
			FCanvasTextItem HintItem(FVector2D(TextX, Y), FText::FromString(Hint),
				GEngine->GetSmallFont(), FLinearColor(0.80f, 0.83f, 0.87f));
			Canvas->DrawItem(HintItem);
			Y += Layout.HintHeight;
		}
	}


	// --- Indication de selection (E21) -------------------------------------
	if (SelectedFixtureIndex >= 0 && SelectedFixtureIndex < Fixtures.Num())
	{
		FVector2D Screen;
		double Depth;
		if (FrameProjector.Project(Fixtures[SelectedFixtureIndex].Position, Screen, Depth)
			&& Depth > ScenoViewport::NearClipCm)
		{
			// Cercle de selection (carre jaune plus grand).
			const float PxSize = 12.0f;
			FCanvasTileItem Tile(FVector2D(Screen.X - PxSize, Screen.Y - PxSize),
				FVector2D(PxSize * 2.0f, PxSize * 2.0f), FLinearColor(1.0f, 1.0f, 0.0f, 0.5f));
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	}

	// --- Fiche technique de la fixture selectionnee (T3) -------------------
	if (Fixtures.IsValidIndex(SelectedFixtureIndex))
	{
		const FScenoViewportFixture& Selected = Fixtures[SelectedFixtureIndex];
		FScenoFixtureTypeRow Type;
		const bool bHasType = FindFixtureType(Selected.TypeId, Type);

		TArray<FString> Lines;
		Lines.Add(bHasType
			? FString::Printf(TEXT("%s  ·  %s"), *Type.Manufacturer, *Type.Name)
			: FString::Printf(TEXT("Type inconnu : %s"), *Selected.TypeId));
		Lines.Add(FString::Printf(TEXT("Patch : univers %d  ·  adresse %03d  ·  mode %s"),
			Selected.Universe, Selected.Address,
			Selected.DmxMode.IsEmpty() ? TEXT("?") : *Selected.DmxMode));
		Lines.Add(FString::Printf(TEXT("Canaux : %d..%d"), Selected.Address,
			Selected.Address + FMath::Max(1, Selected.Footprint) - 1));
		if (bHasType)
		{
			Lines.Append(MakeTypeDetailLines(Type));
		}
		else
		{
			Lines.Add(TEXT("Fiche technique absente de la bibliotheque."));
		}
		const TArray<FString> Conflicts = GetDmxConflicts();
		if (Conflicts.Contains(Selected.Id))
		{
			Lines.Add(FString::Printf(TEXT("CONFLIT DMX avec : %s"),
				*FString::Join(Conflicts.FilterByPredicate([&Selected](const FString& Id)
				{
					return Id != Selected.Id;
				}), TEXT(", "))));
		}

		const float PanelWidth = 460.0f;
		const float PanelHeight = 18.0f + Lines.Num() * 16.0f;
		const float PanelX = 10.0f;
		const float PanelY = FMath::Max(10.0f, static_cast<float>(ViewportSize.Y) - PanelHeight - 10.0f);

		FCanvasTileItem Bg(FVector2D(PanelX, PanelY), FVector2D(PanelWidth, PanelHeight),
			FLinearColor(0.05f, 0.05f, 0.1f, 0.85f));
		Bg.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Bg);

		FCanvasTextItem Title(FVector2D(PanelX + 8.0f, PanelY + 5.0f),
			FText::FromString(TEXT("FICHE FIXTURE")), GEngine->GetSmallFont(), FLinearColor::Yellow);
		Canvas->DrawItem(Title);

		float Y = PanelY + 20.0f;
		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			const FLinearColor Color = LineIndex == 0
				? FLinearColor::White : FLinearColor(0.72f, 0.86f, 1.0f, 1.0f);
			FCanvasTextItem Line(FVector2D(PanelX + 8.0f, Y), FText::FromString(Lines[LineIndex]),
				GEngine->GetSmallFont(), Color);
			Canvas->DrawItem(Line);
			Y += 16.0f;
		}
	}

	// --- Fiche du cable selectionne (T4) -----------------------------------
	if (Cables.IsValidIndex(SelectedCableIndex))
	{
		const FScenoViewportCable& Selected = Cables[SelectedCableIndex];
		auto EndpointLabel = [this](const FString& Id)
		{
			for (const FScenoViewportFixture& Fixture : Fixtures)
			{
				if (Fixture.Id == Id)
				{
					FScenoFixtureTypeRow Type;
					return FindFixtureType(Fixture.TypeId, Type)
						? FString::Printf(TEXT("%s (%s)"), *Type.Name, *Id.Left(8))
						: Id.Left(8);
				}
			}
			return Id.Left(8);
		};

		TArray<FString> Lines;
		Lines.Add(FString::Printf(TEXT("%s -> %s"), *EndpointLabel(Selected.FromFixture),
			*EndpointLabel(Selected.ToFixture)));
		Lines.Add(FString::Printf(TEXT("Longueur : %.1f m  ·  Connecteur : %s"),
			Selected.LengthM, Selected.Connector.IsEmpty() ? TEXT("?") : *Selected.Connector));
		Lines.Add(Selected.Notes.IsEmpty()
			? FString(TEXT("Notes : aucune"))
			: FString::Printf(TEXT("Notes : %s"), *Selected.Notes));

		const float PanelWidth = 520.0f;
		const float PanelHeight = 18.0f + Lines.Num() * 16.0f;
		const float PanelX = 10.0f;
		const float PanelY = FMath::Max(10.0f, static_cast<float>(ViewportSize.Y) - PanelHeight - 10.0f);

		FCanvasTileItem Bg(FVector2D(PanelX, PanelY), FVector2D(PanelWidth, PanelHeight),
			FLinearColor(0.05f, 0.05f, 0.1f, 0.85f));
		Bg.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Bg);

		FCanvasTextItem Title(FVector2D(PanelX + 8.0f, PanelY + 5.0f),
			FText::FromString(TEXT("CABLE")), GEngine->GetSmallFont(), FLinearColor::Yellow);
		Canvas->DrawItem(Title);

		float Y = PanelY + 20.0f;
		for (const FString& Line : Lines)
		{
			FCanvasTextItem Item(FVector2D(PanelX + 8.0f, Y), FText::FromString(Line),
				GEngine->GetSmallFont(), FLinearColor(0.72f, 0.86f, 1.0f, 1.0f));
			Canvas->DrawItem(Item);
			Y += 16.0f;
		}
	}

	// Message d'action (creation/refus d'un cable, mode cable).
	if (!LastActionMessage.IsEmpty())
	{
		const float MessageWidth = FMath::Min(620.0f, static_cast<float>(ViewportSize.X) - 30.0f);
		FCanvasTileItem Bg(FVector2D(10.0f, 10.0f), FVector2D(MessageWidth, 24.0f),
			FLinearColor(0.05f, 0.05f, 0.1f, 0.80f));
		Bg.BlendMode = SE_BLEND_Translucent;
		if (!bPlacementMenuOpen)
		{
			Canvas->DrawItem(Bg);
			FCanvasTextItem Item(FVector2D(16.0f, 15.0f), FText::FromString(LastActionMessage),
				GEngine->GetSmallFont(), FLinearColor(0.95f, 0.90f, 0.55f, 1.0f));
			Canvas->DrawItem(Item);
		}
	}

	const double TCanvasEnd = FPlatformTime::Seconds();
	const double TDrawEnd = FPlatformTime::Seconds();

	// Le resume est journalise toutes les 120 images : le critere « 60 fps » se lit dans le log.
	if (FrameStats.GetFrameCount() % 120 == 0)
	{
		UE_LOG(LogScenoViewport, Display,
			TEXT("[ScenoViewport] %s · %d seg · %d vol · %d fixt · %d cabl · %dx%d · timing: FrameStats %.3f ms, BuildGrid %.3f ms, Volumes %.3f ms, Canvas %.3f ms, Total %.3f ms"),
			*FrameStats.Describe(), LastGridSegments, LastVolumeCount, LastFixtureCount, LastCableCount,
			FMath::RoundToInt(ViewportSize.X), FMath::RoundToInt(ViewportSize.Y),
			(TAfterFrameStats - TDrawStart) * 1000.0,
			(TGridEnd - TGridStart) * 1000.0,
			LastPreviewMs,
			(TCanvasEnd - TCanvasStart) * 1000.0,
			(TDrawEnd - TDrawStart) * 1000.0);
	}
}
