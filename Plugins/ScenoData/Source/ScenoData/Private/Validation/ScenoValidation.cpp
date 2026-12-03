// Copyright Epic Games, Inc. All Rights Reserved.

#include "Validation/ScenoValidation.h"

#include "Patch/ScenoPatchAllocator.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "Repo/ScenoTypeModes.h"
#include "Scene/ScenoPowerModel.h"

namespace
{
	constexpr double FallbackFixtureSizeCm = 40.0;

	struct FValidationRect2D
	{
		FVector2D Center = FVector2D::ZeroVector;
		FVector2D AxisX = FVector2D(1.0, 0.0);
		FVector2D AxisY = FVector2D(0.0, 1.0);
		FVector2D Half = FVector2D(FallbackFixtureSizeCm * 0.5, FallbackFixtureSizeCm * 0.5);
	};

	FValidationRect2D MakeRect(const FScenoValidationFixture& Fixture)
	{
		FValidationRect2D Rect;
		Rect.Center = FVector2D(Fixture.Location.X, Fixture.Location.Y);
		const double Yaw = FMath::DegreesToRadians(Fixture.Rotation.Yaw);
		Rect.AxisX = FVector2D(FMath::Cos(Yaw), FMath::Sin(Yaw));
		Rect.AxisY = FVector2D(-FMath::Sin(Yaw), FMath::Cos(Yaw));
		const double Width = Fixture.WidthCm > 0.0 ? Fixture.WidthCm : FallbackFixtureSizeCm;
		const double Depth = Fixture.DepthCm > 0.0 ? Fixture.DepthCm : FallbackFixtureSizeCm;
		Rect.Half = FVector2D(Width * 0.5, Depth * 0.5);
		return Rect;
	}

	/** SAT sur deux rectangles orientes : vrai si les surfaces se chevauchent. */
	bool Overlaps2D(const FValidationRect2D& A, const FValidationRect2D& B)
	{
		const FVector2D Delta = B.Center - A.Center;
		auto SeparatedOn = [&A, &B, &Delta](const FVector2D& Axis)
		{
			const double RadiusA = A.Half.X * FMath::Abs(FVector2D::DotProduct(A.AxisX, Axis))
				+ A.Half.Y * FMath::Abs(FVector2D::DotProduct(A.AxisY, Axis));
			const double RadiusB = B.Half.X * FMath::Abs(FVector2D::DotProduct(B.AxisX, Axis))
				+ B.Half.Y * FMath::Abs(FVector2D::DotProduct(B.AxisY, Axis));
			return FMath::Abs(FVector2D::DotProduct(Delta, Axis)) > RadiusA + RadiusB;
		};
		return !SeparatedOn(A.AxisX) && !SeparatedOn(A.AxisY)
			&& !SeparatedOn(B.AxisX) && !SeparatedOn(B.AxisY);
	}

	int32 EffectiveFootprint(const FScenoValidationFixture& Fixture)
	{
		return Fixture.Footprint > 0 ? FMath::Min(Fixture.Footprint, 512) : 1;
	}

	bool HasValidDmxRange(const FScenoValidationFixture& Fixture)
	{
		const int64 End = static_cast<int64>(Fixture.Address) + EffectiveFootprint(Fixture) - 1;
		return Fixture.Universe >= 1 && Fixture.Address >= 1 && Fixture.Address <= 512
			&& End <= 512;
	}

	class FScenoLayoutCollisionRule final : public IScenoValidationRule
	{
	public:
		virtual FString GetId() const override { return ScenoValidationRuleIds::LayoutCollision; }
		virtual FString GetLabel() const override { return TEXT("Collision 2D"); }
		virtual FString GetDescription() const override
		{
			return TEXT("Deux fixtures dont les emprises 2D se chevauchent (rotation comprise).");
		}
		virtual EScenoValidationSeverity GetDefaultSeverity() const override
		{
			return EScenoValidationSeverity::Warning;
		}

