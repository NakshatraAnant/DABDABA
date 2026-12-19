// The HUD's touch input, the context button, and the events other systems send to the screen.

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Combat/DabdabaCombatPreferences.h"
#include "Core/DabdabaCollision.h"
#include "Economy/DabdabaInteractable.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "History/DabdabaHistoryGameState.h"
#include "History/DabdabaHistoryPlayerComponent.h"
#include "Jobs/DabdabaVendorCart.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaCrimeComponent.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Rules/DialogueRules.h"
#include "Story/DabdabaStoryComponent.h"
#include "UI/Apps/DabdabaBahiApp.h"
#include "UI/DabdabaActionScreens.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaHistoryMissionScreen.h"
#include "UI/DabdabaHud.h"
#include "UI/DabdabaSafetyScreens.h"
#include "UI/DabdabaUIManager.h"
#include "UI/DabdabaVehicleScreens.h"
#include "Vehicles/DabdabaRtoTest.h"
#include "Vehicles/DabdabaVehicleInteractionComponent.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "Vehicles/DabdabaVehicleServicePoints.h"

namespace
{
	constexpr float ContextReachCm = 260.f;
	constexpr float LookDegreesPerUnit = 0.12f;
	constexpr float OneThumbThrottle = 0.65f;
	constexpr double SoundCueReachCm = 6000.0;
	constexpr int32 HistoryScreenZ = 5;
}

FVector2D FDabdabaStick::Read(const FVector2f& Start, const FVector2f& Now)
{
	FVector2D Axis(FVector2D(Now - Start) / Radius);
	Axis.Y = -Axis.Y;
	const double Length = Axis.Size();
	if (Length < DeadZone)
	{
		return FVector2D::ZeroVector;
	}
	// The dead zone is taken off the length, so movement starts from zero and not with a jump.
	const double Scaled = FMath::Min(1.0, (Length - DeadZone) / (1.0 - DeadZone));
	return Axis / Length * Scaled;
}

void UDabdabaHud::BuildThumbAreas(const FDabdabaUI& UI, UCanvasPanel* Panel)
{
	Stick = UI.Canvas(FVector2D(100.0, 100.0), [this](FDabdabaPainter& P)
	{
		const bool bSteering = GetDrivenVehicle() != nullptr;
		const FVector2f Rest(GetPrefs().bLeftHanded ? P.Size().X - 88.f : 88.f, P.Size().Y - 84.f);
		const FVector2f Base = bStickHeld ? StickStart : Rest;
		const FVector2f Offset = bStickHeld ? (StickNow - StickStart).GetClampedToMaxSize(FDabdabaStick::Radius - 24.f) : FVector2f::ZeroVector;
		const FLinearColor Paper = UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper);
		const float Strength = bStickHeld ? 1.f : 0.6f;
		P.Ring(Base, FDabdabaStick::Radius, Paper.CopyWithNewOpacity(0.45f * Strength), 1.5f);
		if (bSteering)
		{
			P.Line({ Base - FVector2f(FDabdabaStick::Radius - 8.f, 0.f), Base + FVector2f(FDabdabaStick::Radius - 8.f, 0.f) }, Paper.CopyWithNewOpacity(0.25f), 1.5f);
		}
		P.NextLayer();
		P.Circle(Base + Offset, 24.f, Paper.CopyWithNewOpacity(0.55f * Strength));
	});
	Stick->SetVisibility(ESlateVisibility::Visible);
	Stick->OnPointer = [this](EDabdabaPointerPhase Phase, const FVector2f& Local, const FVector2f&)
	{
		bStickHeld = Phase != EDabdabaPointerPhase::Up;
		if (Phase == EDabdabaPointerPhase::Down)
		{
			StickStart = Local;
		}
		StickNow = Local;
		if (Stick)
		{
			Stick->Repaint();
		}
		return true;
	};
	UDabdabaCanvas* Look = UI.Canvas(FVector2D(100.0, 100.0), nullptr);
	Look->SetVisibility(ESlateVisibility::Visible);
	Look->OnPointer = [this](EDabdabaPointerPhase Phase, const FVector2f& Local, const FVector2f&)
	{
		APlayerController* Controller = GetOwningPlayer();
		if (Phase == EDabdabaPointerPhase::Move && Controller)
		{
			const UDabdabaCombatPreferences* Combat = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<UDabdabaCombatPreferences>() : nullptr;
			const FVector2f Delta = (Local - LookLast) * LookDegreesPerUnit * (Combat ? Combat->GetPrefs().LookSensitivity : 1.f);
			Controller->AddYawInput(Delta.X);
			Controller->AddPitchInput(Delta.Y);
		}
		LookLast = Local;
		return true;
	};
	auto Half = [this, Panel](UWidget* Child, bool bLeft)
	{
		UCanvasPanelSlot* Area = FDabdabaUI::PlaceFull(Panel, Child, 0);
		// The stick keeps the smaller part of the screen on whichever side it is.
		const float Split = GetPrefs().bLeftHanded ? 0.58f : 0.42f;
		Area->SetAnchors(bLeft ? FAnchors(0.f, 0.f, Split, 1.f) : FAnchors(Split, 0.f, 1.f, 1.f));
		Area->SetOffsets(FMargin(0.f));
	};
	const bool bStickLeft = !GetPrefs().bLeftHanded;
	Half(Stick, bStickLeft);
	Half(Look, !bStickLeft);
	bStickHeld = false;
}

