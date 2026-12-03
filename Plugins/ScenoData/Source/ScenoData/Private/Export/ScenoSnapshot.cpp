// Copyright Epic Games, Inc. All Rights Reserved.

#include "Export/ScenoSnapshot.h"

#include "Db/ScenoDatabase.h"
#include "Db/ScenoTransaction.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	const TCHAR* SnapshotFormat = TEXT("sceno.snapshot");

	FString ReadSnapshotString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Value;
		Object->TryGetStringField(Field, Value);
		return Value;
	}

	double ReadSnapshotNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Default = 0.0)
	{
		double Value = Default;
		Object->TryGetNumberField(Field, Value);
		return Value;
	}

	bool SceneObjectToJson(const TSharedPtr<FJsonObject>& SceneObject, FString& OutJson)
	{
		OutJson.Empty();
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJson);
		return FJsonSerializer::Serialize(SceneObject.ToSharedRef(), Writer);
	}

	bool ParseSnapshot(const FString& Json, FScenoSnapshotInfo& OutInfo, FScenoSceneSnapshot& OutScene,
		FString& OutError)
	{
		OutInfo = FScenoSnapshotInfo();
		OutScene = FScenoSceneSnapshot();
		OutError.Empty();

		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			OutError = TEXT("JSON de snapshot invalide");
			return false;
		}
		if (ReadSnapshotString(Root, TEXT("format")) != SnapshotFormat)
		{
			OutError = TEXT("format de snapshot inconnu");
			return false;
		}
		if (FMath::RoundToInt(ReadSnapshotNumber(Root, TEXT("version"))) != ScenoSnapshots::CurrentVersion)
		{
			OutError = TEXT("version de snapshot non prise en charge");
			return false;
		}

		OutInfo.Id = ReadSnapshotString(Root, TEXT("id"));
		OutInfo.ProjectId = ReadSnapshotString(Root, TEXT("project_id"));
		OutInfo.Name = ReadSnapshotString(Root, TEXT("name"));
		OutInfo.CreatedAt = static_cast<int64>(ReadSnapshotNumber(Root, TEXT("created_at")));
		if (OutInfo.Id.IsEmpty() || OutInfo.ProjectId.IsEmpty())
		{
			OutError = TEXT("snapshot sans identifiant ou sans projet");
			return false;
		}

		const TSharedPtr<FJsonObject>* SceneObject = nullptr;
		if (!Root->TryGetObjectField(TEXT("scene"), SceneObject) || SceneObject == nullptr
			|| !SceneObject->IsValid())
		{
			OutError = TEXT("snapshot sans objet 'scene'");
			return false;
		}
		FString SceneJson;
		if (!SceneObjectToJson(*SceneObject, SceneJson)
			|| !ScenoSceneJson::FromJson(SceneJson, OutScene, OutError))
		{
			return false;
		}
		if (OutScene.Project.Id != OutInfo.ProjectId)
		{
			OutError = TEXT("le projet du snapshot ne correspond pas a ses metadonnees");
			return false;
		}

		OutInfo.Layers = OutScene.Layers.Num();
		OutInfo.Types = OutScene.Types.Num();
		OutInfo.Fixtures = OutScene.Fixtures.Num();
		OutInfo.Circuits = OutScene.Circuits.Num();
		OutInfo.Cables = OutScene.Cables.Num();
		return true;
	}

	bool ValidateScene(const FScenoSceneSnapshot& Scene, FString& OutError)
	{
		if (Scene.Project.Id.IsEmpty())
		{
			OutError = TEXT("snapshot sans projet");
			return false;
		}
		if (Scene.Layers.Num() == 0)
		{
			OutError = TEXT("snapshot sans calque");
			return false;
		}

		TSet<FString> LayerIds;
		for (const FScenoLayer& Layer : Scene.Layers)
		{
			if (Layer.Id.IsEmpty() || LayerIds.Contains(Layer.Id))
			{
				OutError = TEXT("calque sans identifiant ou duplique dans le snapshot");
				return false;
			}
			if (Layer.ProjectId != Scene.Project.Id)
			{
				OutError = TEXT("calque d'un autre projet dans le snapshot");
				return false;
			}
			LayerIds.Add(Layer.Id);
		}

		TSet<FString> TypeIds;
		for (const FScenoFixtureTypeRow& Type : Scene.Types)
		{
			if (Type.Id.IsEmpty() || TypeIds.Contains(Type.Id))
			{
				OutError = TEXT("type sans identifiant ou duplique dans le snapshot");
				return false;
			}
			TypeIds.Add(Type.Id);
		}

		TSet<FString> CircuitIds;
		for (const FScenoCircuit& Circuit : Scene.Circuits)
		{
			if (Circuit.Id.IsEmpty() || CircuitIds.Contains(Circuit.Id)
				|| Circuit.ProjectId != Scene.Project.Id)
			{
				OutError = TEXT("circuit invalide dans le snapshot");
				return false;
			}
			CircuitIds.Add(Circuit.Id);
		}

		TSet<FString> FixtureIds;
		for (const FScenoFixture& Fixture : Scene.Fixtures)
		{
			if (Fixture.Id.IsEmpty() || FixtureIds.Contains(Fixture.Id))
			{
				OutError = TEXT("fixture sans identifiant ou dupliquee dans le snapshot");
				return false;
			}
			if (Fixture.ProjectId != Scene.Project.Id || !LayerIds.Contains(Fixture.LayerId))
			{
				OutError = TEXT("fixture hors projet ou dans un calque absent du snapshot");
				return false;
			}
			if (!Fixture.TypeId.IsEmpty() && !TypeIds.Contains(Fixture.TypeId))
			{
				OutError = TEXT("fixture avec un type absent du snapshot");
				return false;
			}
			if (!Fixture.CircuitId.IsEmpty() && !CircuitIds.Contains(Fixture.CircuitId))
			{
				OutError = TEXT("fixture avec un circuit absent du snapshot");
				return false;
			}
			FixtureIds.Add(Fixture.Id);
		}

		TSet<FString> CableIds;
		for (const FScenoCable& Cable : Scene.Cables)
		{
			if (Cable.Id.IsEmpty() || CableIds.Contains(Cable.Id)
				|| Cable.ProjectId != Scene.Project.Id
				|| !FixtureIds.Contains(Cable.FromFixture) || !FixtureIds.Contains(Cable.ToFixture))
			{
				OutError = TEXT("cable invalide ou reliant une fixture absente du snapshot");
				return false;
			}
			CableIds.Add(Cable.Id);
		}
		return true;
	}

	FString VectorText(const FVector& Vector)
	{
		return FString::Printf(TEXT("(%.0f, %.0f, %.0f)"), Vector.X, Vector.Y, Vector.Z);
	}
}