		virtual void Validate(const FScenoValidationScene& Scene,
			TArray<FScenoValidationIssue>& OutIssues) const override
		{
			for (int32 Left = 0; Left < Scene.Fixtures.Num(); ++Left)
			{
				const FScenoValidationFixture& A = Scene.Fixtures[Left];
				const FValidationRect2D RectA = MakeRect(A);
				for (int32 Right = Left + 1; Right < Scene.Fixtures.Num(); ++Right)
				{
					const FScenoValidationFixture& B = Scene.Fixtures[Right];
					if (!Overlaps2D(RectA, MakeRect(B)))
					{
						continue;
					}

					FScenoValidationIssue Issue;
					Issue.RuleId = GetId();
					Issue.Severity = GetDefaultSeverity();
					Issue.SubjectId = A.Id;
					Issue.SubjectLabel = A.Label;
					Issue.Message = FString::Printf(
						TEXT("Chevauchement 2D avec %s. Verifier l'implantation ou le calque."),
						*B.Label);
					OutIssues.Add(Issue);
				}
			}
		}
	};

	class FScenoDmxRangeRule final : public IScenoValidationRule
	{
	public:
		virtual FString GetId() const override { return ScenoValidationRuleIds::DmxRange; }
		virtual FString GetLabel() const override { return TEXT("Plage DMX invalide"); }
		virtual FString GetDescription() const override
		{
			return TEXT("Univers, adresse ou bloc de canaux hors des bornes DMX (1..512).");
		}
		virtual EScenoValidationSeverity GetDefaultSeverity() const override
		{
			return EScenoValidationSeverity::Error;
		}

		virtual void Validate(const FScenoValidationScene& Scene,
			TArray<FScenoValidationIssue>& OutIssues) const override
		{
			for (const FScenoValidationFixture& Fixture : Scene.Fixtures)
			{
				if (HasValidDmxRange(Fixture))
				{
					continue;
				}
				const int32 Footprint = EffectiveFootprint(Fixture);
				FScenoValidationIssue Issue;
				Issue.RuleId = GetId();
				Issue.Severity = GetDefaultSeverity();
				Issue.SubjectId = Fixture.Id;
				Issue.SubjectLabel = Fixture.Label;
				if (Fixture.Universe < 1)
				{
					Issue.Message = FString::Printf(TEXT("Univers DMX invalide : %d."), Fixture.Universe);
				}
				else if (Fixture.Address < 1 || Fixture.Address > 512)
				{
					Issue.Message = FString::Printf(TEXT("Adresse DMX invalide : U%d.%d."),
						Fixture.Universe, Fixture.Address);
				}
				else
				{
					Issue.Message = FString::Printf(
						TEXT("Le bloc de %d canaux U%d.%03d depasse 512 (fin a %d)."),
						Footprint, Fixture.Universe, Fixture.Address,
						Fixture.Address + Footprint - 1);
				}
				OutIssues.Add(Issue);
			}
		}
	};

	class FScenoDmxOverlapRule final : public IScenoValidationRule
	{
	public:
		virtual FString GetId() const override { return ScenoValidationRuleIds::DmxOverlap; }
		virtual FString GetLabel() const override { return TEXT("Chevauchement DMX"); }
		virtual FString GetDescription() const override
		{
			return TEXT("Deux fixtures occupent au moins un canal du meme univers.");
		}
		virtual EScenoValidationSeverity GetDefaultSeverity() const override
		{
			return EScenoValidationSeverity::Error;
		}

		virtual void Validate(const FScenoValidationScene& Scene,
			TArray<FScenoValidationIssue>& OutIssues) const override
		{
			for (int32 Left = 0; Left < Scene.Fixtures.Num(); ++Left)
			{
				const FScenoValidationFixture& A = Scene.Fixtures[Left];
				if (!HasValidDmxRange(A))
				{
					continue;
				}
				const int32 FootprintA = EffectiveFootprint(A);
				for (int32 Right = Left + 1; Right < Scene.Fixtures.Num(); ++Right)
				{
					const FScenoValidationFixture& B = Scene.Fixtures[Right];
					if (!HasValidDmxRange(B) || A.Universe != B.Universe)
					{
						continue;
					}
					const int32 FootprintB = EffectiveFootprint(B);
					if (!FScenoPatchAllocator::Overlaps(A.Address, FootprintA, B.Address, FootprintB))
					{
						continue;
					}

					FScenoValidationIssue Issue;
					Issue.RuleId = GetId();
					Issue.Severity = GetDefaultSeverity();
					Issue.SubjectId = A.Id;
					Issue.SubjectLabel = A.Label;
					Issue.Message = FString::Printf(
						TEXT("U%d.%03d-%03d chevauche %s (U%d.%03d-%03d)."),
						A.Universe, A.Address, A.Address + FootprintA - 1, *B.Label,
						B.Universe, B.Address, B.Address + FootprintB - 1);
					OutIssues.Add(Issue);
				}
			}
		}
	};