AActor* UDabdabaHud::FindInteractable(FText& OutLabel) const
{
	ADabdabaCharacter* Character = GetDabdabaCharacter();
	APlayerController* Controller = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!Character || !Controller || !World)
	{
		return nullptr;
	}
	if (const ADabdabaVehiclePawn* Vehicle = GetVehicle())
	{
		// From the driver's seat only a pump, a garage or the start of a driving test can be used, and only when stopped.
		if (Vehicle != GetDrivenVehicle() || Vehicle->GetSpeedKmh() > 3.f)
		{
			return nullptr;
		}
		for (TActorIterator<ADabdabaVehiclePointBase> It(World); It; ++It)
		{
			if (!It->IsA<ADabdabaRtoDesk>() && It->CanInteract(Character))
			{
				OutLabel = It->GetInteractionLabel(Character);
				return *It;
			}
		}
		for (TActorIterator<ADabdabaRtoCourse> It(World); It; ++It)
		{
			if (FVector::Dist2D(It->GetActorLocation(), Vehicle->GetActorLocation()) <= It->RadiusCm)
			{
				OutLabel = DabdabaText::Get(TEXT("Hud.StartCourse"));
				return *It;
			}
		}
		return nullptr;
	}
	// Whatever is closest to where the player looks, within arm's reach.
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaContext), false, Character);
	World->OverlapMultiByChannel(Hits, Character->GetActorLocation(), FQuat::Identity, DabdabaCollision::Interaction, FCollisionShape::MakeSphere(ContextReachCm), Params);
	const FVector Look = Controller->GetControlRotation().Vector();
	AActor* Best = nullptr;
	double BestScore = -UE_MAX_FLT;
	for (const FOverlapResult& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		IDabdabaInteractable* Target = Cast<IDabdabaInteractable>(Actor);
		if (!Target || !Target->CanInteract(Character))
		{
			continue;
		}
		const FVector Way = Actor->GetActorLocation() - Character->GetActorLocation();
		const double Score = FVector::DotProduct(Way.GetSafeNormal2D(), Look.GetSafeNormal2D()) - Way.Size2D() / (2.0 * ContextReachCm);
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Actor;
			OutLabel = Target->GetInteractionLabel(Character);
		}
	}
	if (Best || (Character->GetInjuries() && Character->GetInjuries()->IsBleeding()))
	{
		return Best;
	}
	// Nothing to use: the player in front of the camera, for contacts, crew, police work and reports.
	for (TActorIterator<ADabdabaCharacter> It(World); It; ++It)
	{
		const ADabdabaPlayerState* State = *It != Character ? It->GetPlayerState<ADabdabaPlayerState>() : nullptr;
		const FVector Way = It->GetActorLocation() - Character->GetActorLocation();
		const double Score = FVector::DotProduct(Way.GetSafeNormal2D(), Look.GetSafeNormal2D()) - Way.Size2D() / (2.0 * ContextReachCm);
		if (State && !It->IsHidden() && !State->GetNakamaUserId().IsEmpty() && Way.Size() <= ContextReachCm && Score > FMath::Max(0.0, BestScore))
		{
			BestScore = Score;
			Best = *It;
			OutLabel = State->GetPublicName();
		}
	}
	return Best;
}

