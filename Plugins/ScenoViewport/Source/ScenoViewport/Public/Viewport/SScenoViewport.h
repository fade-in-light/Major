// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class FSceneViewport;
class FScenoViewportClient;
class SViewport;

/**
 * Hote Slate du viewport (E17) : une `SViewport` qui detient un `FSceneViewport` et le client
 * runtime `FScenoViewportClient`.
 *
 * Le widget reste mince : il transmet souris et clavier au client et n'implemente que le
 * panneau d'affichage 3D (T7). Tout ce qui est verifiable (projection, volumes, gestes) est
 * dans ScenoData et le client, donc testable sans fenetre.
 */
class SCENOVIEWPORT_API SScenoViewport : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SScenoViewport)
		: _InitialViewportSize(1280.0f, 720.0f)
	{}
		SLATE_ARGUMENT(FVector2D, InitialViewportSize)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime,
		const float InDeltaTime) override;

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry,
		const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry,
		const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

	/** Client expose pour brancher un projet, une base ou un panneau de reglages. */
	TSharedPtr<FScenoViewportClient> GetClient() const { return Client; }

private:
	/** Bouton souris Slate -> index attendu par le client (0 gauche, 1 droit, 2 milieu). */
	static int32 ButtonIndex(const FPointerEvent& MouseEvent);

	TSharedPtr<FScenoViewportClient> Client;
	TSharedPtr<FSceneViewport> SceneViewport;
	TSharedPtr<SViewport> ViewportWidget;
};
