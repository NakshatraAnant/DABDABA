// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaProgressionComponent.h"

#include "Backend/DabdabaBackendJson.h"
#include "Character/DabdabaCharacterData.h"
#include "Dom/JsonObject.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Rules/ProgressionRules.h"

namespace ProgRules = dabdaba::rules;

UDabdabaProgressionComponent::UDabdabaProgressionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Skills.Init(0.f, ProgRules::SkillCount);
}

void UDabdabaProgressionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaProgressionComponent, Level);
	DOREPLIFETIME_CONDITION(UDabdabaProgressionComponent, TotalXp, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaProgressionComponent, Skills, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaProgressionComponent, CivicReputation, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaProgressionComponent, StreetReputation, COND_OwnerOnly);
}

void UDabdabaProgressionComponent::AddXp(int64 Amount, float BonusPercent)
{
	if (!HasAuthority() || Amount <= 0)
	{
		return;
	}
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const ProgRules::FXpCurve Curve = DabdabaCharacterData::BuildXpCurve(Content);
	const double Cap = DabdabaCharacterData::BuildSkillConfig(Content).PerkCapPercent;

	const int64 Before = TotalXp;
	TotalXp += Amount + static_cast<int64>(ProgRules::XpBonus(Amount, BonusPercent, Cap));
	const int32 OldLevel = Level;
	Level = ProgRules::LevelFromTotalXp(TotalXp, Curve).Level;
	UE_LOG(LogDabdabaCharacter, Verbose, TEXT("XP %lld -> %lld (level %d)."), Before, TotalXp, Level);
	PushToProfile();
	OnProgressionChanged.Broadcast();
	if (Level > OldLevel)
	{
		OnLevelUp.Broadcast(Level);
	}
}

void UDabdabaProgressionComponent::AddSkillXp(EDabdabaSkill Skill, float Xp)
{
	const int32 Index = static_cast<int32>(Skill);
	if (!HasAuthority() || !Skills.IsValidIndex(Index) || !FMath::IsFinite(Xp) || Xp <= 0.f)
	{
		return;
	}
	Skills[Index] = static_cast<float>(ProgRules::GainSkill(Skills[Index], Xp, DabdabaCharacterData::BuildSkillConfig(DabdabaCharacterData::GetContent(this))));
	OnProgressionChanged.Broadcast();
}

void UDabdabaProgressionComponent::AddReputation(EDabdabaReputationAxis Axis, int32 Delta)
{
	if (!HasAuthority() || Delta == 0)
	{
		return;
	}
	int32& Value = Axis == EDabdabaReputationAxis::Civic ? CivicReputation : StreetReputation;
	Value = ProgRules::ApplyReputation(Value, Delta, DabdabaCharacterData::BuildReputationConfig(DabdabaCharacterData::GetContent(this)));
	PushToProfile();
	OnProgressionChanged.Broadcast();
}

void UDabdabaProgressionComponent::PushToProfile() const
{
	ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
	if (!PlayerState)
	{
		return;
	}
	const FDabdabaPlayerProfile& Current = PlayerState->GetProfile();
	if (Current.Level != Level || Current.CivicReputation != CivicReputation || Current.StreetReputation != StreetReputation)
	{
		FDabdabaPlayerProfile Updated = Current;
		Updated.Level = Level;
		Updated.CivicReputation = CivicReputation;
		Updated.StreetReputation = StreetReputation;
		PlayerState->SetProfile(Updated);
	}
}

void UDabdabaProgressionComponent::GetLevelProgress(int64& OutXpIntoLevel, int64& OutXpToNext) const
{
	const ProgRules::FXpCurve Curve = DabdabaCharacterData::BuildXpCurve(DabdabaCharacterData::GetContent(this));
	const ProgRules::FLevelState LevelState = ProgRules::LevelFromTotalXp(TotalXp, Curve);
	OutXpIntoLevel = LevelState.XpIntoLevel;
	OutXpToNext = LevelState.Level >= Curve.MaxLevel ? 0 : ProgRules::XpToNext(LevelState.Level, Curve);
}

float UDabdabaProgressionComponent::GetSkill(EDabdabaSkill Skill) const
{
	const int32 Index = static_cast<int32>(Skill);
	return Skills.IsValidIndex(Index) ? Skills[Index] : 0.f;
}

float UDabdabaProgressionComponent::GetPerkPercent(EDabdabaSkill Skill) const
{
	return static_cast<float>(ProgRules::PerkPercent(GetSkill(Skill), DabdabaCharacterData::BuildSkillConfig(DabdabaCharacterData::GetContent(this))));
}

int32 UDabdabaProgressionComponent::GetReputation(EDabdabaReputationAxis Axis) const
{
	return Axis == EDabdabaReputationAxis::Civic ? CivicReputation : StreetReputation;
}

void UDabdabaProgressionComponent::Initialise(int64 InTotalXp, int32 InCivic, int32 InStreet)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const ProgRules::FReputationConfig Reputation = DabdabaCharacterData::BuildReputationConfig(Content);
	TotalXp = FMath::Max<int64>(0, InTotalXp);
	Level = ProgRules::LevelFromTotalXp(TotalXp, DabdabaCharacterData::BuildXpCurve(Content)).Level;
	CivicReputation = ProgRules::ApplyReputation(InCivic, 0, Reputation);
	StreetReputation = ProgRules::ApplyReputation(InStreet, 0, Reputation);
	PushToProfile();
	OnProgressionChanged.Broadcast();
}

TSharedRef<FJsonObject> UDabdabaProgressionComponent::SaveSkills() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	for (int32 Index = 0; Index < Skills.Num(); ++Index)
	{
		Out->SetNumberField(UTF8_TO_TCHAR(ProgRules::SkillName(static_cast<ProgRules::ESkill>(Index))), Skills[Index]);
	}
	return Out;
}

void UDabdabaProgressionComponent::LoadSkills(const FJsonObject& Saved)
{
	const float Max = static_cast<float>(DabdabaCharacterData::BuildSkillConfig(DabdabaCharacterData::GetContent(this)).SkillMax);
	for (int32 Index = 0; Index < Skills.Num(); ++Index)
	{
		const FString Name = UTF8_TO_TCHAR(ProgRules::SkillName(static_cast<ProgRules::ESkill>(Index)));
		Skills[Index] = FMath::Clamp(static_cast<float>(DabdabaBackendJson::GetNumber(Saved, Name)), 0.f, Max);
	}
	OnProgressionChanged.Broadcast();
}

void UDabdabaProgressionComponent::OnRep_Level(int32 OldLevel)
{
	OnProgressionChanged.Broadcast();
	if (Level > OldLevel && OldLevel > 0)
	{
		OnLevelUp.Broadcast(Level);
	}
}

void UDabdabaProgressionComponent::OnRep_Progression()
{
	OnProgressionChanged.Broadcast();
}