void UDabdabaHud::PressContext()
{
	ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (!Character)
	{
		return;
	}
	FText Label;
	AActor* Found = FindInteractable(Label);
	if (IDabdabaInteractable* Target = Cast<IDabdabaInteractable>(Found))
	{
		Target->Interact(Character);
	}
	else if (ADabdabaRtoCourse* Course = Cast<ADabdabaRtoCourse>(Found))
	{
		UDabdabaRtoTestComponent* Test = GetOwningPlayer()->FindComponentByClass<UDabdabaRtoTestComponent>();
		if (Test)
		{
			Test->ServerStartDrivingTest(Course);
		}
	}
	else if (Character->GetInjuries() && Character->GetInjuries()->IsBleeding())
	{
		Character->GetInjuries()->ServerUseFirstAidKit(nullptr);
	}
	else if (const ADabdabaCharacter* Person = Cast<ADabdabaCharacter>(Found))
	{
		const ADabdabaPlayerState* State = Person->GetPlayerState<ADabdabaPlayerState>();
		if (UDabdabaUIManager* Manager = State ? GetManager() : nullptr)
		{
			Manager->OpenScreen(UDabdabaPersonScreen::StaticClass(), State->GetNakamaUserId());
		}
	}
}

void UDabdabaHud::PressControl(FName Id, bool bDown)
{
	ADabdabaCharacter* Character = GetDabdabaCharacter();
	ADabdabaVehiclePawn* Vehicle = GetDrivenVehicle();
	UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Character);
	if (bDown)
	{
		if (const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
		{
			Settings->Buzz(GetOwningPlayer(), 0.25f);
		}
	}
	if (Id == TEXT("throttle"))
	{
		Throttle = bDown ? 1.f : 0.f;
	}
	else if (Id == TEXT("brake"))
	{
		Brake = bDown ? 1.f : 0.f;
	}
	else if (Id == TEXT("run") && Character)
	{
		Character->RequestGait(bDown ? EDabdabaGait::Sprint : EDabdabaGait::Jog);
	}
	else if (Id == TEXT("aim") && Combat)
	{
		Combat->ServerSetAiming(bDown);
	}
	else if (Id == TEXT("jump") && Character)
	{
		bDown ? Character->Jump() : Character->StopJumping();
	}
	else if (!bDown)
	{
		return;
	}
	else if (Id == TEXT("exit") && GetVehicle())
	{
		GetVehicle()->RequestExit();
	}
	else if (Id == TEXT("horn") && Vehicle)
	{
		Vehicle->PressHorn();
	}
	else if (Id == TEXT("gear_up") && Vehicle)
	{
		Vehicle->ShiftUp();
	}
	else if (Id == TEXT("gear_down") && Vehicle)
	{
		Vehicle->ShiftDown();
	}
	else if (Id == TEXT("indicator") && Vehicle)
	{
		const EDabdabaIndicator Now = Vehicle->GetIndicator();
		Vehicle->ServerSetIndicator(Now == EDabdabaIndicator::Off ? EDabdabaIndicator::Left : Now == EDabdabaIndicator::Left ? EDabdabaIndicator::Right : EDabdabaIndicator::Off);
	}
	else if (Id == TEXT("attack") && Combat && Character)
	{
		if (Combat->HasFirearmDrawn())
		{
			if (Combat->GetAmmoInMagazine() <= 0)
			{
				Combat->ServerReload();
			}
			else
			{
				Combat->PullTrigger();
			}
			return;
		}
		// A blow lands on whoever stands in front; the server checks reach and angle.
		APawn* Nearest = nullptr;
		double NearestDistance = 220.0;
		for (TActorIterator<ADabdabaCharacter> It(GetWorld()); It; ++It)
		{
			const FVector Way = It->GetActorLocation() - Character->GetActorLocation();
			if (*It != Character && !It->IsHidden() && Way.Size() < NearestDistance && FVector::DotProduct(Way.GetSafeNormal2D(), Character->GetActorForwardVector()) > 0.3)
			{
				NearestDistance = Way.Size();
				Nearest = *It;
			}
		}
		Combat->ServerMelee(Nearest);
	}
	else if (Id == TEXT("weapon") && Combat)
	{
		// One tap per weapon, and the last tap puts everything away.
		const TArray<FName> Weapons = Combat->GetAvailableWeapons();
		const int32 Next = Combat->IsDrawn() ? Weapons.Find(Combat->GetEquippedWeapon()) + 1 : 0;
		if (Weapons.IsValidIndex(Next))
		{
			Combat->ServerDraw(Weapons[Next]);
		}
		else
		{
			Combat->ServerHolster();
		}
	}
	else if (UDabdabaUIManager* Manager = GetManager())
	{
		if (Id == TEXT("emote"))
		{
			Manager->OpenScreen(UDabdabaEmoteWheel::StaticClass(), FString());
		}
		else if (Id == TEXT("chat"))
		{
			Manager->OpenApp(DabdabaPhoneApps::Messages, FString());
		}
	}
}