const TCHAR* ScenoSnapshots::FormatName()
{
	return SnapshotFormat;
}

FString ScenoSnapshots::GetDirectory(const FString& ProjectId)
{
	return FPaths::ProjectSavedDir() / TEXT("ScenoSnapshots") / ProjectId;
}

bool ScenoSnapshots::Create(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Name, FScenoSnapshotInfo& OutInfo, FString& OutError)
{
	OutInfo = FScenoSnapshotInfo();
	OutError.Empty();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return false;
	}

	FScenoSceneSnapshot Scene;
	if (!ScenoSceneJson::BuildSnapshot(Database, ProjectId, Scene, OutError))
	{
		return false;
	}
	if (!ValidateScene(Scene, OutError))
	{
		return false;
	}
	FString SceneJson;
	if (!ScenoSceneJson::ToJson(Scene, SceneJson, OutError))
	{
		return false;
	}
	TSharedPtr<FJsonObject> SceneObject;
	const TSharedRef<TJsonReader<>> SceneReader = TJsonReaderFactory<>::Create(SceneJson);
	if (!FJsonSerializer::Deserialize(SceneReader, SceneObject) || !SceneObject.IsValid())
	{
		OutError = TEXT("scene du snapshot illisible");
		return false;
	}

	OutInfo.Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	OutInfo.ProjectId = ProjectId;
	OutInfo.Name = Name.TrimStartAndEnd();
	if (OutInfo.Name.IsEmpty())
	{
		OutInfo.Name = TEXT("Snapshot");
	}
	OutInfo.CreatedAt = FDateTime::UtcNow().ToUnixTimestamp();
	OutInfo.Layers = Scene.Layers.Num();
	OutInfo.Types = Scene.Types.Num();
	OutInfo.Fixtures = Scene.Fixtures.Num();
	OutInfo.Circuits = Scene.Circuits.Num();
	OutInfo.Cables = Scene.Cables.Num();

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("format"), SnapshotFormat);
	Root->SetNumberField(TEXT("version"), CurrentVersion);
	Root->SetStringField(TEXT("id"), OutInfo.Id);
	Root->SetStringField(TEXT("project_id"), ProjectId);
	Root->SetStringField(TEXT("name"), OutInfo.Name);
	Root->SetNumberField(TEXT("created_at"), static_cast<double>(OutInfo.CreatedAt));
	Root->SetStringField(TEXT("created_at_iso"), OutInfo.GetDateTime().ToIso8601());
	Root->SetObjectField(TEXT("scene"), SceneObject);

	FString Json;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Json);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutError = TEXT("serialisation du snapshot impossible");
		return false;
	}

	const FString Directory = GetDirectory(ProjectId);
	if (!IFileManager::Get().MakeDirectory(*Directory, true))
	{
		OutError = FString::Printf(TEXT("dossier de snapshots impossible : %s"), *Directory);
		return false;
	}
	OutInfo.Path = Directory / FString::Printf(TEXT("%lld-%s.json"), OutInfo.CreatedAt, *OutInfo.Id);
	const FString Temporary = OutInfo.Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(Json, *Temporary,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("ecriture du snapshot impossible : %s"), *Temporary);
		return false;
	}
	if (!IFileManager::Get().Move(*OutInfo.Path, *Temporary, true, true))
	{
		IFileManager::Get().Delete(*Temporary, false, true, true);
		OutError = FString::Printf(TEXT("renommage du snapshot impossible : %s"), *OutInfo.Path);
		return false;
	}
	return true;
}

