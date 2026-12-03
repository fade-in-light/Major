// Copyright Epic Games, Inc. All Rights Reserved.

#include "Checklist/ScenoChecklist.h"

const TCHAR* ScenoChecklistStateToString(EScenoChecklistItemState State)
{
	switch (State)
	{
	case EScenoChecklistItemState::Pass:
		return TEXT("conforme");
	case EScenoChecklistItemState::Fail:
		return TEXT("non conforme");
	case EScenoChecklistItemState::NotApplicable:
		return TEXT("sans objet");
	default:
		return TEXT("a faire");
	}
}

const TCHAR* ScenoChecklistStateToGlyph(EScenoChecklistItemState State)
{
	switch (State)
	{
	case EScenoChecklistItemState::Pass:
		return TEXT("[x]");
	case EScenoChecklistItemState::Fail:
		return TEXT("[!]");
	case EScenoChecklistItemState::NotApplicable:
		return TEXT("[-]");
	default:
		return TEXT("[ ]");
	}
}

namespace
{
	const TCHAR* AutomaticSection = TEXT("Controles automatiques");
	const TCHAR* ManualSection = TEXT("Controles manuels");

	FString NewItemId()
	{
		return FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens);
	}

	FScenoChecklistItem* FindItem(FScenoChecklistRun& Run, const FString& ItemId)
	{
		return Run.Items.FindByPredicate([&ItemId](const FScenoChecklistItem& Item)
		{
			return Item.Id == ItemId;
		});
	}
}

FScenoChecklistRun ScenoChecklist::MakeRun(const FString& ProjectId, const FString& Title,
	const FString& Author, int64 NowUnix)
{
	FScenoChecklistRun Run;
	Run.Id = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens);
	Run.ProjectId = ProjectId;
	Run.Revision = 1;
	Run.Title = Title.TrimStartAndEnd().IsEmpty() ? TEXT("Checklist de conformite") : Title;
	Run.Author = Author;
	Run.CreatedAt = NowUnix;

	const TArray<FScenoValidationRuleInfo> Rules =
		FScenoValidationEngine::DescribeRules(FScenoValidationEngine::DefaultRules());
	for (const FScenoValidationRuleInfo& Rule : Rules)
	{
		FScenoChecklistItem& Item = Run.Items.AddDefaulted_GetRef();
		Item.Id = NewItemId();
		Item.Position = Run.Items.Num() - 1;
		Item.Section = AutomaticSection;
		Item.Label = Rule.Label.IsEmpty() ? Rule.Id : Rule.Label;
		Item.RuleId = Rule.Id;
		Item.bBlocking = Rule.Severity != EScenoValidationSeverity::Info;
	}

	return Run;
}

bool ScenoChecklist::AddManualItem(FScenoChecklistRun& Run, const FString& Section,
	const FString& Label, bool bBlocking, FString& OutError)
{
	OutError.Reset();
	if (Run.IsSealed())
	{
		OutError = TEXT("checklist signee : creer une nouvelle revision");
		return false;
	}

	const FString CleanLabel = Label.TrimStartAndEnd();
	if (CleanLabel.IsEmpty())
	{
		OutError = TEXT("libelle vide");
		return false;
	}

	const FString CleanSection = Section.TrimStartAndEnd();
	FScenoChecklistItem& Item = Run.Items.AddDefaulted_GetRef();
	Item.Id = NewItemId();
	Item.Position = Run.Items.Num() - 1;
	Item.Section = CleanSection.IsEmpty() ? FString(ManualSection) : CleanSection;
	Item.Label = CleanLabel;
	Item.bBlocking = bBlocking;
	return true;
}