void UDabdabaHud::DriveInput(float DeltaSeconds)
{
	ADabdabaCharacter* Character = GetDabdabaCharacter();
	const UDabdabaUIManager* Manager = GetManager();
	const bool bCovered = Manager && Manager->IsCovered();
	if (bCovered)
	{
		bStickHeld = false;
		Throttle = 0.f;
	}
	const FVector2D Axis = bStickHeld ? FDabdabaStick::Read(StickStart, StickNow) : FVector2D::ZeroVector;
	ADabdabaVehiclePawn* Vehicle = GetDrivenVehicle();
	if (LastDriven.Get() != Vehicle)
	{
		if (ADabdabaVehiclePawn* Old = LastDriven.Get())
		{
			Old->SetThrottleInput(0.f);
			Old->SetBrakeInput(0.f);
			Old->SetSteeringInput(0.f);
		}
		LastDriven = Vehicle;
		Throttle = 0.f;
		Brake = 0.f;
	}
	if (Vehicle)
	{
		const bool bOneThumb = GetPrefs().bOneThumbDriving;
		// In one-thumb mode a pull down brakes and a push up gives full throttle.
		const float Pull = bOneThumb ? static_cast<float>(FMath::Max(0.0, -Axis.Y - 0.3) / 0.7) : 0.f;
		const float Braking = FMath::Max(Brake, Pull);
		const float Going = bOneThumb ? (bCovered || Braking > 0.f || !bStickHeld ? 0.f : (Axis.Y > 0.7 ? 1.f : OneThumbThrottle)) : Throttle;
		Vehicle->SetSteeringInput(static_cast<float>(Axis.X));
		Vehicle->SetThrottleInput(Going);
		Vehicle->SetBrakeInput(Braking);
		Vehicle->SetHandbrake(Braking > 0.f && Vehicle->GetSpeedKmh() < 2.f);
	}
	else if (Character && !GetVehicle())
	{
		if (!Axis.IsNearlyZero())
		{
			Character->MoveByStick(Axis);
		}
		UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Character);
		APlayerController* Controller = GetOwningPlayer();
		if (Combat && Combat->HasFirearmDrawn() && Controller && !bCovered)
		{
			const FRotator Help = Combat->ComputeAimAssist(DeltaSeconds);
			if (!Help.IsNearlyZero())
			{
				Controller->SetControlRotation(Controller->GetControlRotation() + Help);
			}
			if (Combat->ShouldAutoFire())
			{
				Combat->PullTrigger();
			}
		}
	}
}

