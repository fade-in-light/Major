// Copyright Epic Games, Inc. All Rights Reserved.

#include "Viewport/SScenoViewport.h"

#include "HAL/PlatformTime.h"

#include "InputCoreTypes.h"
#include "Slate/SceneViewport.h"
#include "Viewport/ScenoViewportClient.h"
#include "Widgets/SViewport.h"

void SScenoViewport::Construct(const FArguments& InArgs)
{
	Client = MakeShared<FScenoViewportClient>();
	Client->SetViewportSize(InArgs._InitialViewportSize);
	// La camera par defaut vient du client (vue 3/4) : la reecrire ici annulerait ce choix.

	ChildSlot
	[
		SAssignNew(ViewportWidget, SViewport)
	];

	// Le SceneViewport a besoin du widget qui l'affiche : il est donc cree apres la SViewport,
	// puis branche dessus. C'est l'ordre impose par l'API du moteur.
	if (ViewportWidget.IsValid() && Client.IsValid())
	{
		SceneViewport = MakeShared<FSceneViewport>(Client.Get(), ViewportWidget);
		ViewportWidget->SetViewportInterface(SceneViewport.ToSharedRef());
	}
}

void SScenoViewport::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime,
	const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	if (!Client.IsValid())
	{
		return;
	}

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (Size.X > 0.0 && Size.Y > 0.0)
	{
		Client->SetViewportSize(Size);
	}
	Client->Tick(InDeltaTime);

	// Une FSceneViewport ne se redessine que sur invalidation : sans cet appel, la fenetre
	// affiche une seule image et la mesure de cadence n'a plus rien a mesurer.
	const double TTickEnd = FPlatformTime::Seconds();
	if (SceneViewport.IsValid())
	{
		const double TInvStart = FPlatformTime::Seconds();
		SceneViewport->InvalidateDisplay();
		const double TInvEnd = FPlatformTime::Seconds();
		static int32 TickLogCounter = 0;
		if (++TickLogCounter % 120 == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("[ScenoViewportTick] InvalidateDisplay %.3f ms, Tick total %.3f ms"),
				(TInvEnd - TInvStart) * 1000.0, (TInvEnd - TTickEnd + (TInvEnd - TInvStart)) * 1000.0);
		}
	}
}

int32 SScenoViewport::ButtonIndex(const FPointerEvent& MouseEvent)
{
	const FKey Button = MouseEvent.GetEffectingButton();
	if (Button == EKeys::LeftMouseButton)
	{
		return 0;
	}
	if (Button == EKeys::RightMouseButton)
	{
		return 1;
	}
	if (Button == EKeys::MiddleMouseButton)
	{
		return 2;
	}
	return 3;
}

FReply SScenoViewport::OnMouseButtonDown(const FGeometry& MyGeometry,
	const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	Client->OnMouseButtonDown(ButtonIndex(MouseEvent), Local);

	if (Client->IsDragging())
	{
		// Capture : la camera continue de tourner meme si le curseur sort du widget.
		return FReply::Handled().CaptureMouse(SharedThis(this))
			.SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	return FReply::Handled();
}

FReply SScenoViewport::OnMouseButtonUp(const FGeometry& MyGeometry,
	const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	Client->OnMouseButtonUp(ButtonIndex(MouseEvent));
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SScenoViewport::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	Client->OnMouseMove(Local);
	return FReply::Handled();
}

FReply SScenoViewport::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	Client->OnMouseWheel(MouseEvent.GetWheelDelta());
	return FReply::Handled();
}

FReply SScenoViewport::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	// Historique d'edition : Ctrl+Z / Ctrl+Y (et Ctrl+Shift+Z), independant de la disposition.
	if (InKeyEvent.IsControlDown())
	{
		const FKey Key = InKeyEvent.GetKey();
		if (Key == EKeys::Z)
		{
			if (InKeyEvent.IsShiftDown())
			{
				Client->Redo();
			}
			else
			{
				Client->Undo();
			}
			return FReply::Handled();
		}
		if (Key == EKeys::Y)
		{
			Client->Redo();
			return FReply::Handled();
		}
	}

	// Maj + W/Z/S/A/Q/D : deplace la fixture selectionnee dans le plan du sol.
	if (InKeyEvent.IsShiftDown() && Client->GetSelectedFixtureIndex() >= 0)
	{
		const TCHAR MoveCh = InKeyEvent.GetCharacter();
		if (MoveCh != 0)
		{
			FString MoveKey;
			MoveKey.AppendChar(MoveCh);
			if (Client->MoveSelectedByKey(MoveKey))
			{
				return FReply::Handled();
			}
		}
		if (Client->MoveSelectedByKey(InKeyEvent.GetKey().ToString()))
		{
			return FReply::Handled();
		}
	}

	// Robustesse aux dispositions non-QWERTY (AZERTY, QWERTZ...) : la touche physique qui
	// produit une lettre donne un nom de touche different selon l'OS (ex. sur AZERTY, la
	// touche marquee M est a la position de la virgule en QWERTY et UE l'envoie comme
	// "Comma"). On privilegie donc le caractere reellement produit par le clavier, qui est
	// independant de la disposition, avant de retomber sur le nom de la touche.
	const TCHAR Ch = InKeyEvent.GetCharacter();
	const bool bPrintableAscii = (Ch != 0) &&
		((Ch >= TEXT('a') && Ch <= TEXT('z')) || (Ch >= TEXT('A') && Ch <= TEXT('Z')) ||
		 (Ch >= TEXT('0') && Ch <= TEXT('9')));
	if (bPrintableAscii)
	{
		FString CharStr;
		CharStr.AppendChar(Ch);
		if (Client->OnKeyDown(CharStr))
		{
			return FReply::Handled();
		}
	}

	if (Client->OnKeyDown(InKeyEvent.GetKey().ToString()))
	{
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SScenoViewport::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!Client.IsValid())
	{
		return FReply::Unhandled();
	}

	// Meme logique que OnKeyDown pour rester coherent (evite les touches de deplacement
	// qui resteraient activees sur un clavier non-QWERTY).
	const TCHAR Ch = InKeyEvent.GetCharacter();
	const bool bPrintableAscii = (Ch != 0) &&
		((Ch >= TEXT('a') && Ch <= TEXT('z')) || (Ch >= TEXT('A') && Ch <= TEXT('Z')) ||
		 (Ch >= TEXT('0') && Ch <= TEXT('9')));
	if (bPrintableAscii)
	{
		FString CharStr;
		CharStr.AppendChar(Ch);
		Client->OnKeyUp(CharStr);
	}
	else
	{
		Client->OnKeyUp(InKeyEvent.GetKey().ToString());
	}
	return FReply::Handled();
}