	class FScenoPowerBudgetRule final : public IScenoValidationRule
	{
	public:
		virtual FString GetId() const override { return ScenoValidationRuleIds::PowerBudget; }
		virtual FString GetLabel() const override { return TEXT("Budget electrique"); }
		virtual FString GetDescription() const override
		{
			return TEXT("Charge des circuits au-dela de la marge de 80 % ou du disjoncteur.");
		}
		virtual EScenoValidationSeverity GetDefaultSeverity() const override
		{
			return EScenoValidationSeverity::Error;
		}

		virtual void Validate(const FScenoValidationScene& Scene,
			TArray<FScenoValidationIssue>& OutIssues) const override
		{
			TMap<FString, TArray<FScenoPowerLoad>> LoadsByCircuit;
			for (const FScenoValidationFixture& Fixture : Scene.Fixtures)
			{
				if (Fixture.CircuitId.IsEmpty())
				{
					continue;
				}
				FScenoPowerLoad Load;
				Load.FixtureId = Fixture.Id;
				Load.Label = Fixture.Label;
				Load.Watts = Fixture.Watts;
				LoadsByCircuit.FindOrAdd(Fixture.CircuitId).Add(Load);
			}

			for (const FScenoValidationCircuit& Circuit : Scene.Circuits)
			{
				const TArray<FScenoPowerLoad>* Loads = LoadsByCircuit.Find(Circuit.Id);
				if (Loads == nullptr || Loads->Num() == 0)
				{
					continue;
				}

				FScenoCircuit CircuitModel;
				CircuitModel.Id = Circuit.Id;
				CircuitModel.Name = Circuit.Name;
				CircuitModel.Phase = Circuit.Phase;
				CircuitModel.Voltage = Circuit.Voltage;
				CircuitModel.BreakerAmps = Circuit.BreakerAmps;
				CircuitModel.CosPhi = Circuit.CosPhi;
				const FScenoCircuitLoad Load = ScenoPower::Evaluate(CircuitModel, *Loads);

				if (Load.Status == EScenoCircuitStatus::Overload)
				{
					FScenoValidationIssue Issue;
					Issue.RuleId = GetId();
					Issue.Severity = EScenoValidationSeverity::Error;
					Issue.SubjectId = Circuit.Id;
					Issue.SubjectLabel = Circuit.Name;
					Issue.Message = FString::Printf(
						TEXT("%.1f A sur %.0f A (%.0f %% de charge) : surcharge du circuit."),
						Load.Amps, Circuit.BreakerAmps, Load.LoadRatio * 100.0);
					OutIssues.Add(Issue);
				}
				else if (Load.Status == EScenoCircuitStatus::Warning)
				{
					FScenoValidationIssue Issue;
					Issue.RuleId = GetId();
					Issue.Severity = EScenoValidationSeverity::Warning;
					Issue.SubjectId = Circuit.Id;
					Issue.SubjectLabel = Circuit.Name;
					Issue.Message = FString::Printf(
						TEXT("%.1f A sur %.0f A (%.0f %% de charge) : au-dela de la marge de 80 %%."),
						Load.Amps, Circuit.BreakerAmps, Load.LoadRatio * 100.0);
					OutIssues.Add(Issue);
				}

				if (Load.UnratedFixtureIds.Num() > 0)
				{
					FScenoValidationIssue Issue;
					Issue.RuleId = GetId();
					Issue.Severity = EScenoValidationSeverity::Info;
					Issue.SubjectId = Circuit.Id;
					Issue.SubjectLabel = Circuit.Name;
					Issue.Message = FString::Printf(
						TEXT("%d fixture(s) sans puissance declaree : la charge affichee est un minorant."),
						Load.UnratedFixtureIds.Num());
					OutIssues.Add(Issue);
				}
			}
		}
	};

