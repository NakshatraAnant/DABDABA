// Settings: picture, controls, sound and access, voice, privacy, time limits, account and credits.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "CoreMinimal.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaSettingsApp.generated.h"

enum class EDabdabaSettingsPage : uint8
{
	Picture,
	Controls,
	Access,
	Voice,
	Privacy,
	Limits,
	Account,
	Credits
};

UCLASS()
class DABDABA_API UDabdabaSettingsApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	static const TCHAR* PageId(EDabdabaSettingsPage InPage);
	/** Puts a control's action in this slot and the slot's old action where that one was. */
	static void SwapControls(FDabdabaClientPrefs& Prefs, bool bVehicle, FName Place, FName NewAction);
	/** A parental PIN is 4 to 6 digits, as the backend requires. */
	static bool IsPin(const FString& Text);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Settings"); }

private:
	UWidget* BuildPicture(const FDabdabaUI& UI);
	UWidget* BuildControls(const FDabdabaUI& UI);
	UWidget* BuildAccess(const FDabdabaUI& UI);
	UWidget* BuildVoice(const FDabdabaUI& UI);
	UWidget* BuildPrivacy(const FDabdabaUI& UI);
	UWidget* BuildLimits(const FDabdabaUI& UI);
	UWidget* BuildAccount(const FDabdabaUI& UI);
	UWidget* BuildCredits(const FDabdabaUI& UI);
	UWidget* PrefToggle(const FDabdabaUI& UI, const TCHAR* Key, bool FDabdabaClientPrefs::* Field);
	void ChangePrefs(TFunctionRef<void(FDabdabaClientPrefs&)> Change);
	const FDabdabaClientPrefs& GetPrefs() const;

	UFUNCTION() void HandleChanged();
	UFUNCTION() void HandleRetired(const FDabdabaRpcResultBP& Result);

	EDabdabaSettingsPage Page = EDabdabaSettingsPage::Picture;
	int32 LimitMinutes = -1;
	FString Pin;
	FString RetireText;
	bool bVehicleControls = false;
	FName PickedSlot;
};

/** Drag each button to where the thumb wants it. The argument is "vehicle" or "foot". */
UCLASS()
class DABDABA_API UDabdabaLayoutScreen : public UDabdabaScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
	virtual EDabdabaUIColour GetBackground() const override { return EDabdabaUIColour::HudShade; }

private:
	bool IsVehicle() const { return Argument == TEXT("vehicle"); }
	int32 Held = INDEX_NONE;
	FVector2f LastAt = FVector2f::ZeroVector;
	FDabdabaClientPrefs Draft;
	bool bLoaded = false;
	UPROPERTY() TObjectPtr<class UDabdabaCanvas> Canvas;
};
