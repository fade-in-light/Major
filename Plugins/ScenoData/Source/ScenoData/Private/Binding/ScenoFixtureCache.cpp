// Copyright Epic Games, Inc. All Rights Reserved.

#include "Binding/ScenoFixtureCache.h"

#include "Binding/ScenoChangeBus.h"
#include "Db/ScenoDatabase.h"
#include "GameFramework/Actor.h"
#include "Repo/ScenoFixtureRepo.h"

namespace
{
	FString ReadValue(const FScenoEntityEdit& Edit, FName Field)
	{
		if (const FString* Value = Edit.CreatedValues.Find(Field))
		{
			return *Value;
		}
		for (const FScenoFieldChange& Change : Edit.Changes)
		{
			if (Change.Field == Field)
			{
				return Change.NewValue;
			}
		}
		return FString();
	}
}

FScenoFixtureCache::FScenoFixtureCache(FScenoDatabase& InDatabase)
	: Repo(new FScenoFixtureRepo(InDatabase))
{
}

int32 FScenoFixtureCache::Reload(const FString& ProjectId)
{
	Fixtures.Reset();
	TArray<FScenoFixture> Loaded;
	Repo->ListByProject(ProjectId, Loaded);
	for (const FScenoFixture& Fixture : Loaded)
	{
		Fixtures.Add(Fixture.Id, Fixture);
		ApplyToActor(Fixture.Id, Fixture);
	}
	return Fixtures.Num();
}

void FScenoFixtureCache::ApplyChangeSet(const FScenoChangeSet& ChangeSet)
{
	if (ChangeSet.Kind != EScenoEntityKind::Fixture)
	{
		return;
	}

	for (const FScenoEntityEdit& Edit : ChangeSet.Entities)
	{
		if (Edit.Operation == EScenoEditOperation::Delete)
		{
			Fixtures.Remove(Edit.EntityId);
			if (const TWeakObjectPtr<AActor>* Actor = BoundActors.Find(Edit.EntityId))
			{
				if (AActor* Bound = Actor->Get())
				{
					Bound->SetActorHiddenInGame(true);
				}
			}
			continue;
		}

		if (Edit.Operation == EScenoEditOperation::Create)
		{
			FScenoFixture Fixture;
			Fixture.Id = Edit.EntityId;
			Fixture.ProjectId = ReadValue(Edit, TEXT("project_id"));
			Fixture.LayerId = ReadValue(Edit, TEXT("layer_id"));
			Fixture.TypeId = ReadValue(Edit, TEXT("type_id"));
			Fixture.DmxMode = ReadValue(Edit, TEXT("dmx_mode"));
			Fixture.Universe = FCString::Atoi(*ReadValue(Edit, TEXT("universe")));
			Fixture.Address = FCString::Atoi(*ReadValue(Edit, TEXT("address")));
			Fixture.Location.X = FCString::Atof(*ReadValue(Edit, TEXT("pos_x")));
			Fixture.Location.Y = FCString::Atof(*ReadValue(Edit, TEXT("pos_y")));
			Fixture.Location.Z = FCString::Atof(*ReadValue(Edit, TEXT("pos_z")));
			Fixture.Rotation.Pitch = FCString::Atof(*ReadValue(Edit, TEXT("rot_pitch")));
			Fixture.Rotation.Yaw = FCString::Atof(*ReadValue(Edit, TEXT("rot_yaw")));
			Fixture.Rotation.Roll = FCString::Atof(*ReadValue(Edit, TEXT("rot_roll")));
			Fixture.MetaJson = ReadValue(Edit, TEXT("meta_json"));
			Fixture.Revision = ChangeSet.Revision;
			Fixtures.Add(Fixture.Id, Fixture);
			if (const TWeakObjectPtr<AActor>* Actor = BoundActors.Find(Edit.EntityId))
			{
				if (AActor* Bound = Actor->Get())
				{
					Bound->SetActorHiddenInGame(false);
				}
			}
			ApplyToActor(Fixture.Id, Fixture);
			continue;
		}

		FScenoFixture* Existing = Fixtures.Find(Edit.EntityId);
		if (Existing == nullptr)
		{
			// Une vue peut recevoir un change set avant son chargement initial : on ignore
			// la modification partielle plutot que d'inventer une fixture.
			continue;
		}

		for (const FScenoFieldChange& Change : Edit.Changes)
		{
			if (Change.Field == TEXT("universe")) { Existing->Universe = FCString::Atoi(*Change.NewValue); }
			else if (Change.Field == TEXT("address")) { Existing->Address = FCString::Atoi(*Change.NewValue); }
			else if (Change.Field == TEXT("pos_x")) { Existing->Location.X = FCString::Atof(*Change.NewValue); }
			else if (Change.Field == TEXT("pos_y")) { Existing->Location.Y = FCString::Atof(*Change.NewValue); }
			else if (Change.Field == TEXT("pos_z")) { Existing->Location.Z = FCString::Atof(*Change.NewValue); }
			else if (Change.Field == TEXT("rot_pitch")) { Existing->Rotation.Pitch = FCString::Atof(*Change.NewValue); }
			else if (Change.Field == TEXT("rot_yaw")) { Existing->Rotation.Yaw = FCString::Atof(*Change.NewValue); }
			else if (Change.Field == TEXT("rot_roll")) { Existing->Rotation.Roll = FCString::Atof(*Change.NewValue); }
			else if (Change.Field == TEXT("layer_id")) { Existing->LayerId = Change.NewValue; }
			else if (Change.Field == TEXT("type_id")) { Existing->TypeId = Change.NewValue; }
			else if (Change.Field == TEXT("dmx_mode")) { Existing->DmxMode = Change.NewValue; }
			else if (Change.Field == TEXT("meta_json")) { Existing->MetaJson = Change.NewValue; }
			else if (Change.Field == TEXT("revision")) { Existing->Revision = FCString::Atoi(*Change.NewValue); }
		}
		if (Existing->Revision < ChangeSet.Revision)
		{
			Existing->Revision = ChangeSet.Revision;
		}
		ApplyToActor(Edit.EntityId, *Existing);
	}
}

