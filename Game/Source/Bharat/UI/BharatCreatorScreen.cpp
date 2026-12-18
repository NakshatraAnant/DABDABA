// See BharatCreatorScreen.h.

#include "UI/BharatCreatorScreen.h"

#include "Backend/BharatBackendSubsystem.h"
#include "HAL/PlatformTime.h"
#include "Character/BharatCharacter.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "UI/Apps/BharatHealthApps.h"
#include "UI/BharatFrontScreens.h"
#include "UI/BharatUIManager.h"

namespace
{
	/** Far from the playable area, so nothing else is lit or filmed. */
	const FVector PreviewStage(0.0, 0.0, -200000.0);
	constexpr int32 MaxCharacters = 3;
	constexpr double NameCheckDelaySeconds = 0.6;
}

void UBharatCharacterPreview::Start(UWorld* World)
{
	if (!World || !World->IsGameWorld() || Stage)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	Character = World->SpawnActor<ABharatCharacter>(ABharatCharacter::StaticClass(), PreviewStage, FRotator(0.0, 180.0, 0.0), Params);
	Stage = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(PreviewStage), Params);
	if (!Character || !Stage)
	{
		Stop();
		return;
	}
	Character->SetReplicates(false);
	Character->GetCharacterMovement()->DisableMovement();
	Character->GetCharacterMovement()->GravityScale = 0.f;

	USceneComponent* Base = NewObject<USceneComponent>(Stage);
	Stage->SetRootComponent(Base);
	Base->RegisterComponent();
	Base->SetWorldLocation(PreviewStage);

	Picture = UKismetRenderingLibrary::CreateRenderTarget2D(World, 480, 660, RTF_RGBA8);
	Camera = NewObject<USceneCaptureComponent2D>(Stage);
	Camera->SetupAttachment(Base);
	Camera->SetRelativeLocation(FVector(-330.0, 0.0, 0.0));
	Camera->FOVAngle = 34.f;
	Camera->TextureTarget = Picture;
	Camera->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Camera->ShowOnlyActorComponents(Character, true);
	Camera->bCaptureEveryFrame = true;
	Camera->RegisterComponent();

	// A warm key and a cool fill: skin tones read truly under both.
	const TPair<FVector, FLinearColor> Lights[] = {
		{ FVector(-220.0, -160.0, 120.0), FLinearColor(1.f, 0.93f, 0.84f) },
		{ FVector(-200.0, 190.0, 40.0), FLinearColor(0.82f, 0.9f, 1.f) } };
	for (const TPair<FVector, FLinearColor>& Light : Lights)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(Stage);
		Lamp->SetupAttachment(Base);
		Lamp->SetRelativeLocation(Light.Key);
		Lamp->SetLightColor(Light.Value);
		Lamp->SetIntensity(6000.f);
		Lamp->SetAttenuationRadius(900.f);
		Lamp->SetCastShadows(false);
		Lamp->RegisterComponent();
	}
}

void UBharatCharacterPreview::Stop()
{
	if (Character)
	{
		Character->Destroy();
	}
	if (Stage)
	{
		Stage->Destroy();
	}
	Character = nullptr;
	Stage = nullptr;
	Camera = nullptr;
	Picture = nullptr;
}

void UBharatCharacterPreview::Show(const FBharatAppearance& Appearance)
{
	if (Character && Character->GetAppearance())
	{
		Character->GetAppearance()->PreviewAppearance(Appearance);
		// New clothes are new components, so the camera's list is refreshed.
		Camera->ClearShowOnlyComponents();
		Camera->ShowOnlyActorComponents(Character, true);
	}
}

void UBharatCharacterPreview::Turn(float Degrees)
{
	if (Character)
	{
		Character->AddActorWorldRotation(FRotator(0.0, Degrees, 0.0));
	}
}

bool UBharatCreatorScreen::IsNameShapeOk(const FString& Name)
{
	return Name.Len() >= 3 && Name.Len() <= 24 && Name == Name.TrimStartAndEnd() && !Name.Contains(TEXT("  "));
}

