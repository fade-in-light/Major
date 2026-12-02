// Copyright Epic Games, Inc. All Rights Reserved.

#include "FScenoEntityRegistry.h"
#include "ScenoCoreLog.h"

FScenoEntityId FScenoEntityRegistry::Create(const FScenoTransform& LocalTransform, FScenoEntityId Parent)
{
	FScenoEntityId Id{ NextId++ };

	FEntityRecord Record;
	Record.Local = LocalTransform;
	Record.Parent = Parent;
	Entities.Add(Id, Record);

	if (Parent.IsValid())
	{
		if (FEntityRecord* ParentRecord = Entities.Find(Parent))
		{
			ParentRecord->Children.Add(Id);
			ParentRecord->bWorldDirty = true;
		}
	}

	return Id;
}

void FScenoEntityRegistry::Destroy(FScenoEntityId Id)
{
	FEntityRecord* Record = Entities.Find(Id);
	if (Record == nullptr)
	{
		return;
	}

	// Copie des enfants : on les detruit recursivement.
	TArray<FScenoEntityId> ChildrenCopy = Record->Children;
	for (const FScenoEntityId& Child : ChildrenCopy)
	{
		Destroy(Child);
	}

	// Detacher du parent.
	if (Record->Parent.IsValid())
	{
		if (FEntityRecord* ParentRecord = Entities.Find(Record->Parent))
		{
			ParentRecord->Children.Remove(Id);
			ParentRecord->bWorldDirty = true;
		}
	}

	Entities.Remove(Id);
}

bool FScenoEntityRegistry::SetParent(FScenoEntityId Child, FScenoEntityId Parent)
{
	FEntityRecord* ChildRecord = Entities.Find(Child);
	if (ChildRecord == nullptr)
	{
		return false;
	}

	if (Parent.IsValid() && !Entities.Contains(Parent))
	{
		return false;
	}

	if (Parent == Child)
	{
		return false;
	}

	if (Parent.IsValid() && WouldCreateCycle(Child, Parent))
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Cycle parent/enfant refuse : %llu -> %llu."), Child.Value, Parent.Value);
		return false;
	}

	// Detacher de l'ancien parent.
	if (ChildRecord->Parent.IsValid())
	{
		if (FEntityRecord* OldParent = Entities.Find(ChildRecord->Parent))
		{
			OldParent->Children.Remove(Child);
			OldParent->bWorldDirty = true;
		}
	}

	ChildRecord->Parent = Parent;
	if (Parent.IsValid())
	{
		if (FEntityRecord* NewParent = Entities.Find(Parent))
		{
			NewParent->Children.Add(Child);
			NewParent->bWorldDirty = true;
		}
	}

	InvalidateTransform(Child);
	return true;
}

bool FScenoEntityRegistry::GetLocalTransform(FScenoEntityId Id, FScenoTransform& OutTransform) const
{
	const FEntityRecord* Record = Entities.Find(Id);
	if (Record == nullptr)
	{
		return false;
	}
	OutTransform = Record->Local;
	return true;
}

bool FScenoEntityRegistry::SetLocalTransform(FScenoEntityId Id, const FScenoTransform& Transform)
{
	FEntityRecord* Record = Entities.Find(Id);
	if (Record == nullptr)
	{
		return false;
	}
	Record->Local = Transform;
	InvalidateTransform(Id);
	return true;
}

FTransform FScenoEntityRegistry::GetWorldTransform(FScenoEntityId Id)
{
	const FEntityRecord* Record = Entities.Find(Id);
	if (Record == nullptr)
	{
		return FTransform::Identity;
	}

	if (!Record->bWorldDirty)
	{
		return Record->CachedWorld;
	}

	FTransform World = ComputeWorldTransform(Id);
	// Cache (mutable via const-cast : cache, pas etat logique).
	FEntityRecord* Mutable = Entities.Find(Id);
	if (Mutable != nullptr)
	{
		Mutable->CachedWorld = World;
		Mutable->bWorldDirty = false;
	}
	return World;
}

TArray<FScenoEntityId> FScenoEntityRegistry::GetChildren(FScenoEntityId Id) const
{
	const FEntityRecord* Record = Entities.Find(Id);
	if (Record == nullptr)
	{
		return TArray<FScenoEntityId>();
	}
	return Record->Children;
}

void FScenoEntityRegistry::InvalidateTransform(FScenoEntityId Id)
{
	FEntityRecord* Record = Entities.Find(Id);
	if (Record == nullptr)
	{
		return;
	}
	Record->bWorldDirty = true;

	for (const FScenoEntityId& Child : Record->Children)
	{
		InvalidateTransform(Child);
	}
}

bool FScenoEntityRegistry::WouldCreateCycle(FScenoEntityId Child, FScenoEntityId NewParent) const
{
	FScenoEntityId Current = NewParent;
	while (Current.IsValid())
	{
		if (Current == Child)
		{
			return true;
		}
		const FEntityRecord* Record = Entities.Find(Current);
		if (Record == nullptr)
		{
			break;
		}
		Current = Record->Parent;
	}
	return false;
}

FTransform FScenoEntityRegistry::ComputeWorldTransform(FScenoEntityId Id) const
{
	const FEntityRecord* Record = Entities.Find(Id);
	if (Record == nullptr)
	{
		return FTransform::Identity;
	}

	FTransform Local = Record->Local.ToFTransform();
	if (Record->Parent.IsValid())
	{
		FTransform ParentWorld = ComputeWorldTransform(Record->Parent);
		return Local * ParentWorld;
	}
	return Local;
}