	class FScenoPowerMissingCircuitRule final : public IScenoValidationRule
	{
	public:
		virtual FString GetId() const override { return ScenoValidationRuleIds::PowerMissingCircuit; }
		virtual FString GetLabel() const override { return TEXT("Circuit introuvable"); }
		virtual FString GetDescription() const override
		{
			return TEXT("Une fixture reference un circuit qui n'existe plus dans le projet.");
		}
		virtual EScenoValidationSeverity GetDefaultSeverity() const override
		{
			return EScenoValidationSeverity::Warning;
		}

		virtual void Validate(const FScenoValidationScene& Scene,
			TArray<FScenoValidationIssue>& OutIssues) const override
		{
			TSet<FString> CircuitIds;
			for (const FScenoValidationCircuit& Circuit : Scene.Circuits)
			{
				CircuitIds.Add(Circuit.Id);
			}
			for (const FScenoValidationFixture& Fixture : Scene.Fixtures)
			{
				if (Fixture.CircuitId.IsEmpty() || CircuitIds.Contains(Fixture.CircuitId))
				{
					continue;
				}
				FScenoValidationIssue Issue;
				Issue.RuleId = GetId();
				Issue.Severity = GetDefaultSeverity();
				Issue.SubjectId = Fixture.Id;
				Issue.SubjectLabel = Fixture.Label;
				Issue.Message = FString::Printf(TEXT("Circuit %s absent du projet."),
					*Fixture.CircuitId);
				OutIssues.Add(Issue);
			}
		}
	};
}

const TCHAR* ScenoValidationSeverityToString(EScenoValidationSeverity Severity)
{
	switch (Severity)
	{
	case EScenoValidationSeverity::Info: return TEXT("info");
	case EScenoValidationSeverity::Warning: return TEXT("avertissement");
	case EScenoValidationSeverity::Error: return TEXT("erreur");
	}
	return TEXT("?");
}

TArray<TSharedRef<IScenoValidationRule>> FScenoValidationEngine::DefaultRules()
{
	TArray<TSharedRef<IScenoValidationRule>> Rules;
	Rules.Add(MakeShared<FScenoLayoutCollisionRule>());
	Rules.Add(MakeShared<FScenoDmxRangeRule>());
	Rules.Add(MakeShared<FScenoDmxOverlapRule>());
	Rules.Add(MakeShared<FScenoPowerBudgetRule>());
	Rules.Add(MakeShared<FScenoPowerMissingCircuitRule>());
	return Rules;
}

TArray<FScenoValidationRuleInfo> FScenoValidationEngine::DescribeRules(
	const TArray<TSharedRef<IScenoValidationRule>>& Rules)
{
	TArray<FScenoValidationRuleInfo> Infos;
	Infos.Reserve(Rules.Num());
	for (const TSharedRef<IScenoValidationRule>& Rule : Rules)
	{
		FScenoValidationRuleInfo Info;
		Info.Id = Rule->GetId();
		Info.Label = Rule->GetLabel();
		Info.Description = Rule->GetDescription();
		Info.Severity = Rule->GetDefaultSeverity();
		Infos.Add(Info);
	}
	return Infos;
}

