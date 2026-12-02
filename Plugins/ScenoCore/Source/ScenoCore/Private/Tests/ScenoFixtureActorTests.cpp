// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Scene/AScenoFixtureActor.h"
#include "Scene/ScenoFixtureActorState.h"
#include "UScenoBeamComponent.h"
#include "UScenoFixtureComponent.h"

// ---------------------------------------------------------------------------
// Sceno.Scene.ActorState — validation de patch et etiquette, sans monde.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoFixtureActorStateTest, "Sceno.Scene.ActorState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoFixtureActorStateTest::RunTest(const FString& Parameters)
{
	FScenoFixtureActorState State;
	State.TypeId = TEXT("type.movinghead");
	State.DmxMode = TEXT("Basic");
	State.Universe = 1;
	State.Address = 17;

	FString Error;
	TestTrue(TEXT("patch valide"), State.IsValidPatch(Error));
	TestTrue(TEXT("aucune erreur sur un patch valide"), Error.IsEmpty());
	TestEqual(TEXT("patch affiche univers/adresse"), State.PatchString(), FString(TEXT("1/17")));

	// Bornes basses et hautes.
	State.Universe = 0;
	TestFalse(TEXT("univers 0 refuse"), State.IsValidPatch(Error));
	TestTrue(TEXT("erreur d'univers expliquee"), Error.Contains(TEXT("univers")));
	State.Universe = 513;
	TestFalse(TEXT("univers 513 refuse"), State.IsValidPatch(Error));
	State.Universe = 512;
	TestTrue(TEXT("univers 512 accepte"), State.IsValidPatch(Error));

	State.Address = 0;
	TestFalse(TEXT("adresse 0 refusee"), State.IsValidPatch(Error));
	TestTrue(TEXT("erreur d'adresse expliquee"), Error.Contains(TEXT("adresse")));
	State.Address = 513;
	TestFalse(TEXT("adresse 513 refusee"), State.IsValidPatch(Error));
	State.Address = 512;
	TestTrue(TEXT("adresse 512 acceptee"), State.IsValidPatch(Error));

	State.TypeId.Reset();
	TestFalse(TEXT("type vide refuse"), State.IsValidPatch(Error));
	TestTrue(TEXT("erreur de type expliquee"), Error.Contains(TEXT("type")));

	// Etiquettes.
	TestEqual(TEXT("premiere etiquette"), FScenoFixtureActorState::FormatLabel(TEXT("MH"), 0),
		FString(TEXT("MH-01")));
	TestEqual(TEXT("dixieme etiquette"), FScenoFixtureActorState::FormatLabel(TEXT("MH"), 9),
		FString(TEXT("MH-10")));
	TestEqual(TEXT("centieme etiquette non tronquee"), FScenoFixtureActorState::FormatLabel(TEXT("MH"), 99),
		FString(TEXT("MH-100")));
	TestEqual(TEXT("prefixe vide"), FScenoFixtureActorState::FormatLabel(TEXT(""), 2),
		FString(TEXT("FX-03")));
	TestEqual(TEXT("prefixe en minuscules"), FScenoFixtureActorState::FormatLabel(TEXT("mh"), 1),
		FString(TEXT("MH-02")));
	TestEqual(TEXT("prefixe trop long tronque"), FScenoFixtureActorState::FormatLabel(TEXT("MOVINGHEAD"), 0),
		FString(TEXT("MOVI-01")));
	TestEqual(TEXT("index negatif borne"), FScenoFixtureActorState::FormatLabel(TEXT("MH"), -5),
		FString(TEXT("MH-01")));

	// Prefixe deduit du type : le bug « TYPE-01 pour tous les types type.* » est couvert ici.
	TestEqual(TEXT("prefixe type.moving_head"), FScenoFixtureActorState::PrefixFromTypeId(TEXT("type.moving_head")),
		FString(TEXT("MH")));
	TestEqual(TEXT("prefixe type.movinghead"), FScenoFixtureActorState::PrefixFromTypeId(TEXT("type.movinghead")),
		FString(TEXT("MO")));
	TestEqual(TEXT("prefixe fixture.wash"), FScenoFixtureActorState::PrefixFromTypeId(TEXT("fixture.wash")),
		FString(TEXT("WA")));
	TestEqual(TEXT("prefixe camelCase"), FScenoFixtureActorState::PrefixFromTypeId(TEXT("type.movingHead")),
		FString(TEXT("MH")));
	TestEqual(TEXT("segment numerique ignore"), FScenoFixtureActorState::PrefixFromTypeId(TEXT("type.spot.2")),
		FString(TEXT("SP")));
	TestEqual(TEXT("type generique seul"), FScenoFixtureActorState::PrefixFromTypeId(TEXT("type")),
		FString(TEXT("FX")));

	FScenoFixtureActorState Spot;
	Spot.TypeId = TEXT("type.spot");
	FScenoFixtureActorState Wash;
	Wash.TypeId = TEXT("type.wash");
	TestEqual(TEXT("etiquette d'un spot"), Spot.BuildLabel(0), FString(TEXT("SP-01")));
	TestEqual(TEXT("etiquette d'un wash"), Wash.BuildLabel(0), FString(TEXT("WA-01")));
	TestTrue(TEXT("deux types ne partagent plus le meme prefixe"),
		Spot.BuildLabel(0) != Wash.BuildLabel(0));

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Scene.Actor — acteur reel dans un monde transitoire : composants et etat.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoFixtureActorTest, "Sceno.Scene.Actor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoFixtureActorTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("moteur disponible"), GEngine))
	{
		return false;
	}

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("monde transitoire cree"), World))
	{
		return false;
	}
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AScenoFixtureActor* Actor = World->SpawnActor<AScenoFixtureActor>(
		AScenoFixtureActor::StaticClass(), FVector(0.0, 0.0, 400.0), FRotator::ZeroRotator, SpawnParams);

	if (TestNotNull(TEXT("acteur cree"), Actor))
	{
		// Les composants existent sans configuration : un acteur nu reste utilisable.
		TestNotNull(TEXT("racine de scene"), Actor->GetRootComponent());
		TestNotNull(TEXT("corps"), Actor->BodyMesh.Get());
		TestNotNull(TEXT("faisceau"), Actor->Beam.Get());
		TestNotNull(TEXT("composant d'entite"), Actor->FixtureComponent.Get());
		TestEqual(TEXT("corps attache a la racine"),
			Actor->BodyMesh->GetAttachParent(), Actor->GetRootComponent());
		TestEqual(TEXT("faisceau attache a la racine"),
			Actor->Beam->GetAttachParent(), Actor->GetRootComponent());

		// Etat par defaut : patch 1/1 valide, sans identifiant de base.
		TestTrue(TEXT("identifiant vide au depart"), Actor->FixtureId.IsEmpty());
		TestEqual(TEXT("univers par defaut"), Actor->GetState().Universe, 1);
		TestEqual(TEXT("adresse par defaut"), Actor->GetState().Address, 1);
		TestEqual(TEXT("adresse monde"), Actor->GetActorLocation(), FVector(0.0, 0.0, 400.0));

		FScenoFixtureActorState Target;
		Target.FixtureId = TEXT("fx-001");
		Target.TypeId = TEXT("type.movinghead");
		Target.DmxMode = TEXT("Basic");
		Target.Universe = 7;
		Target.Address = 129;
		Target.bLocked = true;

		FString Error;
		TestTrue(TEXT("etat applique"), Actor->ApplyState(Target, Error));
		TestEqual(TEXT("identifiant de base porte par l'acteur"), Actor->FixtureId, FString(TEXT("fx-001")));
		TestEqual(TEXT("univers applique"), Actor->Universe, 7);
		TestEqual(TEXT("adresse appliquee"), Actor->Address, 129);
		TestEqual(TEXT("mode applique"), Actor->DmxMode, FString(TEXT("Basic")));
		TestTrue(TEXT("verrou applique"), Actor->bLocked);
		TestEqual(TEXT("etat relu coherent"), Actor->GetState().PatchString(), FString(TEXT("7/129")));

		// Un etat invalide ne modifie rien et explique le refus.
		FScenoFixtureActorState Broken = Target;
		Broken.Universe = 600;
		TestFalse(TEXT("etat invalide refuse"), Actor->ApplyState(Broken, Error));
		TestTrue(TEXT("refus explique"), Error.Contains(TEXT("univers")));
		TestEqual(TEXT("univers inchange apres refus"), Actor->Universe, 7);
		TestEqual(TEXT("adresse inchangee apres refus"), Actor->Address, 129);

		Actor->SetFixtureLabel(TEXT("MH-01"));
	}

	// Nettoyage : le contexte puis le monde, sinon la carte reste en memoire du test suivant.
	if (Actor != nullptr)
	{
		Actor->Destroy();
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