int32 UBharatCreatorScreen::FirstFreeSlot(const TArray<int32>& UsedSlots, int32 MaxSlots)
{
	// Slots are numbered from 1 in the backend.
	for (int32 FreeSlot = 1; FreeSlot <= MaxSlots; ++FreeSlot)
	{
		if (!UsedSlots.Contains(FreeSlot))
		{
			return FreeSlot;
		}
	}
	return INDEX_NONE;
}

void UBharatCreatorScreen::OnShown()
{
	if (Creator)
	{
		return;
	}
	Look = UBharatAppearanceLibrary::MakeRandomAppearance(this, FMath::Rand());
	Creator = UBharatCharacterCreator::CreateCharacterCreator(this);
	if (Creator)
	{
		Creator->OnNameChecked.AddUniqueDynamic(this, &UBharatCreatorScreen::HandleNameChecked);
		Creator->OnCharacterCreated.AddUniqueDynamic(this, &UBharatCreatorScreen::HandleCreated);
	}
	Preview = NewObject<UBharatCharacterPreview>(this);
	Preview->Start(GetWorld());
	Preview->Show(Look);
	Redraw();
}

void UBharatCreatorScreen::OnClosed()
{
	if (Preview)
	{
		Preview->Stop();
	}
}

void UBharatCreatorScreen::Change(TFunctionRef<void(FBharatAppearance&)> Edit)
{
	Edit(Look);
	Look = UBharatAppearanceLibrary::SanitizeAppearance(this, Look);
	if (Preview)
	{
		Preview->Show(Look);
	}
	Redraw();
}

void UBharatCreatorScreen::Poll()
{
	const FString Wanted = NameText.TrimStartAndEnd();
	if (!Creator || Wanted == CheckedName || FPlatformTime::Seconds() - NameEditedAt < NameCheckDelaySeconds)
	{
		return;
	}
	CheckedName = Wanted;
	bNameFree = false;
	if (IsNameShapeOk(Wanted))
	{
		Creator->CheckName(Wanted, Argument);
	}
	else
	{
		NameNote = Wanted.IsEmpty() ? FText::GetEmpty() : BharatText::Reason(TEXT("name_length"));
		RefreshName();
	}
}

void UBharatCreatorScreen::HandleNameChecked(bool bAvailable, const FString& Reason)
{
	bNameFree = bAvailable;
	NameNote = bAvailable ? BharatText::Get(TEXT("Creator.NameFree")) : BharatText::Reason(Reason);
	RefreshName();
}

void UBharatCreatorScreen::RefreshName()
{
	// Changed in place: a full redraw would close the on-screen keyboard.
	if (NameNoteText)
	{
		NameNoteText->SetText(NameNote);
		NameNoteText->SetColorAndOpacity(FSlateColor(UBharatUIStyle::Colour(bNameFree ? EBharatUIColour::Teal : EBharatUIColour::Saffron)));
	}
	if (ArriveButton)
	{
		ArriveButton->SetIsEnabled(IsNameReady());
	}
}

bool UBharatCreatorScreen::IsNameReady() const
{
	return bNameFree && CheckedName == NameText.TrimStartAndEnd() && !bCreating;
}

void UBharatCreatorScreen::Create()
{
	const UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	if (!Creator || !Backend || bCreating)
	{
		return;
	}
	bCreating = true;
	SetStatus(BharatText::Get(TEXT("Creator.Creating")), false);
	// The title screen listed the characters moments ago; the server refuses a slot that has been taken since.
	TArray<int32> Used;
	if (const UBharatTitleScreen* Title = GetManager() ? Cast<UBharatTitleScreen>(GetManager()->FindScreen(UBharatTitleScreen::StaticClass())) : nullptr)
	{
		Used = Title->GetUsedSlots();
	}
	const int32 FreeSlot = FirstFreeSlot(Used, MaxCharacters);
	if (FreeSlot == INDEX_NONE)
	{
		HandleCreated(false, FString(), TEXT("character_limit"));
		return;
	}
	Creator->CreateCharacter(FreeSlot, NameText.TrimStartAndEnd(), Argument, Look);
}

