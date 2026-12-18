// Opens and closes screens, and moves a player from the title through age, consent and character to the game.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Platform/BharatAdsSubsystem.h"
#include "Phone/BharatPhoneTypes.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "Templates/SubclassOf.h"
#include "BharatUIManager.generated.h"

class UBharatHistorySubsystem;
class UBharatPhoneComponent;
class UBharatScreen;

/** Where the player is, as far as screens are concerned. */
UENUM(BlueprintType)
enum class EBharatUIStage : uint8
{
	None,
	Title,
	AgeGate,
	Consent,
	RoleplayCode,
	Loading,
	Game
};

UCLASS()
class BHARAT_API UBharatUIManager : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UBharatUIManager* Get(const UObject* WorldContext);

	/** Opens a screen, or brings back the one of the same class. Null while there is no player controller. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|UI", meta = (DeterminesOutputType = "ScreenClass"))
	UBharatScreen* OpenScreen(TSubclassOf<UBharatScreen> ScreenClass, const FString& Argument, int32 ZOrder = 20);

	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void CloseScreen(UBharatScreen* Screen);

	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void CloseAll();

	UFUNCTION(BlueprintPure, Category = "Bharat|UI")
	UBharatScreen* FindScreen(TSubclassOf<UBharatScreen> ScreenClass) const;

	/** True while a screen covers the game, so the HUD ignores the joystick. */
	UFUNCTION(BlueprintPure, Category = "Bharat|UI")
	bool IsCovered() const;

	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void OpenPhone();

	/** Opens an app by its BharatPhoneApps name. ActionId is what the notification was about. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void OpenApp(FName App, const FString& ActionId);

	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void OpenReport(const FString& UserId, const FString& PlayerName);

	/** A notification written by the client itself. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void Notify(const FText& Title, const FText& Body, EBharatNotificationSeverity Severity, FName App, const FString& ActionId);

	UFUNCTION(BlueprintPure, Category = "Bharat|UI")
	EBharatUIStage GetStage() const { return Stage; }

	/** Which screen class shows an app. Null for an unknown app. */
	static TSubclassOf<UBharatScreen> GetAppClass(FName App);

	/** The stage for the given facts, kept apart from the engine so it can be tested. */
	static EBharatUIStage ChooseStage(bool bFrontEnd, bool bHasCharacter, uint8 LoginState, bool bCodeAccepted);

	/** Called by the title screen while a city is joined. */
	void SetTravelling(bool bInTravelling);

private:
	bool Tick(float DeltaSeconds);
	void EnterStage(EBharatUIStage NewStage);
	void BindWorld();
	bool IsFrontEnd() const;

	UFUNCTION() void HandleAppRequested(FName App, const FString& ActionId);
	UFUNCTION() void HandleMissionOffered(FName MissionId, FName PlaceId);
	UFUNCTION() void HandleHistoryFailed(const FText& Reason);
	UFUNCTION() void HandleTravelFailed(const FText& Reason);
	UFUNCTION() void HandleShopOpen(FName ShopId);
	UFUNCTION() void HandleAdFinished(FName RewardId, EBharatAdOutcome Outcome, const FString& Detail);
	/** Tells the city server when the phone comes out or goes away. */
	void SyncPhoneInUse(const APlayerController* Controller);

	UPROPERTY() TArray<TObjectPtr<UBharatScreen>> Screens;
	TWeakObjectPtr<UBharatPhoneComponent> BoundPhone;
	TWeakObjectPtr<UBharatHistorySubsystem> BoundHistory;
	TWeakObjectPtr<UWorld> LastWorld;
	/** The component that was last told, with what it was told. */
	TWeakObjectPtr<UActorComponent> PhoneToldTo;
	bool bPhoneTold = false;
	EBharatUIStage Stage = EBharatUIStage::None;
	bool bTravelling = false;
	double TravelStarted = 0.0;
	FTSTicker::FDelegateHandle TickHandle;
};
