// See BharatUIManager.h.

#include "UI/BharatUIManager.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Core/BharatSettings.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "History/BharatHistorySubsystem.h"
#include "Misc/PackageName.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatServerTravelSubsystem.h"
#include "Phone/BharatPhoneComponent.h"
#include "UI/Apps/BharatHealthApps.h"
#include "UI/Apps/BharatHistoryApp.h"
#include "UI/Apps/BharatMapApp.h"
#include "UI/Apps/BharatMoneyApps.h"
#include "UI/Apps/BharatSettingsApp.h"
#include "UI/Apps/BharatSocialApps.h"
#include "UI/Apps/BharatStoreApp.h"
#include "UI/Apps/BharatWorkApps.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatFrontScreens.h"
#include "UI/BharatHud.h"
#include "UI/BharatPhoneHome.h"
#include "UI/BharatSafetyScreens.h"
#include "UI/BharatScreen.h"
#include "UI/BharatText.h"
#include "Vehicles/BharatVehicleInteractionComponent.h"

namespace
{
	constexpr int32 StageZ = 0;
	constexpr int32 PhoneZ = 20;
	constexpr int32 DialogZ = 40;
	constexpr double TravelTimeoutSeconds = 60.0;
}

void UBharatUIManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatUIManager::Tick), 0.1f);
	if (const UGameInstance* Game = GetLocalPlayer()->GetGameInstance())
	{
		if (UBharatAdsSubsystem* Ads = Game->GetSubsystem<UBharatAdsSubsystem>())
		{
			Ads->OnAdFinished.AddUniqueDynamic(this, &UBharatUIManager::HandleAdFinished);
		}
		if (UBharatServerTravelSubsystem* Travel = Game->GetSubsystem<UBharatServerTravelSubsystem>())
		{
			Travel->OnTravelFailed.AddUniqueDynamic(this, &UBharatUIManager::HandleTravelFailed);
		}
		if (UBharatEconomySubsystem* Economy = Game->GetSubsystem<UBharatEconomySubsystem>())
		{
			Economy->OnShopOpenRequested.AddUniqueDynamic(this, &UBharatUIManager::HandleShopOpen);
		}
	}
}

void UBharatUIManager::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	CloseAll();
	Super::Deinitialize();
}

UBharatUIManager* UBharatUIManager::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const ULocalPlayer* Player = World ? World->GetFirstLocalPlayerFromController() : nullptr;
	return Player ? Player->GetSubsystem<UBharatUIManager>() : nullptr;
}

EBharatUIStage UBharatUIManager::ChooseStage(bool bFrontEnd, bool bHasCharacter, uint8 LoginState, bool bCodeAccepted)
{
	if (!bFrontEnd)
	{
		return bHasCharacter ? EBharatUIStage::Game : EBharatUIStage::Loading;
	}
	switch (static_cast<EBharatLoginState>(LoginState))
	{
	case EBharatLoginState::NeedsAgeGate: return EBharatUIStage::AgeGate;
	case EBharatLoginState::NeedsConsent: return EBharatUIStage::Consent;
	case EBharatLoginState::Ready: return bCodeAccepted ? EBharatUIStage::Title : EBharatUIStage::RoleplayCode;
	default: return EBharatUIStage::Title;
	}
}

bool UBharatUIManager::IsFrontEnd() const
{
	const ULocalPlayer* Player = GetLocalPlayer();
	const UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World || World->GetNetMode() != NM_Standalone)
	{
		return false;
	}
	const FString FrontEnd = FPackageName::GetShortName(UBharatSettings::Get()->FrontEndMap.GetLongPackageName());
	return FPackageName::GetShortName(World->GetOutermost()->GetName()).EndsWith(FrontEnd);
}

void UBharatUIManager::SetTravelling(bool bInTravelling)
{
	bTravelling = bInTravelling;
	TravelStarted = FPlatformTime::Seconds();
}

