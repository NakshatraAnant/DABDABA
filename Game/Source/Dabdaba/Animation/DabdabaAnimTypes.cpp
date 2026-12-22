// Copyright DABDABA. All rights reserved.

#include "Animation/DabdabaAnimTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"

DABDABA_REGISTER_CONTENT_TABLE("Animations", FDabdabaAnimRow, "Animations.json");
DABDABA_REGISTER_CONTENT_TABLE("AnimSettings", FDabdabaAnimSettingsRow, "AnimSettings.json");

namespace
{
	const UDabdabaContentSubsystem* Content(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	}
}

namespace DabdabaAnim
{
	dabdaba::rules::anim::FGaitSpeeds GaitSpeeds(const FDabdabaAnimSettingsRow& S)
	{
		dabdaba::rules::anim::FGaitSpeeds G;
		G.WalkFrom = S.WalkFrom;
		G.JogFrom = S.JogFrom;
		G.RunFrom = S.RunFrom;
		G.SprintFrom = S.SprintFrom;
		G.Hysteresis = S.GaitHysteresis;
		G.SprintStaminaMin = S.SprintStaminaMin;
		return G;
	}

	dabdaba::rules::anim::FLocomotionLimits LocomotionLimits(const FDabdabaAnimSettingsRow& S)
	{
		dabdaba::rules::anim::FLocomotionLimits L;
		L.MovingFrom = S.WalkFrom;
		L.PivotFromDeg = S.PivotFromDeg;
		L.PivotMinSpeed = S.PivotMinSpeed;
		L.TurnInPlaceFromDeg = S.TurnInPlaceFromDeg;
		L.HeavyLandSpeed = S.HeavyLandSpeed;
		return L;
	}

	dabdaba::rules::anim::FLookAtLimits LookAtLimits(const FDabdabaAnimSettingsRow& S)
	{
		dabdaba::rules::anim::FLookAtLimits L;
		L.SpineYawDeg = S.LookSpineYawDeg;
		L.NeckYawDeg = S.LookNeckYawDeg;
		L.HeadYawDeg = S.LookHeadYawDeg;
		L.HeadPitchUpDeg = S.LookPitchUpDeg;
		L.HeadPitchDownDeg = S.LookPitchDownDeg;
		L.FadeFromDeg = S.LookFadeFromDeg;
		L.FadeToDeg = S.LookFadeToDeg;
		return L;
	}

	dabdaba::rules::anim::FAnimDef ToDef(const FDabdabaAnimRow& Row)
	{
		dabdaba::rules::anim::FAnimDef Def;
		Def.Id = TCHAR_TO_UTF8(*Row.Id);
		Def.Set = TCHAR_TO_UTF8(*Row.Set);
		Def.Slot = TCHAR_TO_UTF8(*Row.Slot);
		Def.bLoop = Row.bLoop;
		Def.DurationSeconds = Row.DurationS;
		Def.bPlayerCanRequest = Row.bPlayerCanRequest;
		Def.bAllowedInVehicle = Row.bAllowedInVehicle;
		Def.Violence = TCHAR_TO_UTF8(*Row.Violence);
		return Def;
	}

	const FDabdabaAnimSettingsRow& Settings(const UObject* WorldContext)
	{
		static const FDabdabaAnimSettingsRow Defaults;
		const UDabdabaContentSubsystem* C = Content(WorldContext);
		const FDabdabaAnimSettingsRow* Row = C ? C->FindRow<FDabdabaAnimSettingsRow>(DabdabaAnimTables::Settings, TEXT("default")) : nullptr;
		return Row ? *Row : Defaults;
	}

	std::vector<dabdaba::rules::anim::FAnimDef> LoadDefs(const UObject* WorldContext)
	{
		std::vector<dabdaba::rules::anim::FAnimDef> Defs;
		if (const UDabdabaContentSubsystem* C = Content(WorldContext))
		{
			for (const FDabdabaAnimRow* Row : C->GetAllRows<FDabdabaAnimRow>(DabdabaAnimTables::Clips))
			{
				Defs.push_back(ToDef(*Row));
			}
		}
		return Defs;
	}

	const FDabdabaAnimRow* FindRow(const UObject* WorldContext, FName Id)
	{
		const UDabdabaContentSubsystem* C = Content(WorldContext);
		return C ? C->FindRow<FDabdabaAnimRow>(DabdabaAnimTables::Clips, Id) : nullptr;
	}

	FSoftObjectPath AssetPath(const FString& PackagePath)
	{
		if (PackagePath.IsEmpty())
		{
			return FSoftObjectPath();
		}
		const FString ObjectPath = PackagePath.Contains(TEXT(".")) ? PackagePath : FString::Printf(TEXT("%s.%s"), *PackagePath, *FPackageName::GetShortName(PackagePath));
		return FSoftObjectPath(ObjectPath);
	}
}
