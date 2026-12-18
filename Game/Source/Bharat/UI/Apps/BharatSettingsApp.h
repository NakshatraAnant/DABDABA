// Settings: picture, controls, sound and access, voice, privacy, time limits, account and credits.

#pragma once

#include "Backend/BharatBackendTypes.h"
#include "CoreMinimal.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatScreen.h"
#include "BharatSettingsApp.generated.h"

enum class EBharatSettingsPage : uint8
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
class BHARAT_API UBharatSettingsApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	static const TCHAR* PageId(EBharatSettingsPage InPage);
	/** Puts a control's action in this slot and the slot's old action where that one was. */
	static void SwapControls(FBharatClientPrefs& Prefs, bool bVehicle, FName Place, FName NewAction);
	/** A parental PIN is 4 to 6 digits, as the backend requires. */
	static bool IsPin(const FString& Text);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Settings"); }

private:
	UWidget* BuildPicture(const FBharatUI& UI);
	UWidget* BuildControls(const FBharatUI& UI);
	UWidget* BuildAccess(const FBharatUI& UI);
	UWidget* BuildVoice(const FBharatUI& UI);
	UWidget* BuildPrivacy(const FBharatUI& UI);
	UWidget* BuildLimits(const FBharatUI& UI);
	UWidget* BuildAccount(const FBharatUI& UI);
	UWidget* BuildCredits(const FBharatUI& UI);
	UWidget* PrefToggle(const FBharatUI& UI, const TCHAR* Key, bool FBharatClientPrefs::* Field);
	void ChangePrefs(TFunctionRef<void(FBharatClientPrefs&)> Change);
	const FBharatClientPrefs& GetPrefs() const;

	UFUNCTION() void HandleChanged();
	UFUNCTION() void HandleRetired(const FBharatRpcResultBP& Result);

	EBharatSettingsPage Page = EBharatSettingsPage::Picture;
	int32 LimitMinutes = -1;
	FString Pin;
	FString RetireText;
	bool bVehicleControls = false;
	FName PickedSlot;
};

/** Drag each button to where the thumb wants it. The argument is "vehicle" or "foot". */
UCLASS()
class BHARAT_API UBharatLayoutScreen : public UBharatScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::HudShade; }

private:
	bool IsVehicle() const { return Argument == TEXT("vehicle"); }
	int32 Held = INDEX_NONE;
	FVector2f LastAt = FVector2f::ZeroVector;
	FBharatClientPrefs Draft;
	bool bLoaded = false;
	UPROPERTY() TObjectPtr<class UBharatCanvas> Canvas;
};
