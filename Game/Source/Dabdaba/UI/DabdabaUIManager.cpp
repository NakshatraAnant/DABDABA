// See DabdabaUIManager.h.

#include "UI/DabdabaUIManager.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Core/DabdabaSettings.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "History/DabdabaHistorySubsystem.h"
#include "Misc/PackageName.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaServerTravelSubsystem.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "UI/Apps/DabdabaBahiApp.h"
#include "UI/Apps/DabdabaHealthApps.h"
#include "UI/Apps/DabdabaHistoryApp.h"
#include "UI/Apps/DabdabaMapApp.h"
#include "UI/Apps/DabdabaMoneyApps.h"
#include "UI/Apps/DabdabaSettingsApp.h"
#include "UI/Apps/DabdabaSocialApps.h"
#include "UI/Apps/DabdabaStoreApp.h"
#include "UI/Apps/DabdabaWorkApps.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaFrontScreens.h"
#include "UI/DabdabaHud.h"
#include "UI/DabdabaPhoneHome.h"
#include "UI/DabdabaSafetyScreens.h"
#include "UI/DabdabaScreen.h"
#include "UI/DabdabaText.h"
#include "Vehicles/DabdabaVehicleInteractionComponent.h"

namespace
{
	constexpr int32 StageZ = 0;
	constexpr int32 PhoneZ = 20;
	constexpr int32 DialogZ = 40;
	constexpr double TravelTimeoutSeconds = 60.0;
}

void UDabdabaUIManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDabdabaUIManager::Tick), 0.1f);
	if (const UGameInstance* Game = GetLocalPlayer()->GetGameInstance())
	{
		if (UDabdabaAdsSubsystem* Ads = Game->GetSubsystem<UDabdabaAdsSubsystem>())
		{
			Ads->OnAdFinished.AddUniqueDynamic(this, &UDabdabaUIManager::HandleAdFinished);
		}
		if (UDabdabaServerTravelSubsystem* Travel = Game->GetSubsystem<UDabdabaServerTravelSubsystem>())
		{
			Travel->OnTravelFailed.AddUniqueDynamic(this, &UDabdabaUIManager::HandleTravelFailed);
		}
		if (UDabdabaEconomySubsystem* Economy = Game->GetSubsystem<UDabdabaEconomySubsystem>())
		{
			Economy->OnShopOpenRequested.AddUniqueDynamic(this, &UDabdabaUIManager::HandleShopOpen);
		}
	}
}

void UDabdabaUIManager::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	CloseAll();
	Super::Deinitialize();
}

UDabdabaUIManager* UDabdabaUIManager::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const ULocalPlayer* Player = World ? World->GetFirstLocalPlayerFromController() : nullptr;
	return Player ? Player->GetSubsystem<UDabdabaUIManager>() : nullptr;
}

EDabdabaUIStage UDabdabaUIManager::ChooseStage(bool bFrontEnd, bool bHasCharacter, uint8 LoginState, bool bCodeAccepted)
{
	if (!bFrontEnd)
	{
		return bHasCharacter ? EDabdabaUIStage::Game : EDabdabaUIStage::Loading;
	}
	switch (static_cast<EDabdabaLoginState>(LoginState))
	{
	case EDabdabaLoginState::NeedsAgeGate: return EDabdabaUIStage::AgeGate;
	case EDabdabaLoginState::NeedsConsent: return EDabdabaUIStage::Consent;
	case EDabdabaLoginState::Ready: return bCodeAccepted ? EDabdabaUIStage::Title : EDabdabaUIStage::RoleplayCode;
	default: return EDabdabaUIStage::Title;
	}
}

bool UDabdabaUIManager::IsFrontEnd() const
{
	const ULocalPlayer* Player = GetLocalPlayer();
	const UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World || World->GetNetMode() != NM_Standalone)
	{
		return false;
	}
	const FString FrontEnd = FPackageName::GetShortName(UDabdabaSettings::Get()->FrontEndMap.GetLongPackageName());
	return FPackageName::GetShortName(World->GetOutermost()->GetName()).EndsWith(FrontEnd);
}

void UDabdabaUIManager::SetTravelling(bool bInTravelling)
{
	bTravelling = bInTravelling;
	TravelStarted = FPlatformTime::Seconds();
}