int32 ScenoSnapshots::List(const FString& ProjectId, TArray<FScenoSnapshotInfo>& OutInfos,
	TArray<FString>& OutWarnings)
{
	OutInfos.Reset();
	OutWarnings.Reset();
	const FString Directory = GetDirectory(ProjectId);
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.json")), true, false);
	for (const FString& File : Files)
	{
		FString Json;
		const FString Path = Directory / File;
		if (!FFileHelper::LoadFileToString(Json, *Path))
		{
			OutWarnings.Add(FString::Printf(TEXT("snapshot illisible : %s"), *File));
			continue;
		}
		FScenoSnapshotInfo Info;
		FScenoSceneSnapshot Scene;
		FString Error;
		if (!ParseSnapshot(Json, Info, Scene, Error))
		{
			OutWarnings.Add(FString::Printf(TEXT("%s : %s"), *File, *Error));
			continue;
		}
		Info.Path = Path;
		OutInfos.Add(MoveTemp(Info));
	}
	OutInfos.Sort([](const FScenoSnapshotInfo& A, const FScenoSnapshotInfo& B)
	{
		return A.CreatedAt != B.CreatedAt ? A.CreatedAt > B.CreatedAt : A.Name < B.Name;
	});
	return OutInfos.Num();
}

bool ScenoSnapshots::Load(const FString& Path, FScenoSceneSnapshot& OutScene,
	FScenoSnapshotInfo& OutInfo, FString& OutError)
{
	OutScene = FScenoSceneSnapshot();
	OutInfo = FScenoSnapshotInfo();
	OutError.Empty();
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		OutError = FString::Printf(TEXT("lecture du snapshot impossible : %s"), *Path);
		return false;
	}
	if (!ParseSnapshot(Json, OutInfo, OutScene, OutError))
	{
		return false;
	}
	OutInfo.Path = Path;
	return true;
}