const FScenoFixture* FScenoFixtureCache::Find(const FString& FixtureId) const
{
	return Fixtures.Find(FixtureId);
}

void FScenoFixtureCache::Clear()
{
	Fixtures.Reset();
	BoundActors.Reset();
}

FDelegateHandle FScenoFixtureCache::AttachToBus(FScenoChangeBus& InBus)
{
	DetachFromBus();
	Bus = &InBus;
	BusHandle = InBus.Subscribe(FScenoChangeBus::AllChannel,
		FScenoChangeDelegate::FDelegate::CreateRaw(this, &FScenoFixtureCache::ApplyChangeSet));
	return BusHandle;
}

void FScenoFixtureCache::DetachFromBus()
{
	if (Bus != nullptr && BusHandle.IsValid())
	{
		Bus->Unsubscribe(FScenoChangeBus::AllChannel, BusHandle);
	}
	Bus = nullptr;
	BusHandle.Reset();
}

void FScenoFixtureCache::BindActor(const FString& FixtureId, AActor* Actor)
{
	if (Actor == nullptr)
	{
		return;
	}
	BoundActors.Add(FixtureId, Actor);
	if (const FScenoFixture* Fixture = Fixtures.Find(FixtureId))
	{
		Actor->SetActorLocationAndRotation(Fixture->Location, Fixture->Rotation);
	}
}

void FScenoFixtureCache::UnbindActor(const FString& FixtureId)
{
	BoundActors.Remove(FixtureId);
}

void FScenoFixtureCache::ApplyToActor(const FString& FixtureId, const FScenoFixture& Fixture)
{
	if (const TWeakObjectPtr<AActor>* Actor = BoundActors.Find(FixtureId))
	{
		if (AActor* Bound = Actor->Get())
		{
			Bound->SetActorLocationAndRotation(Fixture.Location, Fixture.Rotation);
		}
	}
}
