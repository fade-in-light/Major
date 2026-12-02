// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoCommand.h"
#include "Binding/ScenoRenderThrottle.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeBindingTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	/** Projet + calque + type : une base utilisable pour les commandes. */
	bool CreateBindingBase(FScenoDatabase& Database, FScenoProject& OutProject, FScenoLayer& OutLayer)
	{
		FScenoProjectRepo Projects(Database);
		OutProject.Name = TEXT("Binding");
		if (!Projects.Create(OutProject))
		{
			return false;
		}

		FScenoLayerRepo Layers(Database);
		OutLayer.ProjectId = OutProject.Id;
		OutLayer.Name = TEXT("Parc");
		if (!Layers.Create(OutLayer))
		{
			return false;
		}

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.test");
		Type.Name = TEXT("Test Fixture");
		Type.Manufacturer = TEXT("Sceno");
		Type.Footprint = 16;
		return Fixtures.UpsertType(Type);
	}

	FScenoFixture MakeBindingFixture(const FString& ProjectId, const FString& LayerId, int32 Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TEXT("type.test");
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = 1 + Index;
		Fixture.Location = FVector(0.0, 100.0 * Index, 400.0);
		Fixture.Rotation = FRotator::ZeroRotator;
		return Fixture;
	}

	/** Modele local d'une vue : chargement initial depuis la base, puis application des change sets. */
	struct FTestView
	{
		FString Name;
		TMap<FString, FScenoFixture> Model;
		int32 Received = 0;

		void Load(const TArray<FScenoFixture>& Rows)
		{
			for (const FScenoFixture& Row : Rows)
			{
				Model.Add(Row.Id, Row);
			}
		}

		void OnChange(const FScenoChangeSet& ChangeSet)
		{
			++Received;
			for (const FScenoEntityEdit& Edit : ChangeSet.Entities)
			{
				FScenoFixture& Row = Model.FindOrAdd(Edit.EntityId);
				Row.Id = Edit.EntityId;
				for (const FScenoFieldChange& Change : Edit.Changes)
				{
					if (Change.Field == TEXT("universe"))
					{
						Row.Universe = FCString::Atoi(*Change.NewValue);
					}
					else if (Change.Field == TEXT("address"))
					{
						Row.Address = FCString::Atoi(*Change.NewValue);
					}
					else if (Change.Field == TEXT("pos_x"))
					{
						Row.Location.X = FCString::Atof(*Change.NewValue);
					}
					else if (Change.Field == TEXT("pos_y"))
					{
						Row.Location.Y = FCString::Atof(*Change.NewValue);
					}
					else if (Change.Field == TEXT("pos_z"))
					{
						Row.Location.Z = FCString::Atof(*Change.NewValue);
					}
					else if (Change.Field == TEXT("revision"))
					{
						Row.Revision = FCString::Atoi(*Change.NewValue);
					}
				}
			}
		}
	};
}

