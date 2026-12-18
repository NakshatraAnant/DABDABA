// The HUD's touch input, the context button, and the events other systems send to the screen.

#include "Character/BharatCharacter.h"
#include "Character/BharatInjuryComponent.h"
#include "Combat/BharatCombatComponent.h"
#include "Combat/BharatCombatPreferences.h"
#include "Core/BharatCollision.h"
#include "Economy/BharatInteractable.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "History/BharatHistoryGameState.h"
#include "History/BharatHistoryPlayerComponent.h"
#include "Jobs/BharatVendorCart.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatCrimeComponent.h"
#include "Law/BharatWantedComponent.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Phone/BharatPhoneComponent.h"
#include "UI/BharatActionScreens.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatHistoryMissionScreen.h"
#include "UI/BharatHud.h"
#include "UI/BharatSafetyScreens.h"
#include "UI/BharatUIManager.h"
#include "UI/BharatVehicleScreens.h"
#include "Vehicles/BharatRtoTest.h"
#include "Vehicles/BharatVehicleInteractionComponent.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "Vehicles/BharatVehicleServicePoints.h"

namespace
{
	constexpr float ContextReachCm = 260.f;
	constexpr float LookDegreesPerUnit = 0.12f;
	constexpr float OneThumbThrottle = 0.65f;
	constexpr double SoundCueReachCm = 6000.0;
	constexpr int32 HistoryScreenZ = 5;
}

FVector2D FBharatStick::Read(const FVector2f& Start, const FVector2f& Now)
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