bool UBharatUIManager::Tick(float)
{
	const ULocalPlayer* Player = GetLocalPlayer();
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	const UGameInstance* Game = Player ? Player->GetGameInstance() : nullptr;
	APlayerController* Controller = World ? Player->GetPlayerController(World) : nullptr;
	if (!World || !World->IsGameWorld() || !Game || !Controller)
	{
		return true;
	}
	if (LastWorld.Get() != World)
	{
		// Widgets do not outlive a map change, so every screen starts again.
		LastWorld = World;
		CloseAll();
		Stage = EBharatUIStage::None;
		bTravelling = false;
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Controller->SetInputMode(Mode);
		Controller->SetShowMouseCursor(true);
	}
	BindWorld();

	if (bTravelling && FPlatformTime::Seconds() - TravelStarted > TravelTimeoutSeconds)
	{
		HandleTravelFailed(BharatText::Get(TEXT("Title.TravelTimeout")));
	}

	const UBharatBackendSubsystem* Backend = Game->GetSubsystem<UBharatBackendSubsystem>();
	const UBharatClientSettings* Settings = Game->GetSubsystem<UBharatClientSettings>();
	const ABharatPlayerController* BharatController = Cast<ABharatPlayerController>(Controller);
	const bool bHasCharacter = BharatController && BharatController->GetBharatCharacter();
	EBharatUIStage Wanted = ChooseStage(IsFrontEnd(), bHasCharacter,
		static_cast<uint8>(Backend ? Backend->GetLoginState() : EBharatLoginState::SignedOut), Settings && Settings->GetPrefs().bRoleplayCodeAccepted);
	if (bTravelling)
	{
		Wanted = EBharatUIStage::Loading;
	}
	if (Wanted != Stage)
	{
		EnterStage(Wanted);
	}
	SyncPhoneInUse(Controller);
	return true;
}

void UBharatUIManager::SyncPhoneInUse(const APlayerController* Controller)
{
	UBharatVehicleInteractionComponent* Interaction = Controller->FindComponentByClass<UBharatVehicleInteractionComponent>();
	if (PhoneToldTo.Get() != Interaction)
	{
		// A new controller starts with the phone away.
		PhoneToldTo = Interaction;
		bPhoneTold = false;
	}
	const bool bInUse = Screens.ContainsByPredicate([](const TObjectPtr<UBharatScreen>& Each) { return Each && Each->IsPhoneScreen(); });
	if (Interaction && bInUse != bPhoneTold)
	{
		bPhoneTold = bInUse;
		Interaction->ServerSetPhoneInUse(bInUse);
	}
}

void UBharatUIManager::HandleAdFinished(FName RewardId, EBharatAdOutcome Outcome, const FString&)
{
	const ULocalPlayer* Player = GetLocalPlayer();
	const APlayerController* Controller = Player ? Player->GetPlayerController(Player->GetWorld()) : nullptr;
	UBharatVehicleInteractionComponent* Interaction = Controller ? Controller->FindComponentByClass<UBharatVehicleInteractionComponent>() : nullptr;
	if (Interaction && RewardId == TEXT("fuel_topup") && Outcome == EBharatAdOutcome::Rewarded)
	{
		// The city server asks Nakama itself whether a reward is waiting, so this call proves nothing on its own.
		Interaction->ServerCollectFuelReward();
	}
}

void UBharatUIManager::EnterStage(EBharatUIStage NewStage)
{
	UE_LOG(LogBharatUI, Log, TEXT("UI stage %d -> %d"), static_cast<int32>(Stage), static_cast<int32>(NewStage));
	CloseAll();
	Stage = NewStage;
	TSubclassOf<UBharatScreen> Class;
	switch (NewStage)
	{
	case EBharatUIStage::None: return;
	case EBharatUIStage::Title: Class = UBharatTitleScreen::StaticClass(); break;
	case EBharatUIStage::AgeGate: Class = UBharatAgeGateScreen::StaticClass(); break;
	case EBharatUIStage::Consent: Class = UBharatConsentScreen::StaticClass(); break;
	case EBharatUIStage::RoleplayCode: Class = UBharatRoleplayCodeScreen::StaticClass(); break;
	case EBharatUIStage::Loading: Class = UBharatLoadingScreen::StaticClass(); break;
	case EBharatUIStage::Game: Class = UBharatHud::StaticClass(); break;
	}
	OpenScreen(Class, FString(), StageZ);
}

void UBharatUIManager::BindWorld()
{
	const ULocalPlayer* Player = GetLocalPlayer();
	UWorld* World = Player->GetWorld();
	UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(Player->GetPlayerController(World));
	if (Phone && BoundPhone.Get() != Phone)
	{
		BoundPhone = Phone;
		Phone->OnAppRequested.AddUniqueDynamic(this, &UBharatUIManager::HandleAppRequested);
	}
	UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(World);
	if (History && BoundHistory.Get() != History)
	{
		BoundHistory = History;
		History->OnMissionOffered.AddUniqueDynamic(this, &UBharatUIManager::HandleMissionOffered);
		History->OnStartFailed.AddUniqueDynamic(this, &UBharatUIManager::HandleHistoryFailed);
	}
}