bool UDabdabaUIManager::Tick(float)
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
		Stage = EDabdabaUIStage::None;
		bTravelling = false;
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Controller->SetInputMode(Mode);
		Controller->SetShowMouseCursor(true);
	}
	BindWorld();

	if (bTravelling && FPlatformTime::Seconds() - TravelStarted > TravelTimeoutSeconds)
	{
		HandleTravelFailed(DabdabaText::Get(TEXT("Title.TravelTimeout")));
	}

	const UDabdabaBackendSubsystem* Backend = Game->GetSubsystem<UDabdabaBackendSubsystem>();
	const UDabdabaClientSettings* Settings = Game->GetSubsystem<UDabdabaClientSettings>();
	const ADabdabaPlayerController* DabdabaController = Cast<ADabdabaPlayerController>(Controller);
	const bool bHasCharacter = DabdabaController && DabdabaController->GetDabdabaCharacter();
	EDabdabaUIStage Wanted = ChooseStage(IsFrontEnd(), bHasCharacter,
		static_cast<uint8>(Backend ? Backend->GetLoginState() : EDabdabaLoginState::SignedOut), Settings && Settings->GetPrefs().bRoleplayCodeAccepted);
	if (bTravelling)
	{
		Wanted = EDabdabaUIStage::Loading;
	}
	if (Wanted != Stage)
	{
		EnterStage(Wanted);
	}
	SyncPhoneInUse(Controller);
	return true;
}

void UDabdabaUIManager::SyncPhoneInUse(const APlayerController* Controller)
{
	UDabdabaVehicleInteractionComponent* Interaction = Controller->FindComponentByClass<UDabdabaVehicleInteractionComponent>();
	if (PhoneToldTo.Get() != Interaction)
	{
		// A new controller starts with the phone away.
		PhoneToldTo = Interaction;
		bPhoneTold = false;
	}
	const bool bInUse = Screens.ContainsByPredicate([](const TObjectPtr<UDabdabaScreen>& Each) { return Each && Each->IsPhoneScreen(); });
	if (Interaction && bInUse != bPhoneTold)
	{
		bPhoneTold = bInUse;
		Interaction->ServerSetPhoneInUse(bInUse);
	}
}

void UDabdabaUIManager::HandleAdFinished(FName RewardId, EDabdabaAdOutcome Outcome, const FString&)
{
	const ULocalPlayer* Player = GetLocalPlayer();
	const APlayerController* Controller = Player ? Player->GetPlayerController(Player->GetWorld()) : nullptr;
	UDabdabaVehicleInteractionComponent* Interaction = Controller ? Controller->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr;
	if (Interaction && RewardId == TEXT("fuel_topup") && Outcome == EDabdabaAdOutcome::Rewarded)
	{
		// The city server asks Nakama itself whether a reward is waiting, so this call proves nothing on its own.
		Interaction->ServerCollectFuelReward();
	}
}

void UDabdabaUIManager::EnterStage(EDabdabaUIStage NewStage)
{
	UE_LOG(LogDabdabaUI, Log, TEXT("UI stage %d -> %d"), static_cast<int32>(Stage), static_cast<int32>(NewStage));
	CloseAll();
	Stage = NewStage;
	TSubclassOf<UDabdabaScreen> Class;
	switch (NewStage)
	{
	case EDabdabaUIStage::None: return;
	case EDabdabaUIStage::Title: Class = UDabdabaTitleScreen::StaticClass(); break;
	case EDabdabaUIStage::AgeGate: Class = UDabdabaAgeGateScreen::StaticClass(); break;
	case EDabdabaUIStage::Consent: Class = UDabdabaConsentScreen::StaticClass(); break;
	case EDabdabaUIStage::RoleplayCode: Class = UDabdabaRoleplayCodeScreen::StaticClass(); break;
	case EDabdabaUIStage::Loading: Class = UDabdabaLoadingScreen::StaticClass(); break;
	case EDabdabaUIStage::Game: Class = UDabdabaHud::StaticClass(); break;
	}
	OpenScreen(Class, FString(), StageZ);
}

void UDabdabaUIManager::BindWorld()
{
	const ULocalPlayer* Player = GetLocalPlayer();
	UWorld* World = Player->GetWorld();
	UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(Player->GetPlayerController(World));
	if (Phone && BoundPhone.Get() != Phone)
	{
		BoundPhone = Phone;
		Phone->OnAppRequested.AddUniqueDynamic(this, &UDabdabaUIManager::HandleAppRequested);
	}
	UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(World);
	if (History && BoundHistory.Get() != History)
	{
		BoundHistory = History;
		History->OnMissionOffered.AddUniqueDynamic(this, &UDabdabaUIManager::HandleMissionOffered);
		History->OnStartFailed.AddUniqueDynamic(this, &UDabdabaUIManager::HandleHistoryFailed);
	}
}

