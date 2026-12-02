// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoSceneCommands.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoGroupRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Scene/ScenoSceneModel.h"
#include "ScenoDataLog.h"

namespace
{
	FString AsInt(int32 Value) { return FString::FromInt(Value); }
	FString AsBool(bool Value) { return Value ? TEXT("1") : TEXT("0"); }

	/** Valeurs completes d'une ligne de calque : necessaires pour recreer la ligne a l'undo. */
	TMap<FName, FString> LayerRowValues(const FScenoLayer& Layer)
	{
		TMap<FName, FString> Values;
		Values.Add(TEXT("project_id"), Layer.ProjectId);
		Values.Add(TEXT("name"), Layer.Name);
		Values.Add(TEXT("visible"), AsBool(Layer.bVisible));
		Values.Add(TEXT("sort_order"), AsInt(Layer.SortOrder));
		Values.Add(TEXT("color"), Layer.Color);
		Values.Add(TEXT("locked"), AsBool(Layer.bLocked));
		return Values;
	}

	TMap<FName, FString> GroupRowValues(const FScenoGroup& Group)
	{
		TMap<FName, FString> Values;
		Values.Add(TEXT("project_id"), Group.ProjectId);
		Values.Add(TEXT("name"), Group.Name);
		Values.Add(TEXT("sort_order"), AsInt(Group.SortOrder));
		return Values;
	}
}

FScenoSceneCommands::FScenoSceneCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus)
	: Database(InDatabase)
	, Bus(InBus)
{
}

void FScenoSceneCommands::Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin)
{
	FScenoChangeSet Published = ChangeSet;
	Published.Origin = Origin;

	if (UndoStack != nullptr)
	{
		UndoStack->Record(Published);
	}
	Bus.Publish(Published);
}

// ---------------------------------------------------------------------------
// Calques
// ---------------------------------------------------------------------------

