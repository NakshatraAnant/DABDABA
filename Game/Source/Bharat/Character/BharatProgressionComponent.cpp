// Copyright Bharat project. All rights reserved.

#include "Character/BharatProgressionComponent.h"

#include "Backend/BharatBackendJson.h"
#include "Character/BharatCharacterData.h"
#include "Dom/JsonObject.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Rules/ProgressionRules.h"

namespace ProgRules = bharat::rules;

UBharatProgressionComponent::UBharatProgressionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Skills.Init(0.f, ProgRules::SkillCount);
}

void UBharatProgressionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatProgressionComponent, Level);
	DOREPLIFETIME_CONDITION(UBharatProgressionComponent, TotalXp, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatProgressionComponent, Skills, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatProgressionComponent, CivicReputation, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatProgressionComponent, StreetReputation, COND_OwnerOnly);
}

void UBharatProgressionComponent::AddXp(int64 Amount, float BonusPercent)
{
	if (!HasAuthority() || Amount <= 0)
	{
		return;
	}
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const ProgRules::FXpCurve Curve = BharatCharacterData::BuildXpCurve(Content);
	const double Cap = BharatCharacterData::BuildSkillConfig(Content).PerkCapPercent;

	const int64 Before = TotalXp;
	TotalXp += Amount + static_cast<int64>(ProgRules::XpBonus(Amount, BonusPercent, Cap));
	const int32 OldLevel = Level;
	Level = ProgRules::LevelFromTotalXp(TotalXp, Curve).Level;
	UE_LOG(LogBharatCharacter, Verbose, TEXT("XP %lld -> %lld (level %d)."), Before, TotalXp, Level);
	PushToProfile();
	OnProgressionChanged.Broadcast();
	if (Level > OldLevel)
	{
		OnLevelUp.Broadcast(Level);
	}
}

void UBharatProgressionComponent::AddSkillXp(EBharatSkill Skill, float Xp)
{
	const int32 Index = static_cast<int32>(Skill);
	if (!HasAuthority() || !Skills.IsValidIndex(Index) || !FMath::IsFinite(Xp) || Xp <= 0.f)
	{
		return;
	}
	Skills[Index] = static_cast<float>(ProgRules::GainSkill(Skills[Index], Xp, BharatCharacterData::BuildSkillConfig(BharatCharacterData::GetContent(this))));
	OnProgressionChanged.Broadcast();
}

void UBharatProgressionComponent::AddReputation(EBharatReputationAxis Axis, int32 Delta)
{
	if (!HasAuthority() || Delta == 0)
	{
		return;
	}
	int32& Value = Axis == EBharatReputationAxis::Civic ? CivicReputation : StreetReputation;
	Value = ProgRules::ApplyReputation(Value, Delta, BharatCharacterData::BuildReputationConfig(BharatCharacterData::GetContent(this)));
	PushToProfile();
	OnProgressionChanged.Broadcast();
}

void UBharatProgressionComponent::PushToProfile() const
{
	ABharatPlayerState* PlayerState = Cast<ABharatPlayerState>(GetOwner());
	if (!PlayerState)
	{
		return;
	}
	const FBharatPlayerProfile& Current = PlayerState->GetProfile();
	if (Current.Level != Level || Current.CivicReputation != CivicReputation || Current.StreetReputation != StreetReputation)
	{
		FBharatPlayerProfile Updated = Current;
		Updated.Level = Level;
		Updated.CivicReputation = CivicReputation;
		Updated.StreetReputation = StreetReputation;
		PlayerState->SetProfile(Updated);
	}
}

void UBharatProgressionComponent::GetLevelProgress(int64& OutXpIntoLevel, int64& OutXpToNext) const
{
	const ProgRules::FXpCurve Curve = BharatCharacterData::BuildXpCurve(BharatCharacterData::GetContent(this));
	const ProgRules::FLevelState LevelState = ProgRules::LevelFromTotalXp(TotalXp, Curve);
	OutXpIntoLevel = LevelState.XpIntoLevel;
	OutXpToNext = LevelState.Level >= Curve.MaxLevel ? 0 : ProgRules::XpToNext(LevelState.Level, Curve);
}

float UBharatProgressionComponent::GetSkill(EBharatSkill Skill) const
{
	const int32 Index = static_cast<int32>(Skill);
	return Skills.IsValidIndex(Index) ? Skills[Index] : 0.f;
}

float UBharatProgressionComponent::GetPerkPercent(EBharatSkill Skill) const
{
	return static_cast<float>(ProgRules::PerkPercent(GetSkill(Skill), BharatCharacterData::BuildSkillConfig(BharatCharacterData::GetContent(this))));
}

int32 UBharatProgressionComponent::GetReputation(EBharatReputationAxis Axis) const
{
	return Axis == EBharatReputationAxis::Civic ? CivicReputation : StreetReputation;
}

void UBharatProgressionComponent::Initialise(int64 InTotalXp, int32 InCivic, int32 InStreet)
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const ProgRules::FReputationConfig Reputation = BharatCharacterData::BuildReputationConfig(Content);
	TotalXp = FMath::Max<int64>(0, InTotalXp);
	Level = ProgRules::LevelFromTotalXp(TotalXp, BharatCharacterData::BuildXpCurve(Content)).Level;
	CivicReputation = ProgRules::ApplyReputation(InCivic, 0, Reputation);
	StreetReputation = ProgRules::ApplyReputation(InStreet, 0, Reputation);
	PushToProfile();
	OnProgressionChanged.Broadcast();
}

TSharedRef<FJsonObject> UBharatProgressionComponent::SaveSkills() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	for (int32 Index = 0; Index < Skills.Num(); ++Index)
	{
		Out->SetNumberField(UTF8_TO_TCHAR(ProgRules::SkillName(static_cast<ProgRules::ESkill>(Index))), Skills[Index]);
	}
	return Out;
}

void UBharatProgressionComponent::LoadSkills(const FJsonObject& Saved)
{
	const float Max = static_cast<float>(BharatCharacterData::BuildSkillConfig(BharatCharacterData::GetContent(this)).SkillMax);
	for (int32 Index = 0; Index < Skills.Num(); ++Index)
	{
		const FString Name = UTF8_TO_TCHAR(ProgRules::SkillName(static_cast<ProgRules::ESkill>(Index)));
		Skills[Index] = FMath::Clamp(static_cast<float>(BharatBackendJson::GetNumber(Saved, Name)), 0.f, Max);
	}
	OnProgressionChanged.Broadcast();
}

void UBharatProgressionComponent::OnRep_Level(int32 OldLevel)
{
	OnProgressionChanged.Broadcast();
	if (Level > OldLevel && OldLevel > 0)
	{
		OnLevelUp.Broadcast(Level);
	}
}

void UBharatProgressionComponent::OnRep_Progression()
{
	OnProgressionChanged.Broadcast();
}
