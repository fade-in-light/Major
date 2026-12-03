// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Project/ScenoProjectManager.h"
#include "Repo/ScenoStateRepo.h"
#include "Scene/ScenoRoom.h"
#include "Scene/ScenoRoomPersistence.h"

namespace
{
	FString MakeRoomTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Room.Library — quatre salles, bornes, obstacles, JSON et validation.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRoomLibraryTest, "Sceno.Room.Library",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoRoomLibraryTest::RunTest(const FString& Parameters)
{
	const TArray<FScenoRoom> Rooms = ScenoRoomLibrary::GetTemplates();
	TestEqual(TEXT("quatre modeles"), Rooms.Num(), 4);

	TSet<FString> Ids;
	for (const FScenoRoom& Room : Rooms)
	{
		TestFalse(TEXT("identifiant non vide"), Room.Id.IsEmpty());
		TestFalse(TEXT("identifiant unique"), Ids.Contains(Room.Id));
		Ids.Add(Room.Id);
		TestTrue(TEXT("dimensions positives"), Room.WidthCm > 0.0 && Room.DepthCm > 0.0 && Room.HeightCm > 0.0);
		TArray<FString> Warnings;
		TestTrue(TEXT("obstacles dans les limites"), ScenoRoomValidation::Validate(Room, Warnings));
		TestTrue(TEXT("au moins un obstacle"), Room.Obstacles.Num() > 0);
	}

	FScenoRoom BlackBox;
	TestTrue(TEXT("black box trouvee"), ScenoRoomLibrary::FindTemplate(TEXT("blackbox-12x8"), BlackBox));
	TestEqual(TEXT("largeur black box"), BlackBox.WidthCm, 1200.0, 1e-6);
	TestEqual(TEXT("profondeur black box"), BlackBox.DepthCm, 800.0, 1e-6);
	TestEqual(TEXT("hauteur black box"), BlackBox.HeightCm, 600.0, 1e-6);
	TestEqual(TEXT("une scene"), BlackBox.CountObstacles(EScenoRoomObstacleKind::Stage), 1);
	TestEqual(TEXT("deux poteaux"), BlackBox.CountObstacles(EScenoRoomObstacleKind::Column), 2);
	TestEqual(TEXT("une zone technique"), BlackBox.CountObstacles(EScenoRoomObstacleKind::TechnicalZone), 1);
	TestTrue(TEXT("centre dans la salle"), BlackBox.ContainsXY(FVector::ZeroVector));
	TestFalse(TEXT("point hors largeur"), BlackBox.ContainsXY(FVector(700.0, 0.0, 0.0)));
	TestFalse(TEXT("point hors profondeur"), BlackBox.ContainsXY(FVector(0.0, 500.0, 0.0)));
	const FVector Clamped = BlackBox.ClampXY(FVector(900.0, -900.0, 120.0));
	TestTrue(TEXT("X ramene dans la salle"), FMath::IsNearlyEqual(Clamped.X, 600.0, 1e-6));
	TestTrue(TEXT("Y ramene dans la salle"), FMath::IsNearlyEqual(Clamped.Y, -400.0, 1e-6));
	TestTrue(TEXT("Z conserve"), FMath::IsNearlyEqual(Clamped.Z, 120.0, 1e-6));

	FString Json;
	TestTrue(TEXT("serialisation"), ScenoRoomJson::ToJson(BlackBox, Json));
	FScenoRoom Reloaded;
	FString Error;
	TestTrue(TEXT("relecture JSON"), ScenoRoomJson::FromJson(Json, Reloaded, Error));
	TestEqual(TEXT("nom relu"), Reloaded.Name, BlackBox.Name);
	TestEqual(TEXT("obstacles relus"), Reloaded.Obstacles.Num(), BlackBox.Obstacles.Num());
	TestTrue(TEXT("largeur relue"), FMath::IsNearlyEqual(Reloaded.WidthCm, 1200.0, 1e-6));

	FScenoRoom Corrupt;
	TestFalse(TEXT("JSON invalide refuse"), ScenoRoomJson::FromJson(TEXT("{"), Corrupt, Error));
	TestFalse(TEXT("format inconnu refuse"),
		ScenoRoomJson::FromJson(TEXT("{\"format\":\"other\",\"version\":1}"), Corrupt, Error));

	FScenoRoom TooSmall = BlackBox;
	TooSmall.WidthCm = 100.0;
	TArray<FString> Warnings;
	TestFalse(TEXT("obstacles hors limites detectes"), ScenoRoomValidation::Validate(TooSmall, Warnings));
	TestTrue(TEXT("avertissement de limites"), Warnings.Num() > 0);

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Room.Persistence — sauvegarde, relecture, suppression et corruption.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRoomPersistenceTest, "Sceno.Room.Persistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoRoomPersistenceTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeRoomTestDirectory(TEXT("RoomPersistence"));
	const FString DatabasePath = Directory / TEXT("room.db");
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;
	if (!TestTrue(TEXT("projet cree"), Manager.NewProject(TEXT("Salle T9"), DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	FScenoDatabase& Database = Manager.GetDatabase();
	const FString ProjectId = Manager.GetProject().Id;

	FScenoRoom Room;
	TestTrue(TEXT("modele charge"), ScenoRoomLibrary::FindTemplate(TEXT("club-15x10"), Room));
	Room.Name = TEXT("Club de test");
	Room.WidthCm = 1450.0;

	TestTrue(TEXT("salle enregistree"), ScenoRoomPersistence::SaveActive(Database, ProjectId, Room, Error));
	FScenoRoom Loaded;
	TestTrue(TEXT("salle relue"), ScenoRoomPersistence::LoadActive(Database, ProjectId, Loaded, Error));
	TestEqual(TEXT("nom relu"), Loaded.Name, Room.Name);
	TestTrue(TEXT("largeur relue"), FMath::IsNearlyEqual(Loaded.WidthCm, 1450.0, 1e-6));
	TestEqual(TEXT("obstacles relus"), Loaded.Obstacles.Num(), Room.Obstacles.Num());

	// Un blob invalide doit etre refuse, pas charge partiellement.
	FScenoStateRepo Repo(Database);
	const FString BadJson = TEXT("{");
	const FTCHARToUTF8 Utf8(*BadJson);
	TArray<uint8> BadPayload;
	BadPayload.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	TestTrue(TEXT("blob corrompu ecrit"), Repo.Save(TEXT("room:active"), ProjectId, TEXT("room"),
		TEXT("{\"version\":1}"), BadPayload));
	TestFalse(TEXT("blob corrompu refuse"), ScenoRoomPersistence::LoadActive(Database, ProjectId, Loaded, Error));

	TestTrue(TEXT("salle effacee"), ScenoRoomPersistence::DeleteActive(Database, ProjectId, Error));
	TestFalse(TEXT("plus de salle active"), ScenoRoomPersistence::LoadActive(Database, ProjectId, Loaded, Error));

	Manager.CloseProject(Error);
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