bool ScenoSnapshots::Restore(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Path, FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return false;
	}

	FScenoSceneSnapshot Scene;
	FScenoSnapshotInfo Info;
	if (!Load(Path, Scene, Info, OutError))
	{
		return false;
	}
	if (Scene.Project.Id != ProjectId)
	{
		OutError = TEXT("ce snapshot appartient a un autre projet");
		return false;
	}
	if (!ValidateScene(Scene, OutError))
	{
		return false;
	}

	FScenoTransaction Transaction(Database);
	if (!Transaction.IsActive())
	{
		OutError = TEXT("transaction de restauration impossible");
		return false;
	}
	auto Fail = [&Transaction, &OutError](const FString& Message)
	{
		Transaction.Rollback();
		OutError = Message;
		return false;
	};

	FScenoCableRepo Cables(Database);
	TArray<FScenoCable> ExistingCables;
	Cables.ListByProject(ProjectId, ExistingCables);
	for (const FScenoCable& Cable : ExistingCables)
	{
		if (!Cables.Delete(Cable.Id))
		{
			return Fail(FString::Printf(TEXT("suppression du cable %s impossible"), *Cable.Id));
		}
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> ExistingFixtures;
	Fixtures.ListByProject(ProjectId, ExistingFixtures);
	for (const FScenoFixture& Fixture : ExistingFixtures)
	{
		if (!Fixtures.Delete(Fixture.Id))
		{
			return Fail(FString::Printf(TEXT("suppression de la fixture %s impossible"), *Fixture.Id));
		}
	}

	FScenoPowerRepo Power(Database);
	TArray<FScenoCircuit> ExistingCircuits;
	Power.ListByProject(ProjectId, ExistingCircuits);
	for (const FScenoCircuit& Circuit : ExistingCircuits)
	{
		if (!Power.Delete(Circuit.Id))
		{
			return Fail(FString::Printf(TEXT("suppression du circuit %s impossible"), *Circuit.Id));
		}
	}

	FScenoLayerRepo Layers(Database);
	for (const FScenoLayer& Layer : Layers.ListByProject(ProjectId))
	{
		if (!Layers.Delete(Layer.Id))
		{
			return Fail(FString::Printf(TEXT("suppression du calque %s impossible"), *Layer.Id));
		}
	}

	for (FScenoLayer Layer : Scene.Layers)
	{
		if (!Layers.Create(Layer))
		{
			return Fail(FString::Printf(TEXT("creation du calque %s impossible"), *Layer.Id));
		}
	}
	for (FScenoCircuit Circuit : Scene.Circuits)
	{
		if (!Power.Create(Circuit))
		{
			return Fail(FString::Printf(TEXT("creation du circuit %s impossible"), *Circuit.Id));
		}
	}
	// Les types sont globaux et partages par les projets : le snapshot embarque toute
	// la bibliotheque, mais restaurer une scene ne doit pas modifier les fiches qu'aucune
	// de ses fixtures n'utilise. Seuls les types references sont restaures.
	TSet<FString> UsedTypeIds;
	for (const FScenoFixture& Fixture : Scene.Fixtures)
	{
		if (!Fixture.TypeId.IsEmpty())
		{
			UsedTypeIds.Add(Fixture.TypeId);
		}
	}
	for (const FScenoFixtureTypeRow& SnapshotType : Scene.Types)
	{
		if (!UsedTypeIds.Contains(SnapshotType.Id))
		{
			continue;
		}
		FScenoFixtureTypeRow Type = SnapshotType;
		// Le blob GDTF n'est pas dans le JSON de scene (format diffusable) : on conserve
		// celui de la fiche existante au lieu de l'effacer avec une valeur nulle.
		if (Type.GdtfBlob.Num() == 0)
		{
			FScenoFixtureTypeRow Existing;
			if (Fixtures.GetType(Type.Id, Existing))
			{
				Type.GdtfBlob = Existing.GdtfBlob;
			}
		}
		if (!Fixtures.UpsertType(Type))
		{
			return Fail(FString::Printf(TEXT("creation du type %s impossible"), *Type.Id));
		}
	}
	for (FScenoFixture Fixture : Scene.Fixtures)
	{
		if (!Fixtures.Insert(Fixture))
		{
			return Fail(FString::Printf(TEXT("restauration de la fixture %s impossible"), *Fixture.Id));
		}
	}
	for (FScenoCable Cable : Scene.Cables)
	{
		if (!Cables.Create(Cable))
		{
			return Fail(FString::Printf(TEXT("restauration du cable %s impossible"), *Cable.Id));
		}
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	if (!Projects.GetById(ProjectId, Project))
	{
		return Fail(TEXT("projet actuel introuvable"));
	}
	if (!Scene.Project.Name.IsEmpty())
	{
		Project.Name = Scene.Project.Name;
	}
	Project.UpdatedAt = FDateTime::UtcNow().ToUnixTimestamp();
	if (!Projects.Update(Project))
	{
		return Fail(TEXT("mise a jour du projet impossible"));
	}

	if (!Transaction.Commit())
	{
		OutError = TEXT("validation de la restauration impossible");
		return false;
	}
	return true;
}

bool ScenoSnapshots::DeleteFile(const FString& Path, FString& OutError)
{
	OutError.Empty();
	if (Path.IsEmpty() || !IFileManager::Get().FileExists(*Path))
	{
		OutError = TEXT("snapshot introuvable");
		return false;
	}
	if (!IFileManager::Get().Delete(*Path, false, true, true))
	{
		OutError = FString::Printf(TEXT("suppression du snapshot impossible : %s"), *Path);
		return false;
	}
	return true;
}

void ScenoSnapshots::Compare(const FScenoSceneSnapshot& Before, const FScenoSceneSnapshot& After,
	TArray<FString>& OutLines)
{
	OutLines.Reset();
	OutLines.Add(FString::Printf(TEXT("Calques : %d -> %d"), Before.Layers.Num(), After.Layers.Num()));
	OutLines.Add(FString::Printf(TEXT("Types : %d -> %d"), Before.Types.Num(), After.Types.Num()));
	OutLines.Add(FString::Printf(TEXT("Fixtures : %d -> %d"), Before.Fixtures.Num(), After.Fixtures.Num()));
	OutLines.Add(FString::Printf(TEXT("Circuits : %d -> %d"), Before.Circuits.Num(), After.Circuits.Num()));
	OutLines.Add(FString::Printf(TEXT("Cables : %d -> %d"), Before.Cables.Num(), After.Cables.Num()));

	TMap<FString, FScenoLayer> BeforeLayers;
	for (const FScenoLayer& Layer : Before.Layers) { BeforeLayers.Add(Layer.Id, Layer); }
	TMap<FString, FScenoLayer> AfterLayers;
	for (const FScenoLayer& Layer : After.Layers) { AfterLayers.Add(Layer.Id, Layer); }
	for (const TPair<FString, FScenoLayer>& Pair : BeforeLayers)
	{
		if (!AfterLayers.Contains(Pair.Key))
		{
			OutLines.Add(FString::Printf(TEXT("- calque supprime : %s"), *Pair.Value.Name));
		}
	}
	for (const TPair<FString, FScenoLayer>& Pair : AfterLayers)
	{
		if (!BeforeLayers.Contains(Pair.Key))
		{
			OutLines.Add(FString::Printf(TEXT("+ calque ajoute : %s"), *Pair.Value.Name));
		}
	}

	TMap<FString, FScenoFixture> BeforeFixtures;
	for (const FScenoFixture& Fixture : Before.Fixtures) { BeforeFixtures.Add(Fixture.Id, Fixture); }
	TMap<FString, FScenoFixture> AfterFixtures;
	for (const FScenoFixture& Fixture : After.Fixtures) { AfterFixtures.Add(Fixture.Id, Fixture); }
	for (const TPair<FString, FScenoFixture>& Pair : BeforeFixtures)
	{
		if (!AfterFixtures.Contains(Pair.Key))
		{
			OutLines.Add(FString::Printf(TEXT("- fixture supprimee : %s"), *Pair.Key.Left(8)));
		}
	}
	for (const TPair<FString, FScenoFixture>& Pair : AfterFixtures)
	{
		if (!BeforeFixtures.Contains(Pair.Key))
		{
			OutLines.Add(FString::Printf(TEXT("+ fixture ajoutee : %s"), *Pair.Key.Left(8)));
		}
	}
	for (const TPair<FString, FScenoFixture>& Pair : BeforeFixtures)
	{
		const FScenoFixture* Other = AfterFixtures.Find(Pair.Key);
		if (Other == nullptr)
		{
			continue;
		}
		const FScenoFixture& A = Pair.Value;
		if (!A.Location.Equals(Other->Location, 0.1))
		{
			OutLines.Add(FString::Printf(TEXT("~ fixture %s : position %s -> %s"), *A.Id.Left(8),
				*VectorText(A.Location), *VectorText(Other->Location)));
		}
		if (!A.Rotation.Equals(Other->Rotation, 0.1))
		{
			OutLines.Add(FString::Printf(TEXT("~ fixture %s : rotation changee"), *A.Id.Left(8)));
		}
		if (A.TypeId != Other->TypeId || A.DmxMode != Other->DmxMode)
		{
			OutLines.Add(FString::Printf(TEXT("~ fixture %s : type/mode %s/%s -> %s/%s"),
				*A.Id.Left(8), *A.TypeId, *A.DmxMode, *Other->TypeId, *Other->DmxMode));
		}
		if (A.Universe != Other->Universe || A.Address != Other->Address)
		{
			OutLines.Add(FString::Printf(TEXT("~ fixture %s : patch %d.%d -> %d.%d"), *A.Id.Left(8),
				A.Universe, A.Address, Other->Universe, Other->Address));
		}
		if (A.LayerId != Other->LayerId)
		{
			OutLines.Add(FString::Printf(TEXT("~ fixture %s : calque change"), *A.Id.Left(8)));
		}
	}

	TSet<FString> BeforeCables;
	for (const FScenoCable& Cable : Before.Cables) { BeforeCables.Add(Cable.Id); }
	TSet<FString> AfterCables;
	for (const FScenoCable& Cable : After.Cables) { AfterCables.Add(Cable.Id); }
	for (const FString& Id : BeforeCables)
	{
		if (!AfterCables.Contains(Id))
		{
			OutLines.Add(FString::Printf(TEXT("- cable supprime : %s"), *Id.Left(8)));
		}
	}
	for (const FString& Id : AfterCables)
	{
		if (!BeforeCables.Contains(Id))
		{
			OutLines.Add(FString::Printf(TEXT("+ cable ajoute : %s"), *Id.Left(8)));
		}
	}
	if (OutLines.Num() == 5)
	{
		OutLines.Add(TEXT("Aucune difference de scene."));
	}
}

bool ScenoSnapshots::CompareToCurrent(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Path, TArray<FString>& OutLines, FString& OutError)
{
	FScenoSceneSnapshot Current;
	if (!ScenoSceneJson::BuildSnapshot(Database, ProjectId, Current, OutError))
	{
		return false;
	}
	FScenoSceneSnapshot Saved;
	FScenoSnapshotInfo Info;
	if (!Load(Path, Saved, Info, OutError))
	{
		return false;
	}
	Compare(Saved, Current, OutLines);
	return true;
}