void UDabdabaHud::UpdateBanner()
{
	UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
	const FDabdabaPhoneNotificationEntry* Entry = Phone ? Phone->GetQueue().GetBanner(FPlatformTime::Seconds()) : nullptr;
	const int32 Id = Entry ? Entry->Id : 0;
	if (!BannerSlot || Id == ShownBanner || !WidgetTree)
	{
		return;
	}
	ShownBanner = Id;
	if (!Entry)
	{
		BannerSlot->SetContent(nullptr);
		return;
	}
	Reveal();
	const FDabdabaUI UI(*WidgetTree);
	EDabdabaUIColour Mark = EDabdabaUIColour::Teal;
	EDabdabaShape Sign = EDabdabaShape::Circle;
	switch (Entry->Notification.Severity)
	{
	case EDabdabaNotificationSeverity::Info: Mark = EDabdabaUIColour::PoliceBlue; Sign = EDabdabaShape::Square; break;
	case EDabdabaNotificationSeverity::Success: break;
	case EDabdabaNotificationSeverity::Warning: Mark = EDabdabaUIColour::Saffron; Sign = EDabdabaShape::Diamond; break;
	case EDabdabaNotificationSeverity::Urgent: Mark = EDabdabaUIColour::Siren; Sign = EDabdabaShape::Triangle; break;
	}
	UWidget* Body = UI.Row({
		FDabdabaItem(UI.Icon(Sign, Mark, 12.f), 0.f, HAlign_Center, VAlign_Top),
		FDabdabaItem(UI.Column({ UI.Section(Entry->Notification.Title, Mark), UI.Small(Entry->Notification.Body, EDabdabaUIColour::Paper) }, 1.f), 1.f) });
	BannerSlot->SetContent(UI.Tappable(Body, [this, Id]()
	{
		if (UDabdabaPhoneComponent* Each = UDabdabaPhoneComponent::Get(GetOwningPlayer()))
		{
			Each->OpenNotification(Id);
		}
	}, EDabdabaButtonStyle::Hud, FMargin(10.f, 8.f), 10.f));
}

void UDabdabaHud::BindHistory()
{
	const UWorld* World = GetWorld();
	if (!World || !World->GetGameState<ADabdabaHistoryGameState>())
	{
		return;
	}
	UDabdabaHistoryPlayerComponent* Player = UDabdabaHistoryMissionScreen::FindPlayer(GetOwningPlayer());
	if (Player && BoundHistory.Get() != Player)
	{
		BoundHistory = Player;
		Player->OnLinePlayed.AddUniqueDynamic(this, &UDabdabaHud::HandleLine);
		Player->OnNotice.AddUniqueDynamic(this, &UDabdabaHud::HandleNotice);
	}
	UDabdabaUIManager* Manager = GetManager();
	if (Manager && !Manager->FindScreen(UDabdabaHistoryMissionScreen::StaticClass()))
	{
		Manager->OpenScreen(UDabdabaHistoryMissionScreen::StaticClass(), FString(), HistoryScreenZ);
	}
}

void UDabdabaHud::BindActions()
{
	const APlayerController* Controller = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!Controller || !World)
	{
		return;
	}
	UDabdabaVehicleInteractionComponent* Interaction = Controller->FindComponentByClass<UDabdabaVehicleInteractionComponent>();
	if (Interaction && BoundVehicleMessages.Get() != Interaction)
	{
		BoundVehicleMessages = Interaction;
		Interaction->OnMessage.AddUniqueDynamic(this, &UDabdabaHud::HandleNotice);
		Interaction->OnDocumentsShown.AddUniqueDynamic(this, &UDabdabaHud::HandleDocuments);
	}
	UDabdabaRtoTestComponent* Test = Controller->FindComponentByClass<UDabdabaRtoTestComponent>();
	if (Test && BoundQuiz.Get() != Test)
	{
		BoundQuiz = Test;
		Test->OnQuizStarted.AddUniqueDynamic(this, &UDabdabaHud::HandleQuizStarted);
		Test->OnCourseProgress.AddUniqueDynamic(this, &UDabdabaHud::HandleCourseProgress);
		Test->OnCourseFinished.AddUniqueDynamic(this, &UDabdabaHud::HandleCourseFinished);
	}
	UDabdabaStoryComponent* Story = Controller->FindComponentByClass<UDabdabaStoryComponent>();
	if (Story && BoundStory.Get() != Story)
	{
		BoundStory = Story;
		Story->OnLine.AddUniqueDynamic(this, &UDabdabaHud::HandleStoryLine);
		Story->OnNotice.AddUniqueDynamic(this, &UDabdabaHud::HandleNotice);
		Story->OnChoiceOffered.AddUniqueDynamic(this, &UDabdabaHud::HandleStoryChoice);
	}
	UDabdabaCrimeComponent* Crime = UDabdabaCrimeComponent::Get(GetDabdabaCharacter());
	if (Crime && BoundCrime.Get() != Crime)
	{
		BoundCrime = Crime;
		Crime->OnHeistInvite.AddUniqueDynamic(this, &UDabdabaHud::HandleHeistInvite);
	}
	for (TActorIterator<ADabdabaVendorCart> It(World); It; ++It)
	{
		It->OnCartOpened.AddUniqueDynamic(this, &UDabdabaHud::HandleCartOpened);
	}
	for (TActorIterator<ADabdabaVehiclePointBase> It(World); It; ++It)
	{
		It->OnUsed.AddUniqueDynamic(this, &UDabdabaHud::HandlePointUsed);
	}
	if (GetPrefs().bVisualSoundCues)
	{
		for (TActorIterator<ADabdabaVehiclePawn> It(World); It; ++It)
		{
			It->OnHorn.AddUniqueDynamic(this, &UDabdabaHud::HandleHorn);
		}
	}
	// Custody has its own screen, so a jailed player always sees the time left and the bail button.
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(GetDabdabaCharacter());
	UDabdabaUIManager* Manager = GetManager();
	if (Arrest && Manager && (Arrest->IsCuffed() || Arrest->IsJailed()) && !Manager->FindScreen(UDabdabaCustodyScreen::StaticClass()))
	{
		Manager->OpenScreen(UDabdabaCustodyScreen::StaticClass(), FString(), HistoryScreenZ);
	}
}

