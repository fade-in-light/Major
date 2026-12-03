// Copyright Epic Games, Inc. All Rights Reserved.

#include "Export/ScenoSceneJson.h"

#include "Db/ScenoDatabase.h"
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
	FString ReadString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Value;
		Object->TryGetStringField(Field, Value);
		return Value;
	}

	double ReadNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Default = 0.0)
	{
		double Value = Default;
		Object->TryGetNumberField(Field, Value);
		return Value;
	}

	int32 ReadInt(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, int32 Default = 0)
	{
		return static_cast<int32>(ReadNumber(Object, Field, Default));
	}

	bool ReadBool(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool bDefault = false)
	{
		bool bValue = bDefault;
		Object->TryGetBoolField(Field, bValue);
		return bValue;
	}

	TArray<TSharedPtr<FJsonValue>> VectorToJson(const FVector& Vector)
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		Values.Add(MakeShared<FJsonValueNumber>(Vector.X));
		Values.Add(MakeShared<FJsonValueNumber>(Vector.Y));
		Values.Add(MakeShared<FJsonValueNumber>(Vector.Z));
		return Values;
	}

	TArray<TSharedPtr<FJsonValue>> RotatorToJson(const FRotator& Rotator)
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		Values.Add(MakeShared<FJsonValueNumber>(Rotator.Pitch));
		Values.Add(MakeShared<FJsonValueNumber>(Rotator.Yaw));
		Values.Add(MakeShared<FJsonValueNumber>(Rotator.Roll));
		return Values;
	}

	bool JsonToVector(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field,
		FVector& OutVector, FString& OutError)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object->TryGetArrayField(Field, Values) || Values == nullptr || Values->Num() != 3)
		{
			OutError = FString::Printf(TEXT("champ '%s' : vecteur [x,y,z] attendu"), Field);
			return false;
		}
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;
		if (!(*Values)[0]->TryGetNumber(X) || !(*Values)[1]->TryGetNumber(Y)
			|| !(*Values)[2]->TryGetNumber(Z))
		{
			OutError = FString::Printf(TEXT("champ '%s' : nombres attendus"), Field);
			return false;
		}
		OutVector = FVector(X, Y, Z);
		return true;
	}

	bool JsonToRotator(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field,
		FRotator& OutRotator, FString& OutError)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object->TryGetArrayField(Field, Values) || Values == nullptr || Values->Num() != 3)
		{
			OutError = FString::Printf(TEXT("champ '%s' : rotation [pitch,yaw,roll] attendue"), Field);
			return false;
		}
		double Pitch = 0.0;
		double Yaw = 0.0;
		double Roll = 0.0;
		if (!(*Values)[0]->TryGetNumber(Pitch) || !(*Values)[1]->TryGetNumber(Yaw)
			|| !(*Values)[2]->TryGetNumber(Roll))
		{
			OutError = FString::Printf(TEXT("champ '%s' : nombres attendus"), Field);
			return false;
		}
		OutRotator = FRotator(Pitch, Yaw, Roll);
		return true;
	}

	TSharedPtr<FJsonObject> ProjectToJson(const FScenoProject& Project)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Project.Id);
		Object->SetStringField(TEXT("name"), Project.Name);
		Object->SetNumberField(TEXT("created_at"), static_cast<double>(Project.CreatedAt));
		Object->SetNumberField(TEXT("updated_at"), static_cast<double>(Project.UpdatedAt));
		Object->SetNumberField(TEXT("schema_version"), Project.SchemaVersion);
		return Object;
	}

	TSharedPtr<FJsonObject> LayerToJson(const FScenoLayer& Layer)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Layer.Id);
		Object->SetStringField(TEXT("project_id"), Layer.ProjectId);
		Object->SetStringField(TEXT("name"), Layer.Name);
		Object->SetBoolField(TEXT("visible"), Layer.bVisible);
		Object->SetNumberField(TEXT("sort_order"), Layer.SortOrder);
		Object->SetStringField(TEXT("color"), Layer.Color);
		Object->SetBoolField(TEXT("locked"), Layer.bLocked);
		Object->SetNumberField(TEXT("revision"), Layer.Revision);
		return Object;
	}

	TSharedPtr<FJsonObject> TypeToJson(const FScenoFixtureTypeRow& Type)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Type.Id);
		Object->SetStringField(TEXT("name"), Type.Name);
		Object->SetStringField(TEXT("manufacturer"), Type.Manufacturer);
		Object->SetStringField(TEXT("category"), Type.Category);
		Object->SetNumberField(TEXT("footprint"), Type.Footprint);
		Object->SetStringField(TEXT("modes"), Type.ModesJson);
		Object->SetNumberField(TEXT("width_cm"), Type.WidthCm);
		Object->SetNumberField(TEXT("height_cm"), Type.HeightCm);
		Object->SetNumberField(TEXT("depth_cm"), Type.DepthCm);
		Object->SetNumberField(TEXT("weight_kg"), Type.WeightKg);
		Object->SetNumberField(TEXT("power_watts"), Type.PowerWatts);
		Object->SetStringField(TEXT("connectors"), Type.Connectors);
		return Object;
	}

	TSharedPtr<FJsonObject> FixtureToJson(const FScenoFixture& Fixture)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Fixture.Id);
		Object->SetStringField(TEXT("project_id"), Fixture.ProjectId);
		Object->SetStringField(TEXT("layer_id"), Fixture.LayerId);
		Object->SetStringField(TEXT("type_id"), Fixture.TypeId);
		Object->SetStringField(TEXT("dmx_mode"), Fixture.DmxMode);
		Object->SetNumberField(TEXT("universe"), Fixture.Universe);
		Object->SetNumberField(TEXT("address"), Fixture.Address);
		Object->SetArrayField(TEXT("location_cm"), VectorToJson(Fixture.Location));
		Object->SetArrayField(TEXT("rotation_deg"), RotatorToJson(Fixture.Rotation));
		Object->SetStringField(TEXT("circuit_id"), Fixture.CircuitId);
		Object->SetStringField(TEXT("meta"), Fixture.MetaJson);
		Object->SetNumberField(TEXT("revision"), Fixture.Revision);
		return Object;
	}

	TSharedPtr<FJsonObject> CircuitToJson(const FScenoCircuit& Circuit)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Circuit.Id);
		Object->SetStringField(TEXT("project_id"), Circuit.ProjectId);
		Object->SetStringField(TEXT("name"), Circuit.Name);
		Object->SetStringField(TEXT("phase"), Circuit.Phase);
		Object->SetNumberField(TEXT("voltage"), Circuit.Voltage);
		Object->SetNumberField(TEXT("breaker_amps"), Circuit.BreakerAmps);
		Object->SetNumberField(TEXT("cos_phi"), Circuit.CosPhi);
		Object->SetNumberField(TEXT("revision"), Circuit.Revision);
		return Object;
	}

	TSharedPtr<FJsonObject> CableToJson(const FScenoCable& Cable)
	{
		TSharedPtr<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("id"), Cable.Id);
		Object->SetStringField(TEXT("project_id"), Cable.ProjectId);
		Object->SetStringField(TEXT("from_fixture"), Cable.FromFixture);
		Object->SetStringField(TEXT("to_fixture"), Cable.ToFixture);
		Object->SetStringField(TEXT("connector"), Cable.Connector);
		Object->SetNumberField(TEXT("length_m"), Cable.LengthM);
		Object->SetStringField(TEXT("notes"), Cable.Notes);
		Object->SetStringField(TEXT("label"), Cable.Label);
		Object->SetNumberField(TEXT("revision"), Cable.Revision);
		return Object;
	}

	bool ReadProject(const TSharedPtr<FJsonObject>& Object, FScenoProject& OutProject)
	{
		OutProject.Id = ReadString(Object, TEXT("id"));
		OutProject.Name = ReadString(Object, TEXT("name"));
		OutProject.CreatedAt = static_cast<int64>(ReadNumber(Object, TEXT("created_at")));
		OutProject.UpdatedAt = static_cast<int64>(ReadNumber(Object, TEXT("updated_at")));
		OutProject.SchemaVersion = ReadInt(Object, TEXT("schema_version"));
		return !OutProject.Id.IsEmpty();
	}

	FScenoLayer ReadLayer(const TSharedPtr<FJsonObject>& Object)
	{
		FScenoLayer Layer;
		Layer.Id = ReadString(Object, TEXT("id"));
		Layer.ProjectId = ReadString(Object, TEXT("project_id"));
		Layer.Name = ReadString(Object, TEXT("name"));
		Layer.bVisible = ReadBool(Object, TEXT("visible"), true);
		Layer.SortOrder = ReadInt(Object, TEXT("sort_order"));
		Layer.Color = ReadString(Object, TEXT("color"));
		Layer.bLocked = ReadBool(Object, TEXT("locked"));
		Layer.Revision = ReadInt(Object, TEXT("revision"));
		return Layer;
	}

	FScenoFixtureTypeRow ReadType(const TSharedPtr<FJsonObject>& Object)
	{
		FScenoFixtureTypeRow Type;
		Type.Id = ReadString(Object, TEXT("id"));
		Type.Name = ReadString(Object, TEXT("name"));
		Type.Manufacturer = ReadString(Object, TEXT("manufacturer"));
		Type.Category = ReadString(Object, TEXT("category"));
		Type.Footprint = ReadInt(Object, TEXT("footprint"));
		Type.ModesJson = ReadString(Object, TEXT("modes"));
		Type.WidthCm = ReadNumber(Object, TEXT("width_cm"));
		Type.HeightCm = ReadNumber(Object, TEXT("height_cm"));
		Type.DepthCm = ReadNumber(Object, TEXT("depth_cm"));
		Type.WeightKg = ReadNumber(Object, TEXT("weight_kg"));
		Type.PowerWatts = ReadNumber(Object, TEXT("power_watts"));
		Type.Connectors = ReadString(Object, TEXT("connectors"));
		return Type;
	}

	bool ReadFixture(const TSharedPtr<FJsonObject>& Object, FScenoFixture& OutFixture, FString& OutError)
	{
		OutFixture.Id = ReadString(Object, TEXT("id"));
		OutFixture.ProjectId = ReadString(Object, TEXT("project_id"));
		OutFixture.LayerId = ReadString(Object, TEXT("layer_id"));
		OutFixture.TypeId = ReadString(Object, TEXT("type_id"));
		OutFixture.DmxMode = ReadString(Object, TEXT("dmx_mode"));
		OutFixture.Universe = ReadInt(Object, TEXT("universe"), 1);
		OutFixture.Address = ReadInt(Object, TEXT("address"), 1);
		OutFixture.CircuitId = ReadString(Object, TEXT("circuit_id"));
		OutFixture.MetaJson = ReadString(Object, TEXT("meta"));
		OutFixture.Revision = ReadInt(Object, TEXT("revision"));
		return !OutFixture.Id.IsEmpty()
			&& JsonToVector(Object, TEXT("location_cm"), OutFixture.Location, OutError)
			&& JsonToRotator(Object, TEXT("rotation_deg"), OutFixture.Rotation, OutError);
	}

	FScenoCircuit ReadCircuit(const TSharedPtr<FJsonObject>& Object)
	{
		FScenoCircuit Circuit;
		Circuit.Id = ReadString(Object, TEXT("id"));
		Circuit.ProjectId = ReadString(Object, TEXT("project_id"));
		Circuit.Name = ReadString(Object, TEXT("name"));
		Circuit.Phase = ReadString(Object, TEXT("phase"));
		Circuit.Voltage = ReadNumber(Object, TEXT("voltage"), 230.0);
		Circuit.BreakerAmps = ReadNumber(Object, TEXT("breaker_amps"), 16.0);
		Circuit.CosPhi = ReadNumber(Object, TEXT("cos_phi"), 0.95);
		Circuit.Revision = ReadInt(Object, TEXT("revision"));
		return Circuit;
	}

	FScenoCable ReadCable(const TSharedPtr<FJsonObject>& Object)
	{
		FScenoCable Cable;
		Cable.Id = ReadString(Object, TEXT("id"));
		Cable.ProjectId = ReadString(Object, TEXT("project_id"));
		Cable.FromFixture = ReadString(Object, TEXT("from_fixture"));
		Cable.ToFixture = ReadString(Object, TEXT("to_fixture"));
		Cable.Connector = ReadString(Object, TEXT("connector"));
		Cable.LengthM = ReadNumber(Object, TEXT("length_m"));
		Cable.Notes = ReadString(Object, TEXT("notes"));
		Cable.Revision = ReadInt(Object, TEXT("revision"));
		return Cable;
	}

	bool ReadObjectArray(const TSharedPtr<FJsonObject>& Root, const TCHAR* Field,
		TFunctionRef<void(const TSharedPtr<FJsonObject>&)> ReadOne, FString& OutError)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Root->TryGetArrayField(Field, Values) || Values == nullptr)
		{
			OutError = FString::Printf(TEXT("champ '%s' : tableau attendu"), Field);
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
			if (!Object.IsValid())
			{
				OutError = FString::Printf(TEXT("champ '%s' : objet attendu"), Field);
				return false;
			}
			ReadOne(Object);
		}
		return true;
	}
}