UDabdabaScreen* UDabdabaUIManager::FindScreen(TSubclassOf<UDabdabaScreen> ScreenClass) const
{
	for (const TObjectPtr<UDabdabaScreen>& Screen : Screens)
	{
		if (Screen && ScreenClass && Screen->IsA(ScreenClass))
		{
			return Screen;
		}
	}
	return nullptr;
}

UDabdabaScreen* UDabdabaUIManager::OpenScreen(TSubclassOf<UDabdabaScreen> ScreenClass, const FString& Argument, int32 ZOrder)
{
	if (UDabdabaScreen* Existing = FindScreen(ScreenClass))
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
	UDabdabaScreen* Screen = CreateWidget<UDabdabaScreen>(Controller, ScreenClass);
	if (Screen)
	{
		Screen->SetArgument(Argument);
		Screens.Add(Screen);
		Screen->AddToViewport(ZOrder);
		Screen->OnShown();
	}
	return Screen;
}

void UDabdabaUIManager::CloseScreen(UDabdabaScreen* Screen)
{
	if (Screen && Screens.Remove(Screen) > 0)
	{
		Screen->OnClosed();
		Screen->RemoveFromParent();
	}
}

void UDabdabaUIManager::CloseAll()
{
	const TArray<TObjectPtr<UDabdabaScreen>> Old = Screens;
	for (const TObjectPtr<UDabdabaScreen>& Screen : Old)
	{
		CloseScreen(Screen);
	}
}

bool UDabdabaUIManager::IsCovered() const
{
	return Screens.ContainsByPredicate([](const TObjectPtr<UDabdabaScreen>& Screen) { return Screen && Screen->IsModal(); });
}

TSubclassOf<UDabdabaScreen> UDabdabaUIManager::GetAppClass(FName App)
{
	static const TMap<FName, UClass*> Classes = {
		{ DabdabaPhoneApps::Map, UDabdabaMapApp::StaticClass() },
		{ DabdabaPhoneApps::Jobs, UDabdabaJobsApp::StaticClass() },
		{ DabdabaPhoneApps::Bank, UDabdabaBankApp::StaticClass() },
		{ DabdabaPhoneApps::Messages, UDabdabaMessagesApp::StaticClass() },
		{ DabdabaPhoneApps::Contacts, UDabdabaContactsApp::StaticClass() },
		{ DabdabaPhoneApps::Chirp, UDabdabaChirpApp::StaticClass() },
		{ DabdabaPhoneApps::Camera, UDabdabaCameraApp::StaticClass() },
		{ DabdabaPhoneApps::Store, UDabdabaStoreApp::StaticClass() },
		{ DabdabaPhoneApps::Faction, UDabdabaFactionApp::StaticClass() },
		{ DabdabaPhoneApps::Kaagaz, UDabdabaKaagazApp::StaticClass() },
		{ DabdabaPhoneApps::Health, UDabdabaHealthApp::StaticClass() },
		{ DabdabaPhoneApps::Settings, UDabdabaSettingsApp::StaticClass() },
		{ DabdabaPhoneApps::Taxi, UDabdabaTaxiApp::StaticClass() },
		{ DabdabaPhoneApps::Food, UDabdabaFoodApp::StaticClass() },
		{ DabdabaPhoneApps::History, UDabdabaHistoryApp::StaticClass() },
		{ DabdabaPhoneApps::Wardrobe, UDabdabaWardrobeApp::StaticClass() },
		{ DabdabaPhoneApps::Bahi, UDabdabaBahiApp::StaticClass() },
	};
	UClass* const* Found = Classes.Find(App);
	return Found ? *Found : nullptr;
}

void UDabdabaUIManager::OpenPhone()
{
	OpenScreen(UDabdabaPhoneHome::StaticClass(), FString(), PhoneZ);
}

void UDabdabaUIManager::OpenApp(FName App, const FString& ActionId)
{
	const TSubclassOf<UDabdabaScreen> Class = GetAppClass(DabdabaPhoneApps::Resolve(App));
	if (!Class)
	{
		OpenPhone();
		return;
	}
	CloseScreen(FindScreen(UDabdabaPhoneHome::StaticClass()));
	// One app at a time, as on a real phone.
	if (UDabdabaScreen* Other = FindScreen(UDabdabaAppScreen::StaticClass()); Other && !Other->IsA(Class))
	{
		CloseScreen(Other);
	}
	OpenScreen(Class, ActionId, PhoneZ);
}