void UDabdabaHud::HandleHeistInvite(const FText& LeaderName, FName HeistId)
{
	if (UDabdabaUIManager* Manager = GetManager())
	{
		Manager->OpenScreen(UDabdabaHeistScreen::StaticClass(), HeistId.ToString() + TEXT("|") + LeaderName.ToString());
	}
}

void UDabdabaHud::HandleCartOpened(ADabdabaVendorCart* Cart, APawn* Customer)
{
	UDabdabaUIManager* Manager = GetManager();
	if (!Cart || !Manager || Customer != GetDabdabaCharacter())
	{
		return;
	}
	if (UDabdabaCartScreen* Screen = Cast<UDabdabaCartScreen>(Manager->OpenScreen(UDabdabaCartScreen::StaticClass(), FString())))
	{
		Screen->ShowCart(Cart);
	}
}

void UDabdabaHud::HandleQuizStarted(const TArray<FName>& QuestionIds, int32 SecondsAllowed)
{
	UDabdabaUIManager* Manager = GetManager();
	if (UDabdabaQuizScreen* Screen = Manager ? Cast<UDabdabaQuizScreen>(Manager->OpenScreen(UDabdabaQuizScreen::StaticClass(), FString())) : nullptr)
	{
		Screen->Begin(QuestionIds, SecondsAllowed);
	}
}

void UDabdabaHud::HandlePointUsed(AActor* Point, APawn*)
{
	TSubclassOf<UDabdabaScreen> Class;
	if (Cast<ADabdabaFuelPump>(Point))
	{
		Class = UDabdabaFuelScreen::StaticClass();
	}
	else if (Cast<ADabdabaVehicleServicePoint>(Point))
	{
		Class = UDabdabaGarageScreen::StaticClass();
	}
	else if (Cast<ADabdabaRtoDesk>(Point))
	{
		Class = UDabdabaRtoScreen::StaticClass();
	}
	UDabdabaUIManager* Manager = GetManager();
	if (UDabdabaPointScreen* Screen = Manager && Class ? Cast<UDabdabaPointScreen>(Manager->OpenScreen(Class, FString())) : nullptr)
	{
		Screen->SetPoint(Point);
	}
}

void UDabdabaHud::HandleDocuments(const FDabdabaVehicleDocuments& Documents, const FText& DriverName)
{
	UDabdabaUIManager* Manager = GetManager();
	if (UDabdabaPapersScreen* Screen = Manager ? Cast<UDabdabaPapersScreen>(Manager->OpenScreen(UDabdabaPapersScreen::StaticClass(), FString())) : nullptr)
	{
		Screen->ShowPapers(Documents, DriverName);
	}
}