const TCHAR* ScenoSceneJson::FormatName()
{
	return TEXT("sceno.scene");
}

bool ScenoSceneJson::BuildSnapshot(FScenoDatabase& Database, const FString& ProjectId,
	FScenoSceneSnapshot& OutSnapshot, FString& OutError)
{
	OutSnapshot = FScenoSceneSnapshot();
	OutError.Reset();

	FScenoProjectRepo Projects(Database);
	if (!Projects.GetById(ProjectId, OutSnapshot.Project))
	{
		OutError = FString::Printf(TEXT("projet introuvable : %s"), *ProjectId);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	OutSnapshot.Layers = Layers.ListByProject(ProjectId);

	FScenoFixtureRepo Fixtures(Database);
	Fixtures.ListTypes(OutSnapshot.Types);
	Fixtures.ListByProject(ProjectId, OutSnapshot.Fixtures);

	FScenoPowerRepo Power(Database);
	Power.ListByProject(ProjectId, OutSnapshot.Circuits);

	FScenoCableRepo Cables(Database);
	Cables.ListByProject(ProjectId, OutSnapshot.Cables);
	return true;
}

bool ScenoSceneJson::ToJson(const FScenoSceneSnapshot& Snapshot, FString& OutJson,
	FString& OutError)
{
	OutJson.Reset();
	OutError.Reset();
	if (Snapshot.Project.Id.IsEmpty())
	{
		OutError = TEXT("instantane sans projet");
		return false;
	}

	TSharedPtr<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("format"), FormatName());
	Root->SetNumberField(TEXT("version"), CurrentVersion);
	Root->SetStringField(TEXT("exported_at"), FDateTime::Now().ToIso8601());
	Root->SetObjectField(TEXT("project"), ProjectToJson(Snapshot.Project));

	TArray<TSharedPtr<FJsonValue>> LayerValues;
	for (const FScenoLayer& Layer : Snapshot.Layers)
	{
		LayerValues.Add(MakeShared<FJsonValueObject>(LayerToJson(Layer)));
	}
	Root->SetArrayField(TEXT("layers"), LayerValues);

	TArray<TSharedPtr<FJsonValue>> TypeValues;
	for (const FScenoFixtureTypeRow& Type : Snapshot.Types)
	{
		TypeValues.Add(MakeShared<FJsonValueObject>(TypeToJson(Type)));
	}
	Root->SetArrayField(TEXT("fixture_types"), TypeValues);

	TArray<TSharedPtr<FJsonValue>> FixtureValues;
	for (const FScenoFixture& Fixture : Snapshot.Fixtures)
	{
		FixtureValues.Add(MakeShared<FJsonValueObject>(FixtureToJson(Fixture)));
	}
	Root->SetArrayField(TEXT("fixtures"), FixtureValues);

	TArray<TSharedPtr<FJsonValue>> CircuitValues;
	for (const FScenoCircuit& Circuit : Snapshot.Circuits)
	{
		CircuitValues.Add(MakeShared<FJsonValueObject>(CircuitToJson(Circuit)));
	}
	Root->SetArrayField(TEXT("circuits"), CircuitValues);

	TArray<TSharedPtr<FJsonValue>> CableValues;
	for (const FScenoCable& Cable : Snapshot.Cables)
	{
		CableValues.Add(MakeShared<FJsonValueObject>(CableToJson(Cable)));
	}
	Root->SetArrayField(TEXT("cables"), CableValues);

	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&OutJson);
	if (!FJsonSerializer::Serialize(Root.ToSharedRef(), Writer))
	{
		OutError = TEXT("serialisation JSON impossible");
		return false;
	}
	return true;
}