void UDabdabaUIManager::OpenReport(const FString& UserId, const FString& PlayerName)
{
	OpenScreen(UDabdabaReportScreen::StaticClass(), UserId + TEXT("|") + PlayerName, DialogZ);
}

void UDabdabaUIManager::Notify(const FText& Title, const FText& Body, EDabdabaNotificationSeverity Severity, FName App, const FString& ActionId)
{
	if (UDabdabaPhoneComponent* Phone = BoundPhone.Get())
	{
		FDabdabaPhoneNotification Notification;
		Notification.App = App;
		Notification.Title = Title;
		Notification.Body = Body;
		Notification.Severity = Severity;
		Phone->AddLocalNotification(Notification, ActionId);
	}
}

void UDabdabaUIManager::HandleAppRequested(FName App, const FString& ActionId)
{
	OpenApp(App, ActionId);
}

void UDabdabaUIManager::HandleMissionOffered(FName MissionId, FName PlaceId)
{
	OpenScreen(UDabdabaHistoryOfferScreen::StaticClass(), MissionId.ToString(), DialogZ);
}

void UDabdabaUIManager::HandleHistoryFailed(const FText& Reason)
{
	SetTravelling(false);
	Notify(DabdabaText::Get(TEXT("History.StartFailed.Title")), FDabdabaHistoryStarts::Explain(Reason, FPlatformTime::Seconds()), EDabdabaNotificationSeverity::Warning, DabdabaPhoneApps::History, FString());
}

void UDabdabaUIManager::HandleTravelFailed(const FText& Reason)
{
	SetTravelling(false);
	if (UDabdabaTitleScreen* Title = Cast<UDabdabaTitleScreen>(FindScreen(UDabdabaTitleScreen::StaticClass())))
	{
		Title->ShowProblem(Reason);
		return;
	}
	if (IsFrontEnd())
	{
		// The loading screen gives way to the title on the next tick, which shows this reason.
		UDabdabaTitleScreen::SetPendingProblem(Reason);
		return;
	}
	Notify(DabdabaText::Get(TEXT("Title.TravelFailed")), Reason, EDabdabaNotificationSeverity::Warning, DabdabaPhoneApps::Settings, FString());
}

void UDabdabaUIManager::HandleShopOpen(FName ShopId)
{
	OpenScreen(UDabdabaShopScreen::StaticClass(), ShopId.ToString(), PhoneZ);
}

#if DABDABA_WITH_DEBUG_COMMANDS
namespace
{
	void OpenAppCommand(const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaUIManager* Manager = UDabdabaUIManager::Get(World);
		if (!Manager || Args.Num() < 1)
		{
			UE_LOG(LogDabdabaUI, Display, TEXT("Dabdaba.UI.Open <app|phone|moderation|emotes> [argument]"));
			return;
		}
		const FString Argument = Args.Num() > 1 ? Args[1] : FString();
		if (Args[0] == TEXT("phone"))
		{
			Manager->OpenPhone();
		}
		else if (Args[0] == TEXT("moderation"))
		{
			Manager->OpenScreen(UDabdabaModerationScreen::StaticClass(), Argument);
		}
		else if (Args[0] == TEXT("emotes"))
		{
			Manager->OpenScreen(UDabdabaEmoteWheel::StaticClass(), Argument);
		}
		else
		{
			Manager->OpenApp(FName(*Args[0]), Argument);
		}
	}

	void SetLookCommand(const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaClientSettings* Settings = UDabdabaClientSettings::Get(World);
		if (!Settings || Args.Num() < 3)
		{
			UE_LOG(LogDabdabaUI, Display, TEXT("Dabdaba.UI.Look <en|hi|hi-Latn> <text step 0-2> <colour-blind mode 0-3>"));
			return;
		}
		FDabdabaClientPrefs Prefs = Settings->GetPrefs();
		Prefs.Language = Args[0];
		Prefs.TextScaleStep = FCString::Atoi(*Args[1]);
		Prefs.ColourBlind = static_cast<EDabdabaColourBlindMode>(FMath::Clamp(FCString::Atoi(*Args[2]), 0, 3));
		Settings->SetPrefs(Prefs);
	}

	FAutoConsoleCommandWithWorldAndArgs OpenAppConsole(TEXT("Dabdaba.UI.Open"), TEXT("Opens a phone app or panel."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&OpenAppCommand));
	FAutoConsoleCommandWithWorldAndArgs SetLookConsole(TEXT("Dabdaba.UI.Look"), TEXT("Sets language, text size and colour-blind mode."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SetLookCommand));
}
#endif
