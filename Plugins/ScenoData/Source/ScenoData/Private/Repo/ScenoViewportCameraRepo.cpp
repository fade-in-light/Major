// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoViewportCameraRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"
#include "Scene/ScenoViewportModel.h"

namespace
{
	void ReadCamera(const FSQLitePreparedStatement& Statement, FScenoViewportCamera& OutCamera)
	{
		OutCamera.Target = FVector(
			ScenoRepo::ReadFloat(Statement, TEXT("target_x")),
			ScenoRepo::ReadFloat(Statement, TEXT("target_y")),
			ScenoRepo::ReadFloat(Statement, TEXT("target_z")));
		OutCamera.Yaw = ScenoRepo::ReadFloat(Statement, TEXT("yaw"));
		OutCamera.Pitch = ScenoRepo::ReadFloat(Statement, TEXT("pitch"));
		OutCamera.Distance = ScenoRepo::ReadFloat(Statement, TEXT("distance"));
		OutCamera.OrthoWidth = ScenoRepo::ReadFloat(Statement, TEXT("ortho_width"));
		OutCamera.bOrtho = ScenoRepo::ReadBool(Statement, TEXT("b_ortho"));
		OutCamera.bBloom = ScenoRepo::ReadBool(Statement, TEXT("bloom"));
		OutCamera.Exposure = ScenoRepo::ReadFloat(Statement, TEXT("exposure"));
		OutCamera.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));

		EScenoViewMode Mode = EScenoViewMode::Shaded;
		if (ScenoViewModes::FromString(ScenoRepo::ReadString(Statement, TEXT("view_mode")), Mode))
		{
			OutCamera.ViewMode = Mode;
		}

		// Une camera enregistree hors bornes (ancienne version, edition manuelle) est ramenee
		// dans son domaine a la lecture : le viewport ne doit jamais heriter d'un lacet infini.
		ScenoViewport::Sanitize(OutCamera);
	}
}

bool FScenoViewportCameraRepo::Save(const FString& ProjectId,
	const FScenoViewportCamera& Camera)
{
	if (ProjectId.IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO viewport_camera (project_id, target_x, target_y, target_z, yaw, pitch, ")
		TEXT("distance, ortho_width, b_ortho, view_mode, bloom, exposure, revision) ")
		TEXT("VALUES (:project, :tx, :ty, :tz, :yaw, :pitch, :distance, :width, :ortho, :mode, ")
		TEXT(":bloom, :exposure, 1) ")
		TEXT("ON CONFLICT(project_id) DO UPDATE SET target_x = :tx, target_y = :ty, ")
		TEXT("target_z = :tz, yaw = :yaw, pitch = :pitch, distance = :distance, ")
		TEXT("ortho_width = :width, b_ortho = :ortho, view_mode = :mode, bloom = :bloom, ")
		TEXT("exposure = :exposure, revision = viewport_camera.revision + 1;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	FScenoViewportCamera Clean = Camera;
	ScenoViewport::Sanitize(Clean);

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.SetBindingValueByName(TEXT(":tx"), Clean.Target.X);
	Statement.SetBindingValueByName(TEXT(":ty"), Clean.Target.Y);
	Statement.SetBindingValueByName(TEXT(":tz"), Clean.Target.Z);
	Statement.SetBindingValueByName(TEXT(":yaw"), Clean.Yaw);
	Statement.SetBindingValueByName(TEXT(":pitch"), Clean.Pitch);
	Statement.SetBindingValueByName(TEXT(":distance"), Clean.Distance);
	Statement.SetBindingValueByName(TEXT(":width"), Clean.OrthoWidth);
	Statement.SetBindingValueByName(TEXT(":ortho"), static_cast<int32>(Clean.bOrtho ? 1 : 0));
	Statement.SetBindingValueByName(TEXT(":mode"), FString(ScenoViewModes::ToString(Clean.ViewMode)));
	Statement.SetBindingValueByName(TEXT(":bloom"), static_cast<int32>(Clean.bBloom ? 1 : 0));
	Statement.SetBindingValueByName(TEXT(":exposure"), Clean.Exposure);
	return Statement.Execute();
}

bool FScenoViewportCameraRepo::Load(const FString& ProjectId, FScenoViewportCamera& OutCamera)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT target_x, target_y, target_z, yaw, pitch, distance, ortho_width, b_ortho, ")
		TEXT("view_mode, bloom, exposure, revision FROM viewport_camera ")
		TEXT("WHERE project_id = :project LIMIT 1;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);

	const int64 Rows = Statement.Execute([&OutCamera](const FSQLitePreparedStatement& InStatement)
	{
		ReadCamera(InStatement, OutCamera);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1;
}

FScenoViewportCamera FScenoViewportCameraRepo::LoadOrDefault(const FString& ProjectId)
{
	FScenoViewportCamera Camera = ScenoViewport::MakeDefault();
	Load(ProjectId, Camera);
	return Camera;
}