void UDabdabaHud::HandleCourseProgress(int32 NextGate, int32 GateCount, int32 MinorFaults, const FText& LastFault)
{
	const FText Progress = DabdabaText::Format(TEXT("Hud.Course"), NextGate, GateCount, MinorFaults);
	Say(LastFault.IsEmpty() ? Progress : FText::Format(INVTEXT("{0}\n{1}"), Progress, LastFault), 4.0);
}

void UDabdabaHud::HandleCourseFinished(bool bPassed, const FText& Reason)
{
	const FText Result = DabdabaText::Get(bPassed ? TEXT("Hud.CoursePassed") : TEXT("Hud.CourseFailed"));
	Say(Reason.IsEmpty() ? Result : FText::Format(INVTEXT("{0}\n{1}"), Result, Reason), 6.0);
}

void UDabdabaHud::Poll()
{
	if (Signature() != BuiltSignature)
	{
		Redraw();
		return;
	}
	BindHistory();
	BindActions();
	UpdateTexts();
	UpdateBanner();
	for (UDabdabaCanvas* Canvas : { MiniMap.Get(), Stars.Get() })
	{
		if (Canvas)
		{
			Canvas->Repaint();
		}
	}
	SoundCues.RemoveAll([](const FSoundCue& Cue) { return Cue.Until < FPlatformTime::Seconds(); });
}

void UDabdabaHud::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	DriveInput(InDeltaTime);
	if (SoundCues.Num() > 0 && Cues)
	{
		Cues->Repaint();
	}
	const UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(GetDabdabaCharacter());
	if (Wanted && Wanted->IsPoliceNearby() && Stars)
	{
		Stars->Repaint();
	}
}

void UDabdabaHud::AddSoundCue(const FText& Label, const FVector& Location)
{
	const APlayerController* Controller = GetOwningPlayer();
	const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
	if (!GetPrefs().bVisualSoundCues || !View || FVector::Dist(View->GetActorLocation(), Location) > SoundCueReachCm)
	{
		return;
	}
	if (SoundCues.Num() >= 4)
	{
		SoundCues.RemoveAt(0);
	}
	FSoundCue& Cue = SoundCues.AddDefaulted_GetRef();
	Cue.Label = Label;
	Cue.Location = Location;
	Cue.Until = FPlatformTime::Seconds() + 2.0;
}

void UDabdabaHud::HandleHorn(ADabdabaVehiclePawn* Vehicle)
{
	if (Vehicle && Vehicle != GetVehicle())
	{
		AddSoundCue(DabdabaText::Get(TEXT("Cue.Horn")), Vehicle->GetActorLocation());
	}
}

void UDabdabaHud::HandleLine(const FDabdabaHistoryDialogueLine& Line)
{
	const FDabdabaClientPrefs& Prefs = GetPrefs();
	if (!Prefs.bSubtitles)
	{
		return;
	}
	const FText Words = BoundHistory.IsValid() ? BoundHistory->GetLineText(Line) : Line.English;
	const FText Speaker = UDabdabaHistoryMissionScreen::SpeakerName(this, Line.Speaker);
	// The history component waits just as long before the next line.
	HandleStoryLine(Speaker, Words, static_cast<float>(dabdaba::rules::story::ReadingSeconds(TCHAR_TO_UTF8(*Words.ToString()))));
}

void UDabdabaHud::HandleStoryLine(const FText& Speaker, const FText& Words, float Seconds)
{
	const FDabdabaClientPrefs& Prefs = GetPrefs();
	if (Prefs.bSubtitles)
	{
		Say(Prefs.bSpeakerNames && !Speaker.IsEmpty() ? DabdabaText::Format(TEXT("Hud.Subtitle"), Speaker, Words) : Words, Seconds);
	}
}

void UDabdabaHud::HandleStoryChoice(FName ChoiceId)
{
	if (UDabdabaUIManager* Manager = GetManager())
	{
		Manager->OpenScreen(UDabdabaStoryChoiceScreen::StaticClass(), ChoiceId.ToString());
	}
}

void UDabdabaHud::HandleNotice(const FText& Message)
{
	Say(Message, 4.0);
}