void UBharatCreatorScreen::HandleCreated(bool bSuccess, const FString& CharacterId, const FString& Reason)
{
	bCreating = false;
	if (!bSuccess)
	{
		SetStatus(BharatText::Reason(Reason), true);
		return;
	}
	if (UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>())
	{
		Backend->ListCharacters();
	}
	Close();
}

UWidget* UBharatCreatorScreen::BuildPicker(const FBharatUI& UI, const TCHAR* Kind, const FText& Label, FName Current, TFunction<void(FName)> OnPick) const
{
	TArray<UWidget*> Buttons;
	for (const FBharatAppearanceRow& Row : UBharatAppearanceLibrary::GetOptions(this, Kind))
	{
		const FName Id(*Row.Id);
		Buttons.Add(UI.Button(FText::FromString(Row.DisplayName), [Id, OnPick]() { OnPick(Id); }, Id == Current ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline, 40.f));
	}
	return UI.Column({ UI.Small(Label), UI.Wrap(Buttons, 6.f) }, 4.f);
}

UWidget* UBharatCreatorScreen::BuildOptions(const FBharatUI& UI)
{
	TArray<FBharatItem> Items;
	switch (Tab)
	{
	case EBharatCreatorTab::Body:
	{
		Items.Add(UI.Slider(BharatText::Format(TEXT("Creator.Height"), FMath::RoundToInt(Look.HeightCm)), Look.HeightCm, 145.f, 200.f, [this](float Value) { Change([Value](FBharatAppearance& A) { A.HeightCm = Value; }); }));
		Items.Add(UI.Slider(BharatText::Format(TEXT("Creator.Weight"), FMath::RoundToInt(Look.WeightKg)), Look.WeightKg, 40.f, 130.f, [this](float Value) { Change([Value](FBharatAppearance& A) { A.WeightKg = Value; }); }));
		Items.Add(UI.Slider(BharatText::Get(TEXT("Creator.Age")), Look.AgeLines, 0.f, 1.f, [this](float Value) { Change([Value](FBharatAppearance& A) { A.AgeLines = Value; }); }));
		TArray<UWidget*> Tattoos;
		for (const FBharatAppearanceRow& Row : UBharatAppearanceLibrary::GetOptions(this, TEXT("tattoo")))
		{
			const FName Id(*Row.Id);
			Tattoos.Add(UI.Button(FText::FromString(Row.DisplayName), [this, Id]() { Change([Id](FBharatAppearance& A) { if (A.Tattoos.Remove(Id) == 0) { A.Tattoos.Add(Id); } }); },
				Look.Tattoos.Contains(Id) ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline, 40.f));
		}
		Items.Add(UI.Small(BharatText::Get(TEXT("Creator.Tattoos"))));
		Items.Add(UI.Wrap(Tattoos, 6.f));
		break;
	}
	case EBharatCreatorTab::Face:
	{
		TArray<UWidget*> Presets;
		for (const FBharatAppearanceRow& Row : UBharatAppearanceLibrary::GetOptions(this, TEXT("face_preset")))
		{
			const int32 Index = Row.Index;
			Presets.Add(UI.Sized(UI.Button(FText::AsNumber(Index + 1), [this, Index]() { Change([Index](FBharatAppearance& A) { A.FacePreset = Index; }); }, Index == Look.FacePreset ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline, 40.f), 50.f));
		}
		Items.Add(UI.Small(BharatText::Get(TEXT("Creator.FacePreset"))));
		Items.Add(UI.Wrap(Presets, 6.f));
		const TArray<FName> Sliders = UBharatAppearanceLibrary::GetFaceSliderNames(this);
		for (int32 Index = 0; Index < Sliders.Num(); ++Index)
		{
			const float Value = Look.FaceSliders.IsValidIndex(Index) ? Look.FaceSliders[Index] : 0.f;
			Items.Add(UI.Slider(FText::FromString(FName::NameToDisplayString(Sliders[Index].ToString().Replace(TEXT("_"), TEXT(" ")), false)), Value, -1.f, 1.f, [this, Index](float New)
			{
				Change([Index, New](FBharatAppearance& A) { if (A.FaceSliders.Num() <= Index) { A.FaceSliders.SetNumZeroed(Index + 1); } A.FaceSliders[Index] = New; });
			}));
		}
		break;
	}
	case EBharatCreatorTab::Skin:
	{
		TArray<UWidget*> Tones;
		for (const FBharatAppearanceRow& Row : UBharatAppearanceLibrary::GetOptions(this, TEXT("skin_tone")))
		{
			const int32 Index = Row.Index;
			const bool bChosen = Index == Look.SkinTone;
			const FLinearColor Colour = UBharatAppearanceLibrary::GetOptionColour(Row);
			UWidget* Dot = UI.Canvas(FVector2D(40.0, 40.0), [Colour, bChosen](FBharatPainter& P)
			{
				P.Circle(P.Size() * 0.5f, 18.f, Colour);
				if (bChosen)
				{
					P.NextLayer();
					P.Ring(P.Size() * 0.5f, 18.f, UBharatUIStyle::Colour(EBharatUIColour::Paper), 3.f);
				}
			});
			Tones.Add(UI.Tappable(Dot, [this, Index]() { Change([Index](FBharatAppearance& A) { A.SkinTone = Index; }); }, EBharatButtonStyle::Bare, FMargin(2.f), 22.f));
		}
		Items.Add(UI.Small(BharatText::Format(TEXT("Creator.SkinTone"), Look.SkinTone + 1)));
		Items.Add(UI.Wrap(Tones, 0.f));
		TArray<FText> Types;
		for (const FBharatAppearanceRow& Row : UBharatAppearanceLibrary::GetOptions(this, TEXT("body_type")))
		{
			Types.Add(FText::FromString(Row.DisplayName));
		}
		Items.Add(UI.Choice(BharatText::Get(TEXT("Creator.BodyType")), Types, Look.BodyType, [this](int32 Index) { Change([Index](FBharatAppearance& A) { A.BodyType = Index; }); }));
		break;
	}
	case EBharatCreatorTab::Hair:
		Items.Add(BuildPicker(UI, TEXT("hair"), BharatText::Get(TEXT("Creator.Hair")), Look.Hair, [this](FName Id) { Change([Id](FBharatAppearance& A) { A.Hair = Id; }); }));
		Items.Add(BuildPicker(UI, TEXT("hair_colour"), BharatText::Get(TEXT("Creator.HairColour")), Look.HairColour, [this](FName Id) { Change([Id](FBharatAppearance& A) { A.HairColour = Id; }); }));
		Items.Add(BuildPicker(UI, TEXT("facial_hair"), BharatText::Get(TEXT("Creator.FacialHair")), Look.FacialHair, [this](FName Id) { Change([Id](FBharatAppearance& A) { A.FacialHair = Id; }); }));
		break;
	case EBharatCreatorTab::Clothes:
	{
		// Only starter clothes here; everything else is bought or earned in the city.
		TArray<UWidget*> Clothes;
		for (const FBharatAppearanceRow& Row : UBharatAppearanceLibrary::GetOptions(this, TEXT("clothing")))
		{
			EBharatClothingSlot WornOn;
			if (!Row.bStarter || !UBharatWardrobeApp::SlotFromId(Row.Slot, WornOn))
			{
				continue;
			}
			const FName Id(*Row.Id);
			Clothes.Add(UI.Button(FText::FromString(Row.DisplayName), [this, Id, WornOn]() { Change([Id, WornOn](FBharatAppearance& A) { A.SetClothing(WornOn, Id); }); },
				Look.GetClothing(WornOn) == Id ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline, 40.f));
		}
		Items.Add(UI.Small(BharatText::Get(TEXT("Creator.Clothes"))));
		Items.Add(UI.Wrap(Clothes, 6.f));
		break;
	}
	}
	return MainScroll(UI, UI.Column(Items));
}