/** Bus : canaux filtres, echo ignore, pas de recursion. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingEchoTest,
	"Sceno.Binding.ChangeSet.Echo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingEchoTest::RunTest(const FString& Parameters)
{
	FScenoChangeBus Bus;

	int32 AllDeliveries = 0;
	int32 FixtureDeliveries = 0;
	int32 OtherDeliveries = 0;

	Bus.Subscribe(FScenoChangeBus::AllChannel,
		FScenoChangeDelegate::FDelegate::CreateLambda([&AllDeliveries](const FScenoChangeSet&)
		{
			++AllDeliveries;
		}));

	Bus.Subscribe(FScenoChangeBus::MakeChannel(EScenoEntityKind::Fixture, TEXT("fx1")),
		FScenoChangeDelegate::FDelegate::CreateLambda([&FixtureDeliveries](const FScenoChangeSet&)
		{
			++FixtureDeliveries;
		}));

	Bus.Subscribe(FScenoChangeBus::MakeChannel(EScenoEntityKind::Fixture, TEXT("fx2")),
		FScenoChangeDelegate::FDelegate::CreateLambda([&OtherDeliveries](const FScenoChangeSet&)
		{
			++OtherDeliveries;
		}));

	FScenoChangeSet First = FScenoChangeSet::Make(EScenoChangeOrigin::Patch, EScenoEntityKind::Fixture, 1);
	First.AddEntity(TEXT("fx1"), { FScenoFieldChange(TEXT("address"), TEXT("1"), TEXT("2")) });

	TestTrue(TEXT("change set publie"), Bus.Publish(First));
	TestEqual(TEXT("une diffusion sur All"), AllDeliveries, 1);
	TestEqual(TEXT("une diffusion sur Fixture.fx1"), FixtureDeliveries, 1);
	TestEqual(TEXT("aucune diffusion sur Fixture.fx2"), OtherDeliveries, 0);

	// Echo : meme transaction republiee -> ignoree, aucune nouvelle diffusion.
	TestFalse(TEXT("echo ignore"), Bus.Publish(First));
	TestEqual(TEXT("pas de diffusion d'echo"), AllDeliveries, 1);
	TestEqual(TEXT("echo compte"), Bus.GetEchoSuppressedCount(), 1);

	// Un abonne qui republie le change set recu ne cree aucune recursion.
	int32 EchoPublications = 0;
	Bus.Subscribe(FScenoChangeBus::AllChannel,
		FScenoChangeDelegate::FDelegate::CreateLambda([&Bus, &EchoPublications](const FScenoChangeSet& Received)
		{
			++EchoPublications;
			Bus.Publish(Received);
		}));

	FScenoChangeSet Second = FScenoChangeSet::Make(EScenoChangeOrigin::Listing, EScenoEntityKind::Fixture, 2);
	Second.AddEntity(TEXT("fx1"), { FScenoFieldChange(TEXT("address"), TEXT("2"), TEXT("3")) });

	TestTrue(TEXT("deuxieme change set publie"), Bus.Publish(Second));
	TestEqual(TEXT("une seule diffusion par canal"), AllDeliveries, 2);
	TestEqual(TEXT("abonne rappele une fois"), EchoPublications, 1);
	TestEqual(TEXT("echo de l'abonne ignore"), Bus.GetEchoSuppressedCount(), 2);

	// Un change set sans identifiant est refuse (anti-boucle impossible).
	FScenoChangeSet Invalid;
	TestFalse(TEXT("sans TransactionId refuse"), Bus.Publish(Invalid));

	return true;
}

/** Commandes : validation avant ecriture, aucun effet si refus. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingValidationTest,
	"Sceno.Binding.Commands.Validation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingValidationTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeBindingTestDirectory(TEXT("validation"));
	const FString Path = Directory / TEXT("validation.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	if (!TestTrue(TEXT("projet et calque crees"), CreateBindingBase(Database, Project, Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Batch.Add(MakeBindingFixture(Project.Id, Layer.Id, Index));
	}
	int32 Inserted = 0;
	TestTrue(TEXT("fixtures ecrites"), Fixtures.InsertBatch(Batch, Inserted));

	FScenoChangeBus Bus;
	FScenoFixtureCommands Commands(Database, Bus);

	// Adresse deja prise : refus sans ecriture.
	Error.Reset();
	TestEqual(TEXT("adresse en double refusee"),
		static_cast<int32>(Commands.SetAddress(Batch[1].Id, 1, 1, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Rejected));
	TestFalse(TEXT("message d'erreur present"), Error.IsEmpty());

	FScenoFixture Check;
	Fixtures.GetById(Batch[1].Id, Check);
	TestEqual(TEXT("adresse inchangee"), Check.Address, 2);
	TestEqual(TEXT("revision inchangee"), Check.Revision, 0);
	TestEqual(TEXT("aucune publication"), Bus.GetPublishedCount(), 0);

	// Limites.
	TestEqual(TEXT("univers 513 refuse"),
		static_cast<int32>(Commands.SetAddress(Batch[1].Id, 513, 10, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Rejected));
	TestEqual(TEXT("adresse 0 refusee"),
		static_cast<int32>(Commands.SetAddress(Batch[1].Id, 1, 0, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Rejected));
	TestEqual(TEXT("adresse 513 refusee"),
		static_cast<int32>(Commands.SetAddress(Batch[1].Id, 1, 513, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Rejected));

	// Ecriture valide.
	TestEqual(TEXT("adresse libre acceptee"),
		static_cast<int32>(Commands.SetAddress(Batch[1].Id, 2, 100, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	Fixtures.GetById(Batch[1].Id, Check);
	TestEqual(TEXT("nouvel univers"), Check.Universe, 2);
	TestEqual(TEXT("nouvelle adresse"), Check.Address, 100);
	TestEqual(TEXT("revision incrementee"), Check.Revision, 1);
	TestEqual(TEXT("une publication"), Bus.GetPublishedCount(), 1);

	// Meme valeur : aucune ecriture, aucune publication.
	TestEqual(TEXT("sans changement applique"),
		static_cast<int32>(Commands.SetAddress(Batch[1].Id, 2, 100, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("pas de publication supplementaire"), Bus.GetPublishedCount(), 1);

	return true;
}

/** Verrou optimiste : une revision perimee est refusee, l'etat ne bouge pas. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingConflictTest,
	"Sceno.Binding.Conflict.Revision",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingConflictTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeBindingTestDirectory(TEXT("conflict"));
	const FString Path = Directory / TEXT("conflict.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	if (!TestTrue(TEXT("projet et calque crees"), CreateBindingBase(Database, Project, Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Fixture = MakeBindingFixture(Project.Id, Layer.Id, 0);
	TestTrue(TEXT("fixture ecrite"), Fixtures.Insert(Fixture));

	FScenoChangeBus Bus;
	FScenoFixtureCommands Commands(Database, Bus);

	TestEqual(TEXT("revision initiale"), Fixture.Revision, 0);

	TestEqual(TEXT("ecriture avec la bonne revision"),
		static_cast<int32>(Commands.SetAddress(Fixture.Id, 1, 20, EScenoChangeOrigin::Viewport3D, Error, 0)),
		static_cast<int32>(EScenoCommandStatus::Applied));

	// Deuxieme ecrivain reste sur la revision 0 : conflit, aucune ecriture.
	TestEqual(TEXT("revision perimee refusee"),
		static_cast<int32>(Commands.SetAddress(Fixture.Id, 1, 21, EScenoChangeOrigin::Listing, Error, 0)),
		static_cast<int32>(EScenoCommandStatus::Conflict));
	TestFalse(TEXT("message de conflit"), Error.IsEmpty());

	FScenoFixture Check;
	Fixtures.GetById(Fixture.Id, Check);
	TestEqual(TEXT("adresse intacte"), Check.Address, 20);
	TestEqual(TEXT("revision intacte"), Check.Revision, 1);
	TestEqual(TEXT("une seule publication"), Bus.GetPublishedCount(), 1);

	// Deplacement avec la revision courante : accepte.
	TestEqual(TEXT("deplacement avec revision courante"),
		static_cast<int32>(Commands.Move(Fixture.Id, FVector(500.0, 250.0, 600.0), EScenoChangeOrigin::Viewport3D, Error, 1)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	Fixtures.GetById(Fixture.Id, Check);
	TestTrue(TEXT("position ecrite"), Check.Location.Equals(FVector(500.0, 250.0, 600.0), 0.01));
	TestEqual(TEXT("revision suivante"), Check.Revision, 2);

	return true;
}

/** Undo/redo : 10 actions annulees puis rejouees a l'identique. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingUndoTest,
	"Sceno.Binding.Undo.Redo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingUndoTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeBindingTestDirectory(TEXT("undo"));
	const FString Path = Directory / TEXT("undo.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	if (!TestTrue(TEXT("projet et calque crees"), CreateBindingBase(Database, Project, Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Batch.Add(MakeBindingFixture(Project.Id, Layer.Id, Index));
	}
	int32 Inserted = 0;
	TestTrue(TEXT("fixtures ecrites"), Fixtures.InsertBatch(Batch, Inserted));

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoFixtureCommands Commands(Database, Bus);
	Commands.SetUndoStack(&Undo);

	// Instantane initial (adresse, position).
	TMap<FString, FVector> InitialLocations;
	TMap<FString, int32> InitialAddresses;
	for (const FScenoFixture& Fixture : Batch)
	{
		InitialLocations.Add(Fixture.Id, Fixture.Location);
		InitialAddresses.Add(Fixture.Id, Fixture.Address);
	}

	// 10 actions : 5 deplacements et 5 changements d'adresse.
	for (int32 Step = 0; Step < 10; ++Step)
	{
		const FScenoFixture& Target = Batch[Step % Batch.Num()];
		if (Step % 2 == 0)
		{
			const EScenoCommandStatus Status = Commands.Move(Target.Id,
				FVector(100.0 * (Step + 1), 50.0 * (Step + 1), 400.0 + Step + 1), EScenoChangeOrigin::Viewport3D, Error);
			TestEqual(FString::Printf(TEXT("deplacement %d"), Step),
				static_cast<int32>(Status), static_cast<int32>(EScenoCommandStatus::Applied));
		}
		else
		{
			const EScenoCommandStatus Status = Commands.SetAddress(Target.Id, 1, 200 + Step,
				EScenoChangeOrigin::Patch, Error);
			TestEqual(FString::Printf(TEXT("adresse %d"), Step),
				static_cast<int32>(Status), static_cast<int32>(EScenoCommandStatus::Applied));
		}
	}

	TestEqual(TEXT("10 transactions empilees"), Undo.NumUndo(), 10);

	const double UndoStart = FPlatformTime::Seconds();
	for (int32 Step = 0; Step < 10; ++Step)
	{
		TestTrue(FString::Printf(TEXT("undo %d"), Step), Undo.Undo(Error));
	}
	const double UndoMs = (FPlatformTime::Seconds() - UndoStart) * 1000.0;
	AddInfo(FString::Printf(TEXT("10 undo (application en base + publication) : %.2f ms, %.3f ms par undo"),
		UndoMs, UndoMs / 10.0));
	TestEqual(TEXT("pile d'undo vide"), Undo.NumUndo(), 0);
	TestEqual(TEXT("pile de redo pleine"), Undo.NumRedo(), 10);

	for (int32 Index = 0; Index < Batch.Num(); ++Index)
	{
		FScenoFixture Check;
		TestTrue(TEXT("fixture relue"), Fixtures.GetById(Batch[Index].Id, Check));
		TestTrue(FString::Printf(TEXT("position initiale %d"), Index),
			Check.Location.Equals(InitialLocations[Batch[Index].Id], 0.01));
		TestEqual(FString::Printf(TEXT("adresse initiale %d"), Index),
			Check.Address, InitialAddresses[Batch[Index].Id]);
	}

	// Redo complet : etat final retrouve.
	const double RedoStart = FPlatformTime::Seconds();
	for (int32 Step = 0; Step < 10; ++Step)
	{
		TestTrue(FString::Printf(TEXT("redo %d"), Step), Undo.Redo(Error));
	}
	const double RedoMs = (FPlatformTime::Seconds() - RedoStart) * 1000.0;
	AddInfo(FString::Printf(TEXT("10 redo : %.2f ms, %.3f ms par redo"), RedoMs, RedoMs / 10.0));
	TestEqual(TEXT("pile de redo vide"), Undo.NumRedo(), 0);

	FScenoFixture Moved;
	Fixtures.GetById(Batch[2].Id, Moved);
	TestTrue(TEXT("position finale retrouvee"), Moved.Location.Equals(FVector(900.0, 450.0, 409.0), 0.01));

	FScenoFixture Addressed;
	Fixtures.GetById(Batch[0].Id, Addressed);
	TestEqual(TEXT("adresse finale retrouvee"), Addressed.Address, 209);

	// Chaque action et chaque annulation publient leur propre change set.
	TestEqual(TEXT("publications = 10 actions + 10 undo + 10 redo"), Bus.GetPublishedCount(), 30);

	return true;
}

/** 100 editions croisees entre 3 vues : etat final identique partout, aucune boucle. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingCrossEditTest,
	"Sceno.Binding.CrossEdit.100",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingCrossEditTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeBindingTestDirectory(TEXT("crossedit"));
	const FString Path = Directory / TEXT("crossedit.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	if (!TestTrue(TEXT("projet et calque crees"), CreateBindingBase(Database, Project, Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	constexpr int32 FixtureCount = 10;
	constexpr int32 EditCount = 100;

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < FixtureCount; ++Index)
	{
		Batch.Add(MakeBindingFixture(Project.Id, Layer.Id, Index));
	}
	int32 Inserted = 0;
	TestTrue(TEXT("10 fixtures ecrites"), Fixtures.InsertBatch(Batch, Inserted));

	FScenoChangeBus Bus;
	FScenoFixtureCommands Commands(Database, Bus);

	FTestView Views[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Views[Index].Name = FString::Printf(TEXT("Vue%d"), Index);
		// Chargement initial : les vues partent de l'etat en base, puis suivent les change sets.
		Views[Index].Load(Batch);
		Bus.Subscribe(FScenoChangeBus::AllChannel,
			FScenoChangeDelegate::FDelegate::CreateLambda([&Views, Index](const FScenoChangeSet& ChangeSet)
			{
				Views[Index].OnChange(ChangeSet);
			}));
	}

	const EScenoChangeOrigin Origins[3] = {
		EScenoChangeOrigin::Viewport3D,
		EScenoChangeOrigin::Patch,
		EScenoChangeOrigin::Listing,
	};

	// Chaque fixture possede deux creneaux reserves : l'adresse change toujours et ne collisionne jamais.
	TArray<int32> AddressToggle;
	AddressToggle.Init(0, FixtureCount);

	int32 Applied = 0;
	const double EditStart = FPlatformTime::Seconds();
	for (int32 Step = 0; Step < EditCount; ++Step)
	{
		const int32 ViewIndex = Step % 3;
		const int32 FixtureIndex = Step % FixtureCount;
		const FScenoFixture& Target = Batch[FixtureIndex];

		EScenoCommandStatus Status = EScenoCommandStatus::Error;
		if (Step % 2 == 0)
		{
			const FVector Location(10.0 * (Step + 1), 25.0 * ((Step % 7) + 1), 400.0 + (Step % 11) + 1);
			Status = Commands.Move(Target.Id, Location, Origins[ViewIndex], Error);
		}
		else
		{
			const int32 Slot = (AddressToggle[FixtureIndex]++ % 2 == 0)
				? (400 + FixtureIndex)
				: (1 + FixtureIndex);
			Status = Commands.SetAddress(Target.Id, 1, Slot, Origins[ViewIndex], Error);
		}

		if (Status == EScenoCommandStatus::Applied)
		{
			++Applied;
		}
		else
		{
			AddError(FString::Printf(TEXT("edition %d refusee (%s)"), Step, *Error));
		}
	}

	const double EditMs = (FPlatformTime::Seconds() - EditStart) * 1000.0;
	AddInfo(FString::Printf(TEXT("100 editions croisees (commande + ecriture + publication) : %.2f ms, %.3f ms par edition"),
		EditMs, EditMs / EditCount));
	TestEqual(TEXT("les 100 editions sont appliquees"), Applied, EditCount);
	TestEqual(TEXT("une publication par edition"), Bus.GetPublishedCount(), EditCount);
	TestEqual(TEXT("aucun echo"), Bus.GetEchoSuppressedCount(), 0);
	TestEqual(TEXT("3 diffusions par edition"), Bus.GetDeliveryCount(), 3 * EditCount);

	// 0 desynchronisation : chaque vue = base, champ par champ.
	int32 Mismatches = 0;
	for (int32 Index = 0; Index < Batch.Num(); ++Index)
	{
		FScenoFixture DbRow;
		if (!Fixtures.GetById(Batch[Index].Id, DbRow))
		{
			++Mismatches;
			continue;
		}

		for (const FTestView& View : Views)
		{
			const FScenoFixture* Seen = View.Model.Find(Batch[Index].Id);
			if (Seen == nullptr
				|| Seen->Universe != DbRow.Universe
				|| Seen->Address != DbRow.Address
				|| !Seen->Location.Equals(DbRow.Location, 0.01)
				|| Seen->Revision != DbRow.Revision)
			{
				++Mismatches;
			}
		}
	}

	TestEqual(TEXT("0 desynchronisation sur 10 fixtures x 3 vues"), Mismatches, 0);
	TestEqual(TEXT("vue 0 synchronisee"), Views[0].Received, EditCount);
	TestEqual(TEXT("vue 1 synchronisee"), Views[1].Received, EditCount);
	TestEqual(TEXT("vue 2 synchronisee"), Views[2].Received, EditCount);

	return true;
}

/** Import : une seule publication pour 50 fixtures. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingImportTest,
	"Sceno.Binding.Import.SingleChangeSet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingImportTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeBindingTestDirectory(TEXT("import"));
	const FString Path = Directory / TEXT("import.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	if (!TestTrue(TEXT("projet et calque crees"), CreateBindingBase(Database, Project, Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoChangeBus Bus;
	FScenoFixtureCommands Commands(Database, Bus);

	int32 PublishedEntities = 0;
	Bus.Subscribe(FScenoChangeBus::AllChannel,
		FScenoChangeDelegate::FDelegate::CreateLambda([&PublishedEntities](const FScenoChangeSet& ChangeSet)
		{
			PublishedEntities = ChangeSet.NumEntities();
		}));

	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 50; ++Index)
	{
		Batch.Add(MakeBindingFixture(Project.Id, Layer.Id, Index));
	}

	TestEqual(TEXT("import applique"),
		static_cast<int32>(Commands.Import(Batch, EScenoChangeOrigin::Import, Error)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("un seul change set"), Bus.GetPublishedCount(), 1);
	TestEqual(TEXT("50 entites dans le change set"), PublishedEntities, 50);

	FScenoFixtureRepo Fixtures(Database);
	TestEqual(TEXT("50 fixtures en base"), Fixtures.CountByProject(Project.Id), 50);

	// Import invalide : refus, aucune ecriture.
	TArray<FScenoFixture> Invalid;
	Invalid.Add(MakeBindingFixture(Project.Id, Layer.Id, 60));
	Invalid[0].Universe = 600;
	TestEqual(TEXT("import hors limites refuse"),
		static_cast<int32>(Commands.Import(Invalid, EScenoChangeOrigin::Import, Error)),
		static_cast<int32>(EScenoCommandStatus::Rejected));
	TestEqual(TEXT("toujours 50 fixtures"), Fixtures.CountByProject(Project.Id), 50);

	return true;
}

/** Debounce : plusieurs change sets dans la meme frame = un seul rafraichissement. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingDebounceFrameTest,
	"Sceno.Binding.Debounce.SameFrame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingDebounceFrameTest::RunTest(const FString& Parameters)
{
	FScenoChangeBus Bus;

	int32 Refreshes = 0;
	int32 EntitiesRefreshed = 0;
	int32 SetsReceived = 0;
	FScenoChangeSet Merged;

	FScenoRenderThrottle Throttle;
	Throttle.SetRefreshDelegate([&](const FScenoRefreshBatch& Batch)
	{
		++Refreshes;
		EntitiesRefreshed = Batch.NumEntities();
		SetsReceived = Batch.NumReceived;
		Merged = Batch.ChangeSets.Num() > 0 ? Batch.ChangeSets[0] : FScenoChangeSet();
	});

	Bus.Subscribe(FScenoChangeBus::AllChannel,
		FScenoChangeDelegate::FDelegate::CreateLambda([&Throttle](const FScenoChangeSet& ChangeSet)
		{
			Throttle.Record(ChangeSet);
		}));

	// 10 publications sur la meme entite dans la meme frame : 0 -> 1 -> ... -> 10.
	for (int32 Index = 0; Index < 10; ++Index)
	{
		FScenoChangeSet Set = FScenoChangeSet::Make(EScenoChangeOrigin::Patch, EScenoEntityKind::Fixture, Index + 1);
		Set.AddEntity(TEXT("fx0"), { FScenoFieldChange(TEXT("address"),
			FString::FromInt(Index), FString::FromInt(Index + 1)) });
		Bus.Publish(Set);
	}
	// Plus 90 publications reparties sur 10 entites.
	for (int32 Index = 0; Index < 90; ++Index)
	{
		FScenoChangeSet Set = FScenoChangeSet::Make(EScenoChangeOrigin::Viewport3D, EScenoEntityKind::Fixture, Index);
		Set.AddEntity(FString::Printf(TEXT("fx%d"), Index % 10), { FScenoFieldChange(TEXT("pos_x"),
			FString::SanitizeFloat(Index), FString::SanitizeFloat(Index + 1)) });
		Bus.Publish(Set);
	}

	TestEqual(TEXT("aucun rafraichissement avant la frame"), Refreshes, 0);
	TestEqual(TEXT("100 change sets en attente"), Throttle.NumPending(), 100);

	const double TickStart = FPlatformTime::Seconds();
	TestTrue(TEXT("la frame rafraichit"), Throttle.Tick(1));
	const double TickMs = (FPlatformTime::Seconds() - TickStart) * 1000.0;
	AddInfo(FString::Printf(TEXT("100 change sets (11 entites) regroupes en une frame : 1 rafraichissement, %.3f ms"),
		TickMs));

	TestEqual(TEXT("un seul rafraichissement"), Refreshes, 1);
	TestEqual(TEXT("100 change sets absorbes"), SetsReceived, 100);
	TestEqual(TEXT("10 entites fusionnees"), EntitiesRefreshed, 10);
	TestEqual(TEXT("plus rien en attente"), Throttle.NumPending(), 0);

	// Fusion : ancienne valeur du premier change set, nouvelle valeur du dernier.
	const FScenoEntityEdit* Edited = Merged.Entities.FindByPredicate(
		[](const FScenoEntityEdit& Edit) { return Edit.EntityId == TEXT("fx0"); });
	TestNotNull(TEXT("entite fx0 presente une seule fois"), Edited);
	if (Edited != nullptr)
	{
		const FScenoFieldChange* Address = Edited->Changes.FindByPredicate(
			[](const FScenoFieldChange& Change) { return Change.Field == TEXT("address"); });
		TestNotNull(TEXT("adresse fusionnee"), Address);
		if (Address != nullptr)
		{
			TestEqual(TEXT("ancienne valeur = premiere"), Address->OldValue, FString(TEXT("0")));
			TestEqual(TEXT("nouvelle valeur = derniere"), Address->NewValue, FString(TEXT("10")));
		}
	}

	// Une frame sans modification ne rafraichit rien ; une frame avec modification oui.
	TestFalse(TEXT("frame sans modification"), Throttle.Tick(2));
	FScenoChangeSet Late = FScenoChangeSet::Make(EScenoChangeOrigin::Listing, EScenoEntityKind::Fixture, 1);
	Late.AddEntity(TEXT("fx5"), { FScenoFieldChange(TEXT("address"), TEXT("1"), TEXT("2")) });
	Bus.Publish(Late);
	TestTrue(TEXT("frame suivante rafraichit"), Throttle.Tick(3));
	TestFalse(TEXT("deuxieme tick de la meme frame ne rafraichit pas"), Throttle.Tick(3));
	TestEqual(TEXT("deux rafraichissements au total"), Refreshes, 2);
	TestEqual(TEXT("deux publications absorbees au total"), Throttle.NumReceived(), 101);

	return true;
}

/** Debounce branche sur le bus et sur de vraies commandes : 100 editions, un rafraichissement. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoBindingDebounceCrossEditTest,
	"Sceno.Binding.Debounce.CrossEdit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoBindingDebounceCrossEditTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeBindingTestDirectory(TEXT("debounce"));
	const FString Path = Directory / TEXT("debounce.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	if (!TestTrue(TEXT("projet et calque crees"), CreateBindingBase(Database, Project, Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Batch.Add(MakeBindingFixture(Project.Id, Layer.Id, Index));
	}
	int32 Inserted = 0;
	TestTrue(TEXT("10 fixtures ecrites"), Fixtures.InsertBatch(Batch, Inserted));

	FScenoChangeBus Bus;
	FScenoFixtureCommands Commands(Database, Bus);

	FTestView View;
	View.Name = TEXT("Vue 3D");
	View.Load(Batch);

	int32 Refreshes = 0;
	int32 SetsPerRefresh = 0;
	int32 EntitiesPerRefresh = 0;
	FScenoRenderThrottle Throttle;
	Throttle.SetRefreshDelegate([&View, &Refreshes, &SetsPerRefresh, &EntitiesPerRefresh](const FScenoRefreshBatch& Batch)
	{
		++Refreshes;
		SetsPerRefresh = Batch.NumReceived;
		EntitiesPerRefresh = Batch.NumEntities();
		for (const FScenoChangeSet& ChangeSet : Batch.ChangeSets)
		{
			View.OnChange(ChangeSet);
		}
	});

	Bus.Subscribe(FScenoChangeBus::AllChannel,
		FScenoChangeDelegate::FDelegate::CreateLambda([&Throttle](const FScenoChangeSet& ChangeSet)
		{
			Throttle.Record(ChangeSet);
		}));

	const double Start = FPlatformTime::Seconds();
	for (int32 Step = 0; Step < 100; ++Step)
	{
		const int32 FixtureIndex = Step % Batch.Num();
		const EScenoCommandStatus Status = (Step % 2 == 0)
			? Commands.Move(Batch[FixtureIndex].Id,
				FVector(10.0 * (Step + 1), 25.0, 400.0 + Step % 5), EScenoChangeOrigin::Viewport3D, Error)
			: Commands.SetAddress(Batch[FixtureIndex].Id, 1, 200 + Step, EScenoChangeOrigin::Patch, Error);
		TestEqual(FString::Printf(TEXT("edition %d appliquee"), Step),
			static_cast<int32>(Status), static_cast<int32>(EScenoCommandStatus::Applied));
	}
	const double CommandMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	TestEqual(TEXT("aucun rafraichissement pendant les editions"), Refreshes, 0);
	TestEqual(TEXT("100 publications en attente"), Throttle.NumPending(), 100);

	const double TickStart = FPlatformTime::Seconds();
	TestTrue(TEXT("une frame rafraichit tout"), Throttle.Tick(1));
	const double RefreshMs = (FPlatformTime::Seconds() - TickStart) * 1000.0;
	AddInfo(FString::Printf(TEXT("100 editions (%.2f ms) + une frame de debounce : 1 rafraichissement de %d entites en %.3f ms"),
		CommandMs, SetsPerRefresh, RefreshMs));

	TestEqual(TEXT("un seul rafraichissement pour 100 editions"), Refreshes, 1);
	TestEqual(TEXT("les 100 publications sont dans le lot"), SetsPerRefresh, 100);
	TestEqual(TEXT("10 entites distinctes dans le lot"), EntitiesPerRefresh, 10);
	TestEqual(TEXT("la vue n'a ete mise a jour qu'une fois"), View.Received, 1);

	// La vue a rattrape la base apres un seul rafraichissement : 0 ecart.
	int32 Mismatches = 0;
	for (int32 Index = 0; Index < Batch.Num(); ++Index)
	{
		FScenoFixture DbRow;
		if (!Fixtures.GetById(Batch[Index].Id, DbRow))
		{
			++Mismatches;
			continue;
		}

		const FScenoFixture* Seen = View.Model.Find(Batch[Index].Id);
		if (Seen == nullptr
			|| Seen->Universe != DbRow.Universe
			|| Seen->Address != DbRow.Address
			|| !Seen->Location.Equals(DbRow.Location, 0.01)
			|| Seen->Revision != DbRow.Revision)
		{
			++Mismatches;
		}
	}
	TestEqual(TEXT("0 desynchronisation apres un rafraichissement"), Mismatches, 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