bool ScenoSceneJson::FromJson(const FString& Json, FScenoSceneSnapshot& OutSnapshot,
	FString& OutError)
{
	OutSnapshot = FScenoSceneSnapshot();
	OutError.Reset();

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("JSON invalide");
		return false;
	}
	if (ReadString(Root, TEXT("format")) != FormatName())
	{
		OutError = FString::Printf(TEXT("format inconnu (attendu %s)"), FormatName());
		return false;
	}
	const int32 Version = ReadInt(Root, TEXT("version"));
	if (Version != CurrentVersion)
	{
		OutError = FString::Printf(TEXT("version %d non prise en charge (attendu %d)"),
			Version, CurrentVersion);
		return false;
	}

	const TSharedPtr<FJsonObject>* ProjectObject = nullptr;
	if (!Root->TryGetObjectField(TEXT("project"), ProjectObject) || ProjectObject == nullptr
		|| !ProjectObject->IsValid() || !ReadProject(*ProjectObject, OutSnapshot.Project))
	{
		OutError = TEXT("objet 'project' manquant ou sans identifiant");
		return false;
	}

	if (!ReadObjectArray(Root, TEXT("layers"), [&OutSnapshot](const TSharedPtr<FJsonObject>& Object)
		{
			OutSnapshot.Layers.Add(ReadLayer(Object));
		}, OutError))
	{
		return false;
	}
	if (!ReadObjectArray(Root, TEXT("fixture_types"),
		[&OutSnapshot](const TSharedPtr<FJsonObject>& Object)
		{
			OutSnapshot.Types.Add(ReadType(Object));
		}, OutError))
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* FixtureValues = nullptr;
	if (!Root->TryGetArrayField(TEXT("fixtures"), FixtureValues) || FixtureValues == nullptr)
	{
		OutError = TEXT("champ 'fixtures' : tableau attendu");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *FixtureValues)
	{
		const TSharedPtr<FJsonObject> Object = Value.IsValid() ? Value->AsObject() : nullptr;
		if (!Object.IsValid())
		{
			OutError = TEXT("champ 'fixtures' : objet attendu");
			return false;
		}
		FScenoFixture Fixture;
		if (!ReadFixture(Object, Fixture, OutError))
		{
			if (OutError.IsEmpty())
			{
				OutError = TEXT("fixture sans identifiant");
			}
			return false;
		}
		OutSnapshot.Fixtures.Add(Fixture);
	}
	if (!ReadObjectArray(Root, TEXT("circuits"),
		[&OutSnapshot](const TSharedPtr<FJsonObject>& Object)
		{
			OutSnapshot.Circuits.Add(ReadCircuit(Object));
		}, OutError))
	{
		return false;
	}
	if (!ReadObjectArray(Root, TEXT("cables"),
		[&OutSnapshot](const TSharedPtr<FJsonObject>& Object)
		{
			OutSnapshot.Cables.Add(ReadCable(Object));
		}, OutError))
	{
		return false;
	}

	return OutError.IsEmpty();
}