UBharatScreen* UBharatUIManager::FindScreen(TSubclassOf<UBharatScreen> ScreenClass) const
{
	for (const TObjectPtr<UBharatScreen>& Screen : Screens)
	{
		if (Screen && ScreenClass && Screen->IsA(ScreenClass))
		{
			return Screen;
		}
	}
	return nullptr;
}

UBharatScreen* UBharatUIManager::OpenScreen(TSubclassOf<UBharatScreen> ScreenClass, const FString& Argument, int32 ZOrder)
{
	if (UBharatScreen* Existing = FindScreen(ScreenClass))
	{
		Existing->SetArgument(Argument);
		Existing->OnShown();
		Existing->Redraw();
		return Existing;
	}
	const ULocalPlayer* Player = GetLocalPlayer();
	APlayerController* Controller = Player ? Player->GetPlayerController(Player->GetWorld()) : nullptr;
	if (!Controller || !ScreenClass)
	{
		return nullptr;
	}
	UBharatScreen* Screen = CreateWidget<UBharatScreen>(Controller, ScreenClass);
	if (Screen)
	{
		Screen->SetArgument(Argument);
		Screens.Add(Screen);
		Screen->AddToViewport(ZOrder);
		Screen->OnShown();
	}
	return Screen;
}

void UBharatUIManager::CloseScreen(UBharatScreen* Screen)
{
	if (Screen && Screens.Remove(Screen) > 0)
	{
		Screen->OnClosed();
		Screen->RemoveFromParent();
	}
}

void UBharatUIManager::CloseAll()
{
	const TArray<TObjectPtr<UBharatScreen>> Old = Screens;
	for (const TObjectPtr<UBharatScreen>& Screen : Old)
	{
		CloseScreen(Screen);
	}
}

bool UBharatUIManager::IsCovered() const
{
	return Screens.ContainsByPredicate([](const TObjectPtr<UBharatScreen>& Screen) { return Screen && Screen->IsModal(); });
}

TSubclassOf<UBharatScreen> UBharatUIManager::GetAppClass(FName App)
{
	static const TMap<FName, UClass*> Classes = {
		{ BharatPhoneApps::Map, UBharatMapApp::StaticClass() },
		{ BharatPhoneApps::Jobs, UBharatJobsApp::StaticClass() },
		{ BharatPhoneApps::Bank, UBharatBankApp::StaticClass() },
		{ BharatPhoneApps::Messages, UBharatMessagesApp::StaticClass() },
		{ BharatPhoneApps::Contacts, UBharatContactsApp::StaticClass() },
		{ BharatPhoneApps::Chirp, UBharatChirpApp::StaticClass() },
		{ BharatPhoneApps::Camera, UBharatCameraApp::StaticClass() },
		{ BharatPhoneApps::Store, UBharatStoreApp::StaticClass() },
		{ BharatPhoneApps::Faction, UBharatFactionApp::StaticClass() },
		{ BharatPhoneApps::Kaagaz, UBharatKaagazApp::StaticClass() },
		{ BharatPhoneApps::Health, UBharatHealthApp::StaticClass() },
		{ BharatPhoneApps::Settings, UBharatSettingsApp::StaticClass() },
		{ BharatPhoneApps::Taxi, UBharatTaxiApp::StaticClass() },
		{ BharatPhoneApps::Food, UBharatFoodApp::StaticClass() },
		{ BharatPhoneApps::History, UBharatHistoryApp::StaticClass() },
		{ BharatPhoneApps::Wardrobe, UBharatWardrobeApp::StaticClass() },
	};
	UClass* const* Found = Classes.Find(App);
	return Found ? *Found : nullptr;
}

void UBharatUIManager::OpenPhone()
{
	OpenScreen(UBharatPhoneHome::StaticClass(), FString(), PhoneZ);
}

void UBharatUIManager::OpenApp(FName App, const FString& ActionId)
{
	const TSubclassOf<UBharatScreen> Class = GetAppClass(BharatPhoneApps::Resolve(App));
	if (!Class)
	{
		OpenPhone();
		return;
	}
	CloseScreen(FindScreen(UBharatPhoneHome::StaticClass()));
	// One app at a time, as on a real phone.
	if (UBharatScreen* Other = FindScreen(UBharatAppScreen::StaticClass()); Other && !Other->IsA(Class))
	{
		CloseScreen(Other);
	}
	OpenScreen(Class, ActionId, PhoneZ);
}