bool ScenoChecklist::SetItemState(FScenoChecklistRun& Run, const FString& ItemId,
	EScenoChecklistItemState State, const FString& Author, const FString& Note,
	int64 NowUnix, FString& OutError)
{
	OutError.Reset();
	if (Run.IsSealed())
	{
		OutError = TEXT("checklist signee : etat fige, creer une nouvelle revision");
		return false;
	}

	FScenoChecklistItem* Item = FindItem(Run, ItemId);
	if (Item == nullptr)
	{
		OutError = TEXT("item inconnu");
		return false;
	}

	const FString CleanNote = Note.TrimStartAndEnd();
	if (State == EScenoChecklistItemState::Pass && Item->bBlocking && CleanNote.IsEmpty())
	{
		OutError = TEXT("preuve exigee : renseigner la note avant de declarer conforme");
		return false;
	}

	Item->State = State;
	Item->Note = CleanNote;
	Item->Author = Author;
	Item->UpdatedAt = NowUnix;
	return true;
}

void ScenoChecklist::ApplyValidation(FScenoChecklistRun& Run,
	const TArray<FScenoValidationIssue>& Issues, const FString& Author, int64 NowUnix)
{
	if (Run.IsSealed())
	{
		return;
	}

	for (FScenoChecklistItem& Item : Run.Items)
	{
		if (!Item.IsAutomatic() || Item.State == EScenoChecklistItemState::NotApplicable)
		{
			continue;
		}

		int32 Count = 0;
		int32 Errors = 0;
		for (const FScenoValidationIssue& Issue : Issues)
		{
			if (Issue.RuleId == Item.RuleId)
			{
				++Count;
				Errors += Issue.Severity == EScenoValidationSeverity::Error ? 1 : 0;
			}
		}

		Item.State = Count == 0 ? EScenoChecklistItemState::Pass : EScenoChecklistItemState::Fail;
		Item.Note = Count == 0
			? FString(TEXT("aucune alerte"))
			: FString::Printf(TEXT("%d alerte(s), dont %d erreur(s)"), Count, Errors);
		Item.Author = Author;
		Item.UpdatedAt = NowUnix;
	}
}

FScenoChecklistStatus ScenoChecklist::Evaluate(const FScenoChecklistRun& Run)
{
	FScenoChecklistStatus Status;
	Status.Total = Run.Items.Num();

	for (const FScenoChecklistItem& Item : Run.Items)
	{
		switch (Item.State)
		{
		case EScenoChecklistItemState::Pass:
			++Status.Passed;
			break;
		case EScenoChecklistItemState::Fail:
			++Status.Failed;
			break;
		case EScenoChecklistItemState::NotApplicable:
			++Status.NotApplicable;
			break;
		default:
			++Status.Open;
			break;
		}

		if (!Item.bBlocking)
		{
			continue;
		}

		++Status.Blocking;
		if (Item.State == EScenoChecklistItemState::Todo || Item.State == EScenoChecklistItemState::Fail)
		{
			++Status.BlockingOpen;
			Status.Blockers.Add(FString::Printf(TEXT("%s : %s"), *Item.Label,
				ScenoChecklistStateToString(Item.State)));
		}
	}

	Status.bReady = Status.Total > 0 && Status.BlockingOpen == 0;
	return Status;
}

bool ScenoChecklist::Seal(FScenoChecklistRun& Run, const TArray<FScenoValidationIssue>& Issues,
	const FString& SealedBy, int64 NowUnix, FString& OutError)
{
	OutError.Reset();
	if (Run.IsSealed())
	{
		OutError = TEXT("checklist deja signee");
		return false;
	}

	const FString CleanBy = SealedBy.TrimStartAndEnd();
	if (CleanBy.IsEmpty())
	{
		OutError = TEXT("signataire manquant : la checklist est nominative");
		return false;
	}

	ApplyValidation(Run, Issues, CleanBy, NowUnix);

	const FScenoChecklistStatus Status = Evaluate(Run);
	if (!Status.bReady)
	{
		OutError = Status.Total == 0
			? FString(TEXT("aucun item : rien a signer"))
			: FString::Printf(TEXT("%d item(s) bloquant(s) non resolu(s)"), Status.BlockingOpen);
		return false;
	}

	Run.SealedAt = NowUnix;
	Run.SealedBy = CleanBy;
	return true;
}