bool ScenoSceneJson::WriteFile(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Path, FString& OutError)
{
	FScenoSceneSnapshot Snapshot;
	if (!BuildSnapshot(Database, ProjectId, Snapshot, OutError))
	{
		return false;
	}
	FString Json;
	if (!ToJson(Snapshot, Json, OutError))
	{
		return false;
	}

	const FString Directory = FPaths::GetPath(Path);
	if (!Directory.IsEmpty() && !IFileManager::Get().DirectoryExists(*Directory)
		&& !IFileManager::Get().MakeDirectory(*Directory, true))
	{
		OutError = FString::Printf(TEXT("dossier d'export impossible : %s"), *Directory);
		return false;
	}

	// Ecriture atomique : un JSON tronque ne doit jamais remplacer un export precedent.
	const FString Temporary = Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(Json, *Temporary,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("ecriture JSON impossible : %s"), *Temporary);
		return false;
	}
	if (!IFileManager::Get().Move(*Path, *Temporary, true, true))
	{
		IFileManager::Get().Delete(*Temporary, false, true, true);
		OutError = FString::Printf(TEXT("renommage JSON impossible : %s"), *Path);
		return false;
	}
	return true;
}

bool ScenoSceneJson::ReadFile(const FString& Path, FScenoSceneSnapshot& OutSnapshot,
	FString& OutError)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		OutError = FString::Printf(TEXT("lecture JSON impossible : %s"), *Path);
		return false;
	}
	return FromJson(Json, OutSnapshot, OutError);
}