void UBharatUIManager::OpenReport(const FString& UserId, const FString& PlayerName)
{
	OpenScreen(UBharatReportScreen::StaticClass(), UserId + TEXT("|") + PlayerName, DialogZ);
}

void UBharatUIManager::Notify(const FText& Title, const FText& Body, EBharatNotificationSeverity Severity, FName App, const FString& ActionId)
{
	if (UBharatPhoneComponent* Phone = BoundPhone.Get())
	{
		FBharatPhoneNotification Notification;
		Notification.App = App;
		Notification.Title = Title;
		Notification.Body = Body;
		Notification.Severity = Severity;
		Phone->AddLocalNotification(Notification, ActionId);
	}
}

void UBharatUIManager::HandleAppRequested(FName App, const FString& ActionId)
{
	OpenApp(App, ActionId);
}

void UBharatUIManager::HandleMissionOffered(FName MissionId, FName PlaceId)
{
	OpenScreen(UBharatHistoryOfferScreen::StaticClass(), MissionId.ToString(), DialogZ);
}

void UBharatUIManager::HandleHistoryFailed(const FText& Reason)
{
	SetTravelling(false);
	Notify(BharatText::Get(TEXT("History.StartFailed.Title")), FBharatHistoryStarts::Explain(Reason, FPlatformTime::Seconds()), EBharatNotificationSeverity::Warning, BharatPhoneApps::History, FString());
}

void UBharatUIManager::HandleTravelFailed(const FText& Reason)
{
	SetTravelling(false);
	if (UBharatTitleScreen* Title = Cast<UBharatTitleScreen>(FindScreen(UBharatTitleScreen::StaticClass())))
	{
		Title->ShowProblem(Reason);
		return;
	}
	if (IsFrontEnd())
	{
		// The loading screen gives way to the title on the next tick, which shows this reason.
		UBharatTitleScreen::SetPendingProblem(Reason);
		return;
	}
	Notify(BharatText::Get(TEXT("Title.TravelFailed")), Reason, EBharatNotificationSeverity::Warning, BharatPhoneApps::Settings, FString());
}

void UBharatUIManager::HandleShopOpen(FName ShopId)
{
	OpenScreen(UBharatShopScreen::StaticClass(), ShopId.ToString(), PhoneZ);
}

#if BHARAT_WITH_DEBUG_COMMANDS
namespace
{
	void OpenAppCommand(const TArray<FString>& Args, UWorld* World)
	{
		UBharatUIManager* Manager = UBharatUIManager::Get(World);
		if (!Manager || Args.Num() < 1)
		{
			UE_LOG(LogBharatUI, Display, TEXT("Bharat.UI.Open <app|phone|moderation|emotes> [argument]"));
			return;
		}
		const FString Argument = Args.Num() > 1 ? Args[1] : FString();
		if (Args[0] == TEXT("phone"))
		{
			Manager->OpenPhone();
		}
		else if (Args[0] == TEXT("moderation"))
		{
			Manager->OpenScreen(UBharatModerationScreen::StaticClass(), Argument);
		}
		else if (Args[0] == TEXT("emotes"))
		{
			Manager->OpenScreen(UBharatEmoteWheel::StaticClass(), Argument);
		}
		else
		{
			Manager->OpenApp(FName(*Args[0]), Argument);
		}
	}

	void SetLookCommand(const TArray<FString>& Args, UWorld* World)
	{
		UBharatClientSettings* Settings = UBharatClientSettings::Get(World);
		if (!Settings || Args.Num() < 3)
		{
			UE_LOG(LogBharatUI, Display, TEXT("Bharat.UI.Look <en|hi|hi-Latn> <text step 0-2> <colour-blind mode 0-3>"));
			return;
		}
		FBharatClientPrefs Prefs = Settings->GetPrefs();
		Prefs.Language = Args[0];
		Prefs.TextScaleStep = FCString::Atoi(*Args[1]);
		Prefs.ColourBlind = static_cast<EBharatColourBlindMode>(FMath::Clamp(FCString::Atoi(*Args[2]), 0, 3));
		Settings->SetPrefs(Prefs);
	}

	FAutoConsoleCommandWithWorldAndArgs OpenAppConsole(TEXT("Bharat.UI.Open"), TEXT("Opens a phone app or panel."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&OpenAppCommand));
	FAutoConsoleCommandWithWorldAndArgs SetLookConsole(TEXT("Bharat.UI.Look"), TEXT("Sets language, text size and colour-blind mode."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SetLookCommand));
}
#endif