TArray<FScenoValidationIssue> FScenoValidationEngine::Run(const FScenoValidationScene& Scene,
	const TArray<TSharedRef<IScenoValidationRule>>& Rules, const TSet<FString>& DisabledRuleIds)
{
	TArray<FScenoValidationIssue> Issues;
	for (const TSharedRef<IScenoValidationRule>& Rule : Rules)
	{
		if (DisabledRuleIds.Contains(Rule->GetId()))
		{
			continue;
		}
		const int32 First = Issues.Num();
		Rule->Validate(Scene, Issues);
		for (int32 Index = First; Index < Issues.Num(); ++Index)
		{
			if (Issues[Index].RuleId.IsEmpty())
			{
				Issues[Index].RuleId = Rule->GetId();
			}
			if (Issues[Index].RuleLabel.IsEmpty())
			{
				Issues[Index].RuleLabel = Rule->GetLabel();
			}
			if (Issues[Index].SubjectLabel.IsEmpty())
			{
				Issues[Index].SubjectLabel = Issues[Index].SubjectId;
			}
		}
	}

	Issues.Sort([](const FScenoValidationIssue& A, const FScenoValidationIssue& B)
	{
		const int32 SeverityA = static_cast<int32>(A.Severity);
		const int32 SeverityB = static_cast<int32>(B.Severity);
		if (SeverityA != SeverityB)
		{
			return SeverityA > SeverityB;
		}
		if (A.RuleLabel != B.RuleLabel)
		{
			return A.RuleLabel < B.RuleLabel;
		}
		if (A.SubjectLabel != B.SubjectLabel)
		{
			return A.SubjectLabel < B.SubjectLabel;
		}
		return A.Message < B.Message;
	});
	return Issues;
}

TArray<FScenoValidationIssue> FScenoValidationEngine::RunDefault(
	const FScenoValidationScene& Scene, const TSet<FString>& DisabledRuleIds)
{
	return Run(Scene, DefaultRules(), DisabledRuleIds);
}

bool ScenoValidation::LoadScene(FScenoDatabase& Database, const FString& ProjectId,
	FScenoValidationScene& OutScene, FString& OutError)
{
	OutScene = FScenoValidationScene();
	OutScene.ProjectId = ProjectId;
	OutError.Reset();

	FScenoFixtureRepo FixtureRepo(Database);
	TArray<FScenoFixture> Fixtures;
	FixtureRepo.ListByProject(ProjectId, Fixtures);

	TArray<FScenoFixtureTypeRow> Types;
	FixtureRepo.ListTypes(Types);
	TMap<FString, FScenoFixtureTypeRow> TypeById;
	for (const FScenoFixtureTypeRow& Type : Types)
	{
		TypeById.Add(Type.Id, Type);
	}

	for (const FScenoFixture& Fixture : Fixtures)
	{
		const FScenoFixtureTypeRow* Type = TypeById.Find(Fixture.TypeId);
		const FString TypeName = Type != nullptr && !Type->Name.IsEmpty()
			? Type->Name : Fixture.TypeId;

		FScenoValidationFixture Validated;
		Validated.Id = Fixture.Id;
		Validated.Label = FString::Printf(TEXT("%s U%d.%03d"), *TypeName,
			Fixture.Universe, Fixture.Address);
		Validated.TypeId = Fixture.TypeId;
		Validated.LayerId = Fixture.LayerId;
		Validated.Location = Fixture.Location;
		Validated.Rotation = Fixture.Rotation;
		Validated.Universe = Fixture.Universe;
		Validated.Address = Fixture.Address;
		Validated.CircuitId = Fixture.CircuitId;
		if (Type != nullptr)
		{
			Validated.WidthCm = Type->WidthCm;
			Validated.DepthCm = Type->DepthCm;
			Validated.Watts = Type->PowerWatts;
			Validated.Footprint = ScenoTypeModes::ResolveFootprint(Type->ModesJson,
				Fixture.DmxMode, Type->Footprint);
		}
		if (Validated.Footprint <= 0)
		{
			Validated.Footprint = 1;
		}
		OutScene.Fixtures.Add(Validated);
	}

	FScenoPowerRepo PowerRepo(Database);
	TArray<FScenoCircuit> Circuits;
	PowerRepo.ListByProject(ProjectId, Circuits);
	for (const FScenoCircuit& Circuit : Circuits)
	{
		FScenoValidationCircuit Validated;
		Validated.Id = Circuit.Id;
		Validated.Name = Circuit.Name;
		Validated.Phase = Circuit.Phase;
		Validated.Voltage = Circuit.Voltage;
		Validated.BreakerAmps = Circuit.BreakerAmps;
		Validated.CosPhi = Circuit.CosPhi;
		OutScene.Circuits.Add(Validated);
	}
	return true;
}
