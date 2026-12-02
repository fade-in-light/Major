// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/AScenoFixtureActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ScenoLogs.h"
#include "UScenoBeamComponent.h"
#include "UScenoFixtureComponent.h"

AScenoFixtureActor::AScenoFixtureActor()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(SceneRoot);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	Beam = CreateDefaultSubobject<UScenoBeamComponent>(TEXT("Beam"));
	Beam->SetupAttachment(SceneRoot);

	FixtureComponent = CreateDefaultSubobject<UScenoFixtureComponent>(TEXT("FixtureComponent"));
}

FScenoFixtureActorState AScenoFixtureActor::GetState() const
{
	FScenoFixtureActorState State;
	State.FixtureId = FixtureId;
	State.TypeId = TypeId;
	State.DmxMode = DmxMode;
	State.Universe = Universe;
	State.Address = Address;
	State.bLocked = bLocked;
	return State;
}

bool AScenoFixtureActor::ApplyState(const FScenoFixtureActorState& InState, FString& OutError)
{
	if (!InState.IsValidPatch(OutError))
	{
		return false;
	}
	ApplyStateUnchecked(InState);
	return true;
}

void AScenoFixtureActor::ApplyStateUnchecked(const FScenoFixtureActorState& InState)
{
	FixtureId = InState.FixtureId;
	TypeId = InState.TypeId;
	DmxMode = InState.DmxMode;
	Universe = InState.Universe;
	Address = InState.Address;
	bLocked = InState.bLocked;

	// Le composant d'entite reste a zero tant que l'entite de scene (E12) n'a pas
	// attribue d'identifiant numerique : l'identifiant de base est `FixtureId`.
}

void AScenoFixtureActor::SetFixtureLabel(const FString& Label)
{
#if WITH_EDITOR
	if (!Label.IsEmpty())
	{
		SetActorLabel(Label);
	}
#else
	(void)Label;
#endif
}

#if WITH_EDITOR
void AScenoFixtureActor::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	FString Error;
	if (!GetState().IsValidPatch(Error))
	{
		// Une valeur hors bornes est refusee : on remet l'acteur dans un etat valide et on
		// signale, plutot que d'ecrire un patch impossible en base.
		UE_LOG(LogScenoScene, Warning, TEXT("[ScenoScene] patch refuse sur %s : %s"),
			*GetName(), *Error);
		Universe = FMath::Clamp(Universe, FScenoFixtureActorState::MinUniverse,
			FScenoFixtureActorState::MaxUniverse);
		Address = FMath::Clamp(Address, FScenoFixtureActorState::MinAddress,
			FScenoFixtureActorState::MaxAddress);
		return;
	}

	PatchEdited.Broadcast(this);
}
#endif
