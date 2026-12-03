// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Checklist/ScenoChecklist.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoChecklistRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeChecklistTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/ChecklistTests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	FScenoValidationIssue MakeRuleIssue(const TCHAR* RuleId)
	{
		FScenoValidationIssue Issue;
		Issue.RuleId = RuleId;
		Issue.Severity = EScenoValidationSeverity::Error;
		Issue.Message = TEXT("alerte de test");
		return Issue;
	}

	const FScenoChecklistItem* FindByRule(const FScenoChecklistRun& Run, const TCHAR* RuleId)
	{
		return Run.Items.FindByPredicate([RuleId](const FScenoChecklistItem& Item)
		{
			return Item.RuleId == RuleId;
		});
	}

	const FScenoChecklistItem* FindByLabel(const FScenoChecklistRun& Run, const TCHAR* Label)
	{
		return Run.Items.FindByPredicate([Label](const FScenoChecklistItem& Item)
		{
			return Item.Label == Label;
		});
	}
}

/**
 * Modele de checklist (P2) : items alimentes par les regles, preuve exigee pour declarer
 * conforme un item bloquant, etat « pret a ouvrir » et signature qui fige la revision.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoChecklistModelTest,
	"Sceno.Checklist.Model",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoChecklistModelTest::RunTest(const FString& Parameters)
{
	FScenoChecklistRun Run = ScenoChecklist::MakeRun(TEXT("projet-1"), TEXT("Montage"), TEXT("Camille"), 1000);

	TestEqual(TEXT("un item par regle de validation"), Run.Items.Num(), 5);
	TestTrue(TEXT("revision initiale"), Run.Revision == 1);
	TestFalse(TEXT("brouillon"), Run.IsSealed());

	int32 Automatic = 0;
	for (const FScenoChecklistItem& Item : Run.Items)
	{
		Automatic += Item.IsAutomatic() ? 1 : 0;
	}
	TestEqual(TEXT("items automatiques"), Automatic, Run.Items.Num());
	TestNotNull(TEXT("item de collision DMX"),
		FindByRule(Run, ScenoValidationRuleIds::DmxOverlap));

	// Aucun contenu reglementaire invente : un item metier se saisit, il n'est pas fourni.
	FString Error;
	TestFalse(TEXT("libelle vide refuse"),
		ScenoChecklist::AddManualItem(Run, TEXT("Sorties"), TEXT("   "), true, Error));
	TestTrue(TEXT("item manuel ajoute"),
		ScenoChecklist::AddManualItem(Run, TEXT("Sorties"), TEXT("Extincteurs verifies"), true, Error));
	const FScenoChecklistItem* Manual = FindByLabel(Run, TEXT("Extincteurs verifies"));
	TestNotNull(TEXT("item manuel present"), Manual);
	if (Manual == nullptr)
	{
		return false;
	}
	TestFalse(TEXT("item manuel non automatique"), Manual->IsAutomatic());
	TestTrue(TEXT("item manuel bloquant"), Manual->bBlocking);

	// Cocher sans preuve : refuse sur un item bloquant.
	TestFalse(TEXT("conforme sans note refuse"),
		ScenoChecklist::SetItemState(Run, Manual->Id, EScenoChecklistItemState::Pass,
			TEXT("Camille"), TEXT(""), 1001, Error));
	TestTrue(TEXT("motif de la preuve"), Error.Contains(TEXT("preuve")));
	TestTrue(TEXT("conforme avec note accepte"),
		ScenoChecklist::SetItemState(Run, Manual->Id, EScenoChecklistItemState::Pass,
			TEXT("Camille"), TEXT("RTO 2A verifie au poste"), 1001, Error));
	TestTrue(TEXT("non conforme accepte avec constat"),
		ScenoChecklist::SetItemState(Run, Manual->Id, EScenoChecklistItemState::Fail,
			TEXT("Camille"), TEXT("deux extincteurs manquants"), 1002, Error));

	// Les alertes de validation alimentent les items automatiques.
	TArray<FScenoValidationIssue> Issues;
	Issues.Add(MakeRuleIssue(ScenoValidationRuleIds::DmxOverlap));
	ScenoChecklist::ApplyValidation(Run, Issues, TEXT("Camille"), 1003);
	const FScenoChecklistItem* Overlap = FindByRule(Run, ScenoValidationRuleIds::DmxOverlap);
	TestNotNull(TEXT("item DMX"), Overlap);
	if (Overlap == nullptr)
	{
		return false;
	}
	TestTrue(TEXT("alerte -> non conforme"), Overlap->State == EScenoChecklistItemState::Fail);
	TestTrue(TEXT("note d'alerte"), Overlap->Note.Contains(TEXT("1 alerte")));

	const FScenoChecklistItem* Budget = FindByRule(Run, ScenoValidationRuleIds::PowerBudget);
	TestNotNull(TEXT("item puissance"), Budget);
	if (Budget != nullptr)
	{
		TestTrue(TEXT("regle muette -> conforme"), Budget->State == EScenoChecklistItemState::Pass);
		TestEqual(TEXT("note sans alerte"), Budget->Note, FString(TEXT("aucune alerte")));
	}

	FScenoChecklistStatus Status = ScenoChecklist::Evaluate(Run);
	TestFalse(TEXT("pas pret avec une alerte"), Status.bReady);
	TestTrue(TEXT("au moins un bloquant"), Status.Blocking >= 1);
	TestTrue(TEXT("blocage motive"), Status.Blockers.Num() >= 1);
	TestEqual(TEXT("items comptes"), Status.Total, Run.Items.Num());

	// Signature refusee tant qu'un item bloquant est non conforme.
	TestFalse(TEXT("signature refusee"), ScenoChecklist::Seal(Run, Issues, TEXT("Camille"), 1004, Error));
	TestTrue(TEXT("motif du refus"), Error.Contains(TEXT("bloquant")));

	// Un projet sans DMX peut declarer la regle sans objet : elle cesse de bloquer.
	const FString OverlapId = Overlap->Id;
	TestTrue(TEXT("sans objet autorise"),
		ScenoChecklist::SetItemState(Run, OverlapId, EScenoChecklistItemState::NotApplicable,
			TEXT("Camille"), TEXT("aucun reseau DMX sur ce montage"), 1005, Error));
	TestTrue(TEXT("item manuel remis conforme"),
		ScenoChecklist::SetItemState(Run, Manual->Id, EScenoChecklistItemState::Pass,
			TEXT("Camille"), TEXT("RTO 2A verifie au poste"), 1005, Error));

	Status = ScenoChecklist::Evaluate(Run);
	TestTrue(TEXT("pret a ouvrir"), Status.bReady);
	TestEqual(TEXT("aucun bloquant ouvert"), Status.BlockingOpen, 0);

	TestTrue(TEXT("signature acceptee"), ScenoChecklist::Seal(Run, Issues, TEXT("Camille"), 1006, Error));
	TestTrue(TEXT("checklist signee"), Run.IsSealed());
	TestEqual(TEXT("signataire"), Run.SealedBy, FString(TEXT("Camille")));
	TestTrue(TEXT("date de signature"), Run.SealedAt == 1006);

	// Une revision signee ne se modifie plus.
	TestFalse(TEXT("etat fige apres signature"),
		ScenoChecklist::SetItemState(Run, Manual->Id, EScenoChecklistItemState::Fail,
			TEXT("Camille"), TEXT("retour en arriere"), 1007, Error));
	TestFalse(TEXT("item refuse apres signature"),
		ScenoChecklist::AddManualItem(Run, TEXT("Sorties"), TEXT("Autre controle"), true, Error));
	TestFalse(TEXT("double signature refusee"),
		ScenoChecklist::Seal(Run, Issues, TEXT("Camille"), 1008, Error));

	AddInfo(FString::Printf(TEXT("Modele : %d item(s), %d bloquant(s), signature a %d"),
		Run.Items.Num(), Status.Blocking, Run.SealedAt));
	return true;
}

/**
 * Persistance : une revision par document, items dans l'ordre, et refus d'ecrire dans une
 * revision signee depuis le depot (pas seulement depuis l'UI).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoChecklistPersistenceTest,
	"Sceno.Checklist.Persistence",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoChecklistPersistenceTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeChecklistTestDirectory(TEXT("persistance"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("checklist.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Salle des fetes");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		return false;
	}

	FScenoChecklistRepo Checklists(Database);
	FScenoChecklistRun Run = ScenoChecklist::MakeRun(Project.Id, TEXT("Montage"), TEXT("Camille"), 2000);
	TestTrue(TEXT("item manuel"), ScenoChecklist::AddManualItem(Run, TEXT("Sorties"),
		TEXT("Extincteurs verifies"), true, Error));
	const FString ManualId = Run.Items.Last().Id;
	TestTrue(TEXT("item manuel conforme"), ScenoChecklist::SetItemState(Run, ManualId,
		EScenoChecklistItemState::Pass, TEXT("Camille"), TEXT("deux RTO 2A au poste"), 2001, Error));

	TestTrue(TEXT("revision ecrite"), Checklists.Create(Run));
	TestEqual(TEXT("revision 1"), Run.Revision, 1);

	FScenoChecklistRun Loaded;
	TestTrue(TEXT("revision relue"), Checklists.Load(Run.Id, Loaded));
	TestEqual(TEXT("titre"), Loaded.Title, FString(TEXT("Montage")));
	TestEqual(TEXT("items relus"), Loaded.Items.Num(), 6);
	TestEqual(TEXT("revision relue"), Loaded.Revision, 1);
	const FScenoChecklistItem* LoadedManual = FindByLabel(Loaded, TEXT("Extincteurs verifies"));
	TestNotNull(TEXT("item manuel relu"), LoadedManual);
	if (LoadedManual != nullptr)
	{
		TestTrue(TEXT("etat relu"), LoadedManual->State == EScenoChecklistItemState::Pass);
		TestEqual(TEXT("preuve relue"), LoadedManual->Note, FString(TEXT("deux RTO 2A au poste")));
		TestEqual(TEXT("auteur relu"), LoadedManual->Author, FString(TEXT("Camille")));
	}

	TestEqual(TEXT("prochaine revision"), Checklists.NextRevision(Project.Id), 2);

	// Mise a jour d'un item avant signature.
	FScenoChecklistItem Change = Loaded.Items[0];
	Change.State = EScenoChecklistItemState::NotApplicable;
	Change.Note = TEXT("non applicable ici");
	Change.Author = TEXT("Camille");
	Change.UpdatedAt = 2002;
	TestTrue(TEXT("item mis a jour"), Checklists.UpdateItem(Error, Run.Id, Change));
	FScenoChecklistRun Patched;
	TestTrue(TEXT("revision relue apres mise a jour"), Checklists.Load(Run.Id, Patched));
	TestTrue(TEXT("etat persiste"), Patched.Items[0].State == EScenoChecklistItemState::NotApplicable);
	TestEqual(TEXT("note persistee"), Patched.Items[0].Note, FString(TEXT("non applicable ici")));

	// Signature puis verrouillage.
	TestTrue(TEXT("signature en memoire"), ScenoChecklist::Seal(Loaded, {}, TEXT("Camille"), 2003, Error));
	TestTrue(TEXT("signature en base"), Checklists.SealRun(Run.Id, TEXT("Camille"), 2003));
	FScenoChecklistRun Sealed;
	TestTrue(TEXT("revision signee relue"), Checklists.Load(Run.Id, Sealed));
	TestTrue(TEXT("signee"), Sealed.IsSealed());
	TestEqual(TEXT("signataire"), Sealed.SealedBy, FString(TEXT("Camille")));
	TestTrue(TEXT("date de signature"), Sealed.SealedAt == 2003);

	TestFalse(TEXT("ecriture refusee apres signature"), Checklists.UpdateItem(Error, Run.Id, Change));
	TestTrue(TEXT("motif du refus"), Error.Contains(TEXT("signee")));
	TestFalse(TEXT("double signature en base"), Checklists.SealRun(Run.Id, TEXT("Camille"), 2004));

	// Deuxieme revision : une correction passe par la, pas par une reecriture.
	FScenoChecklistRun Second = ScenoChecklist::MakeRun(Project.Id, TEXT("Montage"), TEXT("Noe"), 3000);
	TestTrue(TEXT("seconde revision ecrite"), Checklists.Create(Second));
	TestEqual(TEXT("revision 2"), Second.Revision, 2);
	TestEqual(TEXT("prochaine revision"), Checklists.NextRevision(Project.Id), 3);

	TArray<FString> RunIds;
	TestEqual(TEXT("deux revisions listees"), Checklists.ListRuns(Project.Id, RunIds), 2);
	if (RunIds.Num() == 2)
	{
		TestEqual(TEXT("la plus recente en tete"), RunIds[0], Second.Id);
	}

	FScenoChecklistRun Latest;
	TestTrue(TEXT("derniere revision lue"), Checklists.LoadLatest(Project.Id, Latest));
	TestEqual(TEXT("derniere revision"), Latest.Revision, 2);

	AddInfo(FString::Printf(TEXT("Persistance : %d revision(s), %d item(s) sur la premiere"),
		RunIds.Num(), Loaded.Items.Num()));

	Database.Close();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
