// Copyright Epic Games, Inc. All Rights Reserved.

#include "Commands/ScenoAppCommands.h"

#include "Style/ScenoAppStyle.h"

#define LOCTEXT_NAMESPACE "ScenoApp"

FScenoAppCommands::FScenoAppCommands()
	: TCommands<FScenoAppCommands>(
		TEXT("ScenoApp"),
		NSLOCTEXT("ScenoApp", "ScenoAppCommands", "Application ScenoSuite"),
		NAME_None,
		FScenoAppStyle::GetStyleSetId())
{
}

void FScenoAppCommands::RegisterCommands()
{
	UI_COMMAND(NewProject, "Nouveau projet", "Cree un projet vide.", EUserInterfaceActionType::Button,
		FInputChord(EModifierKey::Control, EKeys::N));
	UI_COMMAND(OpenProject, "Ouvrir...", "Ouvre un projet existant.", EUserInterfaceActionType::Button,
		FInputChord(EModifierKey::Control, EKeys::O));
	UI_COMMAND(SaveProject, "Enregistrer", "Enregistre le projet courant.", EUserInterfaceActionType::Button,
		FInputChord(EModifierKey::Control, EKeys::S));

	UI_COMMAND(Undo, "Annuler", "Annule la derniere action.", EUserInterfaceActionType::Button,
		FInputChord(EModifierKey::Control, EKeys::Z));
	UI_COMMAND(Redo, "Retablir", "Retablit l'action annulee.", EUserInterfaceActionType::Button,
		FInputChord(EModifierKey::Control, EKeys::Y));
	UI_COMMAND(DeleteSelection, "Supprimer", "Supprime la selection.", EUserInterfaceActionType::Button,
		FInputChord(EKeys::Delete));

	UI_COMMAND(AddFixture, "Ajouter une fixture", "Depose la fixture courante dans la scene.",
		EUserInterfaceActionType::Button, FInputChord());

	UI_COMMAND(ToggleGrid, "Grille", "Affiche ou masque la grille.", EUserInterfaceActionType::ToggleButton,
		FInputChord(EKeys::G));
	UI_COMMAND(ResetLayout, "Reinitialiser la disposition", "Remet les quatre panneaux a leur place.",
		EUserInterfaceActionType::Button, FInputChord());

	UI_COMMAND(About, "A propos", "Version et etat de l'application.", EUserInterfaceActionType::Button,
		FInputChord());
}

namespace ScenoAppContext
{
	namespace
	{
		FScenoAppContext CurrentContext;
	}

	FScenoAppContext& Get()
	{
		return CurrentContext;
	}

	void Set(const FScenoAppContext& NewContext)
	{
		CurrentContext = NewContext;
	}

	void Reset()
	{
		CurrentContext = FScenoAppContext();
	}
}

void BindScenoAppCommands(const TSharedRef<FUICommandList>& CommandList, const FScenoAppActionSet& Actions)
{
	const FScenoAppCommands& Commands = FScenoAppCommands::Get();

	auto Bind = [&CommandList](const TSharedPtr<FUICommandInfo>& Command,
		const TFunction<void()>& Action, const TFunction<bool()>& CanExecute)
	{
		if (!Command.IsValid())
		{
			return;
		}
		// Une action absente reste mappee (no-op) : la regle d'activation est testable
		// sans fenetre, et un menu ne peut pas pointer sur une commande non mappee.
		CommandList->MapAction(Command.ToSharedRef(),
			FExecuteAction::CreateLambda(Action ? Action : []() {}),
			FCanExecuteAction::CreateLambda(CanExecute ? CanExecute : []() { return true; }));
	};

	Bind(Commands.NewProject, Actions.NewProject, []() { return true; });
	Bind(Commands.OpenProject, Actions.OpenProject, []() { return true; });
	Bind(Commands.SaveProject, Actions.SaveProject,
		[]() { return ScenoAppContext::Get().bProjectOpen; });

	Bind(Commands.Undo, Actions.Undo, []() { return ScenoAppContext::Get().bCanUndo; });
	Bind(Commands.Redo, Actions.Redo, []() { return ScenoAppContext::Get().bCanRedo; });
	Bind(Commands.DeleteSelection, Actions.DeleteSelection,
		[]() { return ScenoAppContext::Get().bHasSelection; });

	Bind(Commands.AddFixture, Actions.AddFixture,
		[]() { return ScenoAppContext::Get().bProjectOpen; });

	Bind(Commands.ToggleGrid, Actions.ToggleGrid, []() { return true; });
	Bind(Commands.ResetLayout, Actions.ResetLayout, []() { return true; });
	Bind(Commands.About, Actions.About, []() { return true; });
}

#undef LOCTEXT_NAMESPACE