UWidget* UBharatCreatorScreen::Build(const FBharatUI& UI)
{
	static const TCHAR* const TabKeys[] = { TEXT("Creator.Tab.Body"), TEXT("Creator.Tab.Face"), TEXT("Creator.Tab.Skin"), TEXT("Creator.Tab.Hair"), TEXT("Creator.Tab.Clothes") };
	TArray<FBharatItem> Tabs;
	Tabs.Add(UI.Section(BharatText::Get(TEXT("Creator.Title"))));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TabKeys); ++Index)
	{
		const EBharatCreatorTab Each = static_cast<EBharatCreatorTab>(Index);
		Tabs.Add(UI.Button(BharatText::Get(TabKeys[Index]), [this, Each]() { Tab = Each; Redraw(); }, Each == Tab ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
	}
	Tabs.Add(FBharatItem(UI.Space(0.f), 1.f));
	Tabs.Add(UI.Button(BharatText::Get(TEXT("Common.Back")), [this]() { Close(); }, EBharatButtonStyle::Bare));

	UWidget* Figure = nullptr;
	if (Preview && Preview->GetPicture())
	{
		UBorder* Frame = UI.Box(nullptr, EBharatUIColour::PictureSlot, 12.f, FMargin(0.f));
		FSlateBrush Brush;
		Brush.SetResourceObject(Preview->GetPicture());
		Frame->SetBrush(Brush);
		Figure = Frame;
	}
	else
	{
		Figure = UI.Box(UI.Para(BharatText::Format(TEXT("Creator.NoPreview"), Look.SkinTone + 1), EBharatUIColour::Faint), EBharatUIColour::PictureSlot, 12.f, FMargin(16.f));
	}
	UWidget* Middle = UI.Column({
		FBharatItem(UI.Sized(Figure, 240.f), 1.f, HAlign_Center),
		FBharatItem(UI.Row({
			UI.Button(BharatText::Get(TEXT("Creator.TurnLeft")), [this]() { if (Preview) { Preview->Turn(-30.f); } }),
			UI.Button(BharatText::Get(TEXT("Creator.TurnRight")), [this]() { if (Preview) { Preview->Turn(30.f); } }) }), 0.f, HAlign_Center) });

	UBharatInput* Name = UI.Input(BharatText::Get(TEXT("Creator.NameHint")), NameText, [this](const FString& Value)
	{
		NameText = Value;
		NameEditedAt = FPlatformTime::Seconds();
		RefreshName();
	}, 24);
	NameNoteText = UI.Small(NameNote);
	ArriveButton = UI.Button(BharatText::Get(TEXT("Creator.Arrive")), [this]() { Create(); }, EBharatButtonStyle::Primary);
	RefreshName();
	UWidget* Right = UI.Column({
		UI.Heading(BharatText::Get(TabKeys[static_cast<int32>(Tab)]), 28.f),
		FBharatItem(BuildOptions(UI), 1.f),
		UI.Small(BharatText::Get(TEXT("Creator.Name"))),
		Name,
		NameNoteText.Get(),
		StatusLine(UI),
		ArriveButton.Get() }, 6.f);

	return UI.Row({
		UI.Sized(UI.Box(UI.Column(Tabs, 6.f), EBharatUIColour::Ink, 0.f, FMargin(12.f, 14.f)), 150.f),
		FBharatItem(UI.Box(Middle, EBharatUIColour::Clear, 0.f, FMargin(12.f)), 1.f),
		UI.Sized(UI.Box(Right, EBharatUIColour::Ink, 0.f, FMargin(16.f, 12.f)), 320.f) }, 0.f);
}