void UBharatHud::BuildThumbAreas(const FBharatUI& UI, UCanvasPanel* Panel)
{
	Stick = UI.Canvas(FVector2D(100.0, 100.0), [this](FBharatPainter& P)
	{
		const bool bSteering = GetDrivenVehicle() != nullptr;
		const FVector2f Rest(GetPrefs().bLeftHanded ? P.Size().X - 88.f : 88.f, P.Size().Y - 84.f);
		const FVector2f Base = bStickHeld ? StickStart : Rest;
		const FVector2f Offset = bStickHeld ? (StickNow - StickStart).GetClampedToMaxSize(FBharatStick::Radius - 24.f) : FVector2f::ZeroVector;
		const FLinearColor Paper = UBharatUIStyle::Colour(EBharatUIColour::Paper);
		const float Strength = bStickHeld ? 1.f : 0.6f;
		P.Ring(Base, FBharatStick::Radius, Paper.CopyWithNewOpacity(0.45f * Strength), 1.5f);
		if (bSteering)
		{
			P.Line({ Base - FVector2f(FBharatStick::Radius - 8.f, 0.f), Base + FVector2f(FBharatStick::Radius - 8.f, 0.f) }, Paper.CopyWithNewOpacity(0.25f), 1.5f);
		}
		P.NextLayer();
		P.Circle(Base + Offset, 24.f, Paper.CopyWithNewOpacity(0.55f * Strength));
	});
	Stick->SetVisibility(ESlateVisibility::Visible);
	Stick->OnPointer = [this](EBharatPointerPhase Phase, const FVector2f& Local, const FVector2f&)
	{
		bStickHeld = Phase != EBharatPointerPhase::Up;
		if (Phase == EBharatPointerPhase::Down)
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
	UBharatCanvas* Look = UI.Canvas(FVector2D(100.0, 100.0), nullptr);
	Look->SetVisibility(ESlateVisibility::Visible);
	Look->OnPointer = [this](EBharatPointerPhase Phase, const FVector2f& Local, const FVector2f&)
	{
		APlayerController* Controller = GetOwningPlayer();
		if (Phase == EBharatPointerPhase::Move && Controller)
		{
			const UBharatCombatPreferences* Combat = GetOwningLocalPlayer() ? GetOwningLocalPlayer()->GetSubsystem<UBharatCombatPreferences>() : nullptr;
			const FVector2f Delta = (Local - LookLast) * LookDegreesPerUnit * (Combat ? Combat->GetPrefs().LookSensitivity : 1.f);
			Controller->AddYawInput(Delta.X);
			Controller->AddPitchInput(Delta.Y);
		}
		LookLast = Local;
		return true;
	};
	auto Half = [this, Panel](UWidget* Child, bool bLeft)
	{
		UCanvasPanelSlot* Area = FBharatUI::PlaceFull(Panel, Child, 0);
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

AActor* UBharatHud::FindInteractable(FText& OutLabel) const
{
	ABharatCharacter* Character = GetBharatCharacter();
	APlayerController* Controller = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!Character || !Controller || !World)
	{
		return nullptr;
	}
	if (const ABharatVehiclePawn* Vehicle = GetVehicle())
	{
		// From the driver's seat only a pump, a garage or the start of a driving test can be used, and only when stopped.
		if (Vehicle != GetDrivenVehicle() || Vehicle->GetSpeedKmh() > 3.f)
		{
			return nullptr;
		}
		for (TActorIterator<ABharatVehiclePointBase> It(World); It; ++It)
		{
			if (!It->IsA<ABharatRtoDesk>() && It->CanInteract(Character))
			{
				OutLabel = It->GetInteractionLabel(Character);
				return *It;
			}
		}
		for (TActorIterator<ABharatRtoCourse> It(World); It; ++It)
		{
			if (FVector::Dist2D(It->GetActorLocation(), Vehicle->GetActorLocation()) <= It->RadiusCm)
			{
				OutLabel = BharatText::Get(TEXT("Hud.StartCourse"));
				return *It;
			}
		}
		return nullptr;
	}
	// Whatever is closest to where the player looks, within arm's reach.
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatContext), false, Character);
	World->OverlapMultiByChannel(Hits, Character->GetActorLocation(), FQuat::Identity, BharatCollision::Interaction, FCollisionShape::MakeSphere(ContextReachCm), Params);
	const FVector Look = Controller->GetControlRotation().Vector();
	AActor* Best = nullptr;
	double BestScore = -UE_MAX_FLT;
	for (const FOverlapResult& Hit : Hits)
	{
		AActor* Actor = Hit.GetActor();
		IBharatInteractable* Target = Cast<IBharatInteractable>(Actor);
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
	for (TActorIterator<ABharatCharacter> It(World); It; ++It)
	{
		const ABharatPlayerState* State = *It != Character ? It->GetPlayerState<ABharatPlayerState>() : nullptr;
		const FVector Way = It->GetActorLocation() - Character->GetActorLocation();
		const double Score = FVector::DotProduct(Way.GetSafeNormal2D(), Look.GetSafeNormal2D()) - Way.Size2D() / (2.0 * ContextReachCm);
		if (State && !State->GetNakamaUserId().IsEmpty() && Way.Size() <= ContextReachCm && Score > FMath::Max(0.0, BestScore))
		{
			BestScore = Score;
			Best = *It;
			OutLabel = State->GetPublicName();
		}
	}
	return Best;
}

void UBharatHud::PressContext()
{
	ABharatCharacter* Character = GetBharatCharacter();
	if (!Character)
	{
		return;
	}
	FText Label;
	AActor* Found = FindInteractable(Label);
	if (IBharatInteractable* Target = Cast<IBharatInteractable>(Found))
	{
		Target->Interact(Character);
	}
	else if (ABharatRtoCourse* Course = Cast<ABharatRtoCourse>(Found))
	{
		UBharatRtoTestComponent* Test = GetOwningPlayer()->FindComponentByClass<UBharatRtoTestComponent>();
		if (Test)
		{
			Test->ServerStartDrivingTest(Course);
		}
	}
	else if (Character->GetInjuries() && Character->GetInjuries()->IsBleeding())
	{
		Character->GetInjuries()->ServerUseFirstAidKit(nullptr);
	}
	else if (const ABharatCharacter* Person = Cast<ABharatCharacter>(Found))
	{
		const ABharatPlayerState* State = Person->GetPlayerState<ABharatPlayerState>();
		if (UBharatUIManager* Manager = State ? GetManager() : nullptr)
		{
			Manager->OpenScreen(UBharatPersonScreen::StaticClass(), State->GetNakamaUserId());
		}
	}
}

void UBharatHud::PressControl(FName Id, bool bDown)
{
	ABharatCharacter* Character = GetBharatCharacter();
	ABharatVehiclePawn* Vehicle = GetDrivenVehicle();
	UBharatCombatComponent* Combat = UBharatCombatComponent::Get(Character);
	if (bDown)
	{
		if (const UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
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
		Character->RequestGait(bDown ? EBharatGait::Sprint : EBharatGait::Jog);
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
		const EBharatIndicator Now = Vehicle->GetIndicator();
		Vehicle->ServerSetIndicator(Now == EBharatIndicator::Off ? EBharatIndicator::Left : Now == EBharatIndicator::Left ? EBharatIndicator::Right : EBharatIndicator::Off);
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
		for (TActorIterator<ABharatCharacter> It(GetWorld()); It; ++It)
		{
			const FVector Way = It->GetActorLocation() - Character->GetActorLocation();
			if (*It != Character && Way.Size() < NearestDistance && FVector::DotProduct(Way.GetSafeNormal2D(), Character->GetActorForwardVector()) > 0.3)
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
	else if (UBharatUIManager* Manager = GetManager())
	{
		if (Id == TEXT("emote"))
		{
			Manager->OpenScreen(UBharatEmoteWheel::StaticClass(), FString());
		}
		else if (Id == TEXT("chat"))
		{
			Manager->OpenApp(BharatPhoneApps::Messages, FString());
		}
	}
}

void UBharatHud::DriveInput(float DeltaSeconds)
{
	ABharatCharacter* Character = GetBharatCharacter();
	const UBharatUIManager* Manager = GetManager();
	const bool bCovered = Manager && Manager->IsCovered();
	if (bCovered)
	{
		bStickHeld = false;
		Throttle = 0.f;
	}
	const FVector2D Axis = bStickHeld ? FBharatStick::Read(StickStart, StickNow) : FVector2D::ZeroVector;
	ABharatVehiclePawn* Vehicle = GetDrivenVehicle();
	if (LastDriven.Get() != Vehicle)
	{
		if (ABharatVehiclePawn* Old = LastDriven.Get())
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
		UBharatCombatComponent* Combat = UBharatCombatComponent::Get(Character);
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

void UBharatHud::UpdateBanner()
{
	UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
	const FBharatPhoneNotificationEntry* Entry = Phone ? Phone->GetQueue().GetBanner(FPlatformTime::Seconds()) : nullptr;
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
	const FBharatUI UI(*WidgetTree);
	EBharatUIColour Mark = EBharatUIColour::Teal;
	EBharatShape Sign = EBharatShape::Circle;
	switch (Entry->Notification.Severity)
	{
	case EBharatNotificationSeverity::Info: Mark = EBharatUIColour::PoliceBlue; Sign = EBharatShape::Square; break;
	case EBharatNotificationSeverity::Success: break;
	case EBharatNotificationSeverity::Warning: Mark = EBharatUIColour::Saffron; Sign = EBharatShape::Diamond; break;
	case EBharatNotificationSeverity::Urgent: Mark = EBharatUIColour::Siren; Sign = EBharatShape::Triangle; break;
	}
	UWidget* Body = UI.Row({
		FBharatItem(UI.Icon(Sign, Mark, 12.f), 0.f, HAlign_Center, VAlign_Top),
		FBharatItem(UI.Column({ UI.Section(Entry->Notification.Title, Mark), UI.Small(Entry->Notification.Body, EBharatUIColour::Paper) }, 1.f), 1.f) });
	BannerSlot->SetContent(UI.Tappable(Body, [this, Id]()
	{
		if (UBharatPhoneComponent* Each = UBharatPhoneComponent::Get(GetOwningPlayer()))
		{
			Each->OpenNotification(Id);
		}
	}, EBharatButtonStyle::Hud, FMargin(10.f, 8.f), 10.f));
}

void UBharatHud::BindHistory()
{
	const UWorld* World = GetWorld();
	if (!World || !World->GetGameState<ABharatHistoryGameState>())
	{
		return;
	}
	UBharatHistoryPlayerComponent* Player = UBharatHistoryMissionScreen::FindPlayer(GetOwningPlayer());
	if (Player && BoundHistory.Get() != Player)
	{
		BoundHistory = Player;
		Player->OnLinePlayed.AddUniqueDynamic(this, &UBharatHud::HandleLine);
		Player->OnNotice.AddUniqueDynamic(this, &UBharatHud::HandleNotice);
	}
	UBharatUIManager* Manager = GetManager();
	if (Manager && !Manager->FindScreen(UBharatHistoryMissionScreen::StaticClass()))
	{
		Manager->OpenScreen(UBharatHistoryMissionScreen::StaticClass(), FString(), HistoryScreenZ);
	}
}

void UBharatHud::BindActions()
{
	const APlayerController* Controller = GetOwningPlayer();
	UWorld* World = GetWorld();
	if (!Controller || !World)
	{
		return;
	}
	UBharatVehicleInteractionComponent* Interaction = Controller->FindComponentByClass<UBharatVehicleInteractionComponent>();
	if (Interaction && BoundVehicleMessages.Get() != Interaction)
	{
		BoundVehicleMessages = Interaction;
		Interaction->OnMessage.AddUniqueDynamic(this, &UBharatHud::HandleNotice);
		Interaction->OnDocumentsShown.AddUniqueDynamic(this, &UBharatHud::HandleDocuments);
	}
	UBharatRtoTestComponent* Test = Controller->FindComponentByClass<UBharatRtoTestComponent>();
	if (Test && BoundQuiz.Get() != Test)
	{
		BoundQuiz = Test;
		Test->OnQuizStarted.AddUniqueDynamic(this, &UBharatHud::HandleQuizStarted);
		Test->OnCourseProgress.AddUniqueDynamic(this, &UBharatHud::HandleCourseProgress);
		Test->OnCourseFinished.AddUniqueDynamic(this, &UBharatHud::HandleCourseFinished);
	}
	UBharatCrimeComponent* Crime = UBharatCrimeComponent::Get(GetBharatCharacter());
	if (Crime && BoundCrime.Get() != Crime)
	{
		BoundCrime = Crime;
		Crime->OnHeistInvite.AddUniqueDynamic(this, &UBharatHud::HandleHeistInvite);
	}
	for (TActorIterator<ABharatVendorCart> It(World); It; ++It)
	{
		It->OnCartOpened.AddUniqueDynamic(this, &UBharatHud::HandleCartOpened);
	}
	for (TActorIterator<ABharatVehiclePointBase> It(World); It; ++It)
	{
		It->OnUsed.AddUniqueDynamic(this, &UBharatHud::HandlePointUsed);
	}
	if (GetPrefs().bVisualSoundCues)
	{
		for (TActorIterator<ABharatVehiclePawn> It(World); It; ++It)
		{
			It->OnHorn.AddUniqueDynamic(this, &UBharatHud::HandleHorn);
		}
	}
	// Custody has its own screen, so a jailed player always sees the time left and the bail button.
	const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(GetBharatCharacter());
	UBharatUIManager* Manager = GetManager();
	if (Arrest && Manager && (Arrest->IsCuffed() || Arrest->IsJailed()) && !Manager->FindScreen(UBharatCustodyScreen::StaticClass()))
	{
		Manager->OpenScreen(UBharatCustodyScreen::StaticClass(), FString(), HistoryScreenZ);
	}
}

void UBharatHud::HandleHeistInvite(const FText& LeaderName, FName HeistId)
{
	if (UBharatUIManager* Manager = GetManager())
	{
		Manager->OpenScreen(UBharatHeistScreen::StaticClass(), HeistId.ToString() + TEXT("|") + LeaderName.ToString());
	}
}

void UBharatHud::HandleCartOpened(ABharatVendorCart* Cart, APawn* Customer)
{
	UBharatUIManager* Manager = GetManager();
	if (!Cart || !Manager || Customer != GetBharatCharacter())
	{
		return;
	}
	if (UBharatCartScreen* Screen = Cast<UBharatCartScreen>(Manager->OpenScreen(UBharatCartScreen::StaticClass(), FString())))
	{
		Screen->ShowCart(Cart);
	}
}

void UBharatHud::HandleQuizStarted(const TArray<FName>& QuestionIds, int32 SecondsAllowed)
{
	UBharatUIManager* Manager = GetManager();
	if (UBharatQuizScreen* Screen = Manager ? Cast<UBharatQuizScreen>(Manager->OpenScreen(UBharatQuizScreen::StaticClass(), FString())) : nullptr)
	{
		Screen->Begin(QuestionIds, SecondsAllowed);
	}
}

void UBharatHud::HandlePointUsed(AActor* Point, APawn*)
{
	TSubclassOf<UBharatScreen> Class;
	if (Cast<ABharatFuelPump>(Point))
	{
		Class = UBharatFuelScreen::StaticClass();
	}
	else if (Cast<ABharatVehicleServicePoint>(Point))
	{
		Class = UBharatGarageScreen::StaticClass();
	}
	else if (Cast<ABharatRtoDesk>(Point))
	{
		Class = UBharatRtoScreen::StaticClass();
	}
	UBharatUIManager* Manager = GetManager();
	if (UBharatPointScreen* Screen = Manager && Class ? Cast<UBharatPointScreen>(Manager->OpenScreen(Class, FString())) : nullptr)
	{
		Screen->SetPoint(Point);
	}
}

void UBharatHud::HandleDocuments(const FBharatVehicleDocuments& Documents, const FText& DriverName)
{
	UBharatUIManager* Manager = GetManager();
	if (UBharatPapersScreen* Screen = Manager ? Cast<UBharatPapersScreen>(Manager->OpenScreen(UBharatPapersScreen::StaticClass(), FString())) : nullptr)
	{
		Screen->ShowPapers(Documents, DriverName);
	}
}

void UBharatHud::HandleCourseProgress(int32 NextGate, int32 GateCount, int32 MinorFaults, const FText& LastFault)
{
	const FText Progress = BharatText::Format(TEXT("Hud.Course"), NextGate, GateCount, MinorFaults);
	Say(LastFault.IsEmpty() ? Progress : FText::Format(INVTEXT("{0}\n{1}"), Progress, LastFault), 4.0);
}

void UBharatHud::HandleCourseFinished(bool bPassed, const FText& Reason)
{
	const FText Result = BharatText::Get(bPassed ? TEXT("Hud.CoursePassed") : TEXT("Hud.CourseFailed"));
	Say(Reason.IsEmpty() ? Result : FText::Format(INVTEXT("{0}\n{1}"), Result, Reason), 6.0);
}

void UBharatHud::Poll()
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
	for (UBharatCanvas* Canvas : { MiniMap.Get(), Stars.Get() })
	{
		if (Canvas)
		{
			Canvas->Repaint();
		}
	}
	SoundCues.RemoveAll([](const FSoundCue& Cue) { return Cue.Until < FPlatformTime::Seconds(); });
}

void UBharatHud::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	DriveInput(InDeltaTime);
	if (SoundCues.Num() > 0 && Cues)
	{
		Cues->Repaint();
	}
	const UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(GetBharatCharacter());
	if (Wanted && Wanted->IsPoliceNearby() && Stars)
	{
		Stars->Repaint();
	}
}

void UBharatHud::AddSoundCue(const FText& Label, const FVector& Location)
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

void UBharatHud::HandleHorn(ABharatVehiclePawn* Vehicle)
{
	if (Vehicle && Vehicle != GetVehicle())
	{
		AddSoundCue(BharatText::Get(TEXT("Cue.Horn")), Vehicle->GetActorLocation());
	}
}

void UBharatHud::HandleLine(const FBharatHistoryDialogueLine& Line)
{
	const FBharatClientPrefs& Prefs = GetPrefs();
	if (!Prefs.bSubtitles)
	{
		return;
	}
	const FText& Words = Prefs.Language == TEXT("hi") && !Line.Hindi.IsEmpty() ? Line.Hindi : Line.English;
	const FText Speaker = UBharatHistoryMissionScreen::SpeakerName(this, Line.Speaker);
	// A reading speed of about 15 characters a second, with a floor for short lines.
	Say(Prefs.bSpeakerNames && !Speaker.IsEmpty() ? BharatText::Format(TEXT("Hud.Subtitle"), Speaker, Words) : Words, FMath::Clamp(Words.ToString().Len() / 15.0, 2.5, 10.0));
}

void UBharatHud::HandleNotice(const FText& Message)
{
	Say(Message, 4.0);
}