EScenoCommandStatus FScenoSceneCommands::CreateLayer(FScenoLayer& InOutLayer,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (InOutLayer.ProjectId.IsEmpty())
	{
		OutError = TEXT("calque sans projet");
		return EScenoCommandStatus::Rejected;
	}
	if (InOutLayer.Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom de calque vide");
		return EScenoCommandStatus::Rejected;
	}
	if (!FScenoSceneModel::IsValidColor(InOutLayer.Color))
	{
		OutError = FString::Printf(TEXT("couleur invalide (%s) : format #RRGGBB attendu"),
			*InOutLayer.Color);
		return EScenoCommandStatus::Rejected;
	}

	FScenoLayerRepo Layers(Database);
	if (!Layers.Create(InOutLayer))
	{
		OutError = FString::Printf(TEXT("creation impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Layer);
	TArray<FScenoFieldChange> NoChanges;
	ChangeSet.AddCreatedEntity(InOutLayer.Id, MoveTemp(NoChanges), LayerRowValues(InOutLayer));
	Record(ChangeSet, Origin);

	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] calque cree : %s (%s)"),
		*InOutLayer.Name, *InOutLayer.Id);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::RenameLayer(const FString& LayerId, const FString& Name,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom de calque vide");
		return EScenoCommandStatus::Rejected;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return EScenoCommandStatus::NotFound;
	}
	if (Layer.bLocked)
	{
		OutError = FString::Printf(TEXT("calque verrouille, renommage refuse : %s"), *Layer.Name);
		return EScenoCommandStatus::Rejected;
	}

	const FString CleanName = Name.TrimStartAndEnd();
	if (Layer.Name == CleanName)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("name"), Layer.Name, CleanName));
	Layer.Name = CleanName;
	if (!Layers.Update(Layer))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Layer);
	ChangeSet.AddEntity(LayerId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::SetLayerVisible(const FString& LayerId, bool bVisible,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return EScenoCommandStatus::NotFound;
	}

	// Verrouiller protege le contenu, pas la vue : masquer reste permis sur un calque verrouille.
	if (Layer.bVisible == bVisible)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("visible"), AsBool(Layer.bVisible), AsBool(bVisible)));
	Layer.bVisible = bVisible;
	if (!Layers.Update(Layer))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Layer);
	ChangeSet.AddEntity(LayerId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::SetLayerLocked(const FString& LayerId, bool bLocked,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return EScenoCommandStatus::NotFound;
	}

	if (Layer.bLocked == bLocked)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("locked"), AsBool(Layer.bLocked), AsBool(bLocked)));
	Layer.bLocked = bLocked;
	if (!Layers.Update(Layer))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Layer);
	ChangeSet.AddEntity(LayerId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::SetLayerColor(const FString& LayerId, const FString& Color,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (!FScenoSceneModel::IsValidColor(Color))
	{
		OutError = FString::Printf(TEXT("couleur invalide (%s) : format #RRGGBB attendu"), *Color);
		return EScenoCommandStatus::Rejected;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return EScenoCommandStatus::NotFound;
	}
	if (Layer.bLocked)
	{
		OutError = FString::Printf(TEXT("calque verrouille, couleur refusee : %s"), *Layer.Name);
		return EScenoCommandStatus::Rejected;
	}

	const FString CleanColor = Color.ToUpper();
	if (Layer.Color.Equals(CleanColor, ESearchCase::IgnoreCase))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("color"), Layer.Color, CleanColor));
	Layer.Color = CleanColor;
	if (!Layers.Update(Layer))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Layer);
	ChangeSet.AddEntity(LayerId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::SetLayerOrder(const FString& LayerId, int32 SortOrder,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return EScenoCommandStatus::NotFound;
	}
	if (Layer.bLocked)
	{
		OutError = FString::Printf(TEXT("calque verrouille, ordre refuse : %s"), *Layer.Name);
		return EScenoCommandStatus::Rejected;
	}
	if (Layer.SortOrder == SortOrder)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("sort_order"), AsInt(Layer.SortOrder), AsInt(SortOrder)));
	Layer.SortOrder = SortOrder;
	if (!Layers.Update(Layer))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Layer);
	ChangeSet.AddEntity(LayerId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::DeleteLayer(const FString& LayerId,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return EScenoCommandStatus::NotFound;
	}
	if (Layer.bLocked)
	{
		OutError = FString::Printf(TEXT("calque verrouille, suppression refusee : %s"), *Layer.Name);
		return EScenoCommandStatus::Rejected;
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> InLayer;
	const int32 Attached = Fixtures.ListByLayer(LayerId, InLayer);
	if (Attached > 0)
	{
		OutError = FString::Printf(
			TEXT("calque non vide (%d fixture(s)) : deplacer les fixtures avant de supprimer"), Attached);
		return EScenoCommandStatus::Rejected;
	}

	const TMap<FName, FString> RowValues = LayerRowValues(Layer);
	if (!Layers.Delete(LayerId))
	{
		OutError = FString::Printf(TEXT("suppression impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Layer);
	ChangeSet.AddRemovedEntity(LayerId, RowValues);
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

// ---------------------------------------------------------------------------
// Rangement
// ---------------------------------------------------------------------------

EScenoCommandStatus FScenoSceneCommands::AssignFixturesToLayer(const TArray<FString>& FixtureIds,
	const FString& LayerId, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return EScenoCommandStatus::NotFound;
	}
	if (Layer.bLocked)
	{
		OutError = FString::Printf(TEXT("calque verrouille, rangement refuse : %s"), *Layer.Name);
		return EScenoCommandStatus::Rejected;
	}
	if (FixtureIds.Num() == 0)
	{
		OutError = TEXT("aucune fixture a ranger");
		return EScenoCommandStatus::Rejected;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Fixture);
	int32 Moved = 0;

	for (const FString& FixtureId : FixtureIds)
	{
		FScenoFixture Fixture;
		if (!Fixtures.GetById(FixtureId, Fixture))
		{
			continue;
		}
		if (Fixture.LayerId == LayerId)
		{
			continue;
		}

		TArray<FScenoFieldChange> Changes;
		Changes.Add(FScenoFieldChange(TEXT("layer_id"), Fixture.LayerId, LayerId));
		const int32 OldRevision = Fixture.Revision;
		Fixture.LayerId = LayerId;
		if (!Fixtures.Update(Fixture))
		{
			OutError = FString::Printf(TEXT("ecriture impossible sur %s : %s"),
				*FixtureId, *Database.GetLastError());
			return EScenoCommandStatus::Error;
		}
		Changes.Add(FScenoFieldChange(TEXT("revision"),
			AsInt(OldRevision), AsInt(Fixture.Revision)));
		ChangeSet.AddEntity(FixtureId, MoveTemp(Changes));
		++Moved;
	}

	if (Moved == 0)
	{
		OutError = TEXT("aucune fixture a deplacer");
		return EScenoCommandStatus::Applied;
	}

	Record(ChangeSet, Origin);
	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] %d fixture(s) rangee(s) dans %s"),
		Moved, *Layer.Name);
	return EScenoCommandStatus::Applied;
}

// ---------------------------------------------------------------------------
// Groupes
// ---------------------------------------------------------------------------

EScenoCommandStatus FScenoSceneCommands::CreateGroup(FScenoGroup& InOutGroup,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (InOutGroup.ProjectId.IsEmpty())
	{
		OutError = TEXT("groupe sans projet");
		return EScenoCommandStatus::Rejected;
	}
	if (InOutGroup.Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom de groupe vide");
		return EScenoCommandStatus::Rejected;
	}

	FScenoGroupRepo Groups(Database);
	if (!Groups.Create(InOutGroup))
	{
		OutError = FString::Printf(TEXT("creation impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Group);
	TArray<FScenoFieldChange> NoChanges;
	ChangeSet.AddCreatedEntity(InOutGroup.Id, MoveTemp(NoChanges), GroupRowValues(InOutGroup));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::RenameGroup(const FString& GroupId, const FString& Name,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom de groupe vide");
		return EScenoCommandStatus::Rejected;
	}

	FScenoGroupRepo Groups(Database);
	FScenoGroup Group;
	if (!Groups.GetById(GroupId, Group))
	{
		OutError = FString::Printf(TEXT("groupe introuvable : %s"), *GroupId);
		return EScenoCommandStatus::NotFound;
	}

	const FString CleanName = Name.TrimStartAndEnd();
	if (Group.Name == CleanName)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("name"), Group.Name, CleanName));
	Group.Name = CleanName;
	if (!Groups.Update(Group))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Group);
	ChangeSet.AddEntity(GroupId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::DeleteGroup(const FString& GroupId,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoGroupRepo Groups(Database);
	FScenoGroup Group;
	if (!Groups.GetById(GroupId, Group))
	{
		OutError = FString::Printf(TEXT("groupe introuvable : %s"), *GroupId);
		return EScenoCommandStatus::NotFound;
	}

	// Supprimer un groupe habite effacerait des appartenances que le change set ne restaure
	// pas : on refuse plutot que de perdre l'information.
	const int32 Members = Groups.CountMembers(GroupId);
	if (Members > 0)
	{
		OutError = FString::Printf(
			TEXT("groupe non vide (%d fixture(s)) : retirer les fixtures avant de supprimer"), Members);
		return EScenoCommandStatus::Rejected;
	}

	const TMap<FName, FString> RowValues = GroupRowValues(Group);
	if (!Groups.Delete(GroupId))
	{
		OutError = FString::Printf(TEXT("suppression impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Group);
	ChangeSet.AddRemovedEntity(GroupId, RowValues);
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::AddGroupMember(const FString& GroupId, const FString& FixtureId,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoGroupRepo Groups(Database);
	FScenoGroup Group;
	if (!Groups.GetById(GroupId, Group))
	{
		OutError = FString::Printf(TEXT("groupe introuvable : %s"), *GroupId);
		return EScenoCommandStatus::NotFound;
	}
	if (Groups.IsMember(GroupId, FixtureId))
	{
		return EScenoCommandStatus::Applied;
	}
	if (!Groups.AddMember(GroupId, FixtureId))
	{
		OutError = FString::Printf(TEXT("adhesion impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::GroupMember);
	TArray<FScenoFieldChange> NoChanges;
	ChangeSet.AddCreatedEntity(FString::Printf(TEXT("%s|%s"), *GroupId, *FixtureId), MoveTemp(NoChanges), {});
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoSceneCommands::RemoveGroupMember(const FString& GroupId,
	const FString& FixtureId, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoGroupRepo Groups(Database);
	FScenoGroup Group;
	if (!Groups.GetById(GroupId, Group))
	{
		OutError = FString::Printf(TEXT("groupe introuvable : %s"), *GroupId);
		return EScenoCommandStatus::NotFound;
	}
	if (!Groups.IsMember(GroupId, FixtureId))
	{
		return EScenoCommandStatus::Applied;
	}
	if (!Groups.RemoveMember(GroupId, FixtureId))
	{
		OutError = FString::Printf(TEXT("retrait impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::GroupMember);
	ChangeSet.AddRemovedEntity(FString::Printf(TEXT("%s|%s"), *GroupId, *FixtureId), {});
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}
