// See DabdabaCreatorScreen.h.

#include "UI/DabdabaCreatorScreen.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "HAL/PlatformTime.h"
#include "Character/DabdabaCharacter.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "UI/Apps/DabdabaHealthApps.h"
#include "UI/DabdabaFrontScreens.h"
#include "UI/DabdabaUIManager.h"

namespace
{
	/** Far from the playable area, so nothing else is lit or filmed. */
	const FVector PreviewStage(0.0, 0.0, -200000.0);
	constexpr int32 MaxCharacters = 3;
	constexpr double NameCheckDelaySeconds = 0.6;
}

void UDabdabaCharacterPreview::Start(UWorld* World)
{
	if (!World || !World->IsGameWorld() || Stage)
	{
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	Character = World->SpawnActor<ADabdabaCharacter>(ADabdabaCharacter::StaticClass(), PreviewStage, FRotator(0.0, 180.0, 0.0), Params);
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

void UDabdabaCharacterPreview::Stop()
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

void UDabdabaCharacterPreview::Show(const FDabdabaAppearance& Appearance)
{
	if (Character && Character->GetAppearance())
	{
		Character->GetAppearance()->PreviewAppearance(Appearance);
		// New clothes are new components, so the camera's list is refreshed.
		Camera->ClearShowOnlyComponents();
		Camera->ShowOnlyActorComponents(Character, true);
	}
}

void UDabdabaCharacterPreview::Turn(float Degrees)
{
	if (Character)
	{
		Character->AddActorWorldRotation(FRotator(0.0, Degrees, 0.0));
	}
}

bool UDabdabaCreatorScreen::IsNameShapeOk(const FString& Name)
{
	return Name.Len() >= 3 && Name.Len() <= 24 && Name == Name.TrimStartAndEnd() && !Name.Contains(TEXT("  "));
}

FString UDabdabaCreatorScreen::JoinName(const FString& First, const FString& Family)
{
	return (First.TrimStartAndEnd() + TEXT(" ") + Family.TrimStartAndEnd()).TrimStartAndEnd();
}

int32 UDabdabaCreatorScreen::FirstFreeSlot(const TArray<int32>& UsedSlots, int32 MaxSlots)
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

void UDabdabaCreatorScreen::OnShown()
{
	if (Creator)
	{
		return;
	}
	Look = UDabdabaAppearanceLibrary::MakeRandomAppearance(this, FMath::Rand());
	Creator = UDabdabaCharacterCreator::CreateCharacterCreator(this);
	if (Creator)
	{
		Creator->OnNameChecked.AddUniqueDynamic(this, &UDabdabaCreatorScreen::HandleNameChecked);
		Creator->OnCharacterCreated.AddUniqueDynamic(this, &UDabdabaCreatorScreen::HandleCreated);
	}
	Preview = NewObject<UDabdabaCharacterPreview>(this);
	Preview->Start(GetWorld());
	Preview->Show(Look);
	Redraw();
}

void UDabdabaCreatorScreen::OnClosed()
{
	if (Preview)
	{
		Preview->Stop();
	}
}

void UDabdabaCreatorScreen::Change(TFunctionRef<void(FDabdabaAppearance&)> Edit)
{
	Edit(Look);
	Look = UDabdabaAppearanceLibrary::SanitizeAppearance(this, Look);
	if (Preview)
	{
		Preview->Show(Look);
	}
	Redraw();
}

void UDabdabaCreatorScreen::Poll()
{
	const FString Wanted = FullName();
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
		NameNote = Wanted.IsEmpty() ? FText::GetEmpty() : DabdabaText::Reason(TEXT("name_length"));
		RefreshName();
	}
}

void UDabdabaCreatorScreen::HandleNameChecked(bool bAvailable, const FString& Reason)
{
	bNameFree = bAvailable;
	NameNote = bAvailable ? DabdabaText::Get(TEXT("Creator.NameFree")) : DabdabaText::Reason(Reason);
	RefreshName();
}

void UDabdabaCreatorScreen::RefreshName()
{
	// Changed in place: a full redraw would close the on-screen keyboard.
	if (NameNoteText)
	{
		NameNoteText->SetText(NameNote);
		NameNoteText->SetColorAndOpacity(FSlateColor(UDabdabaUIStyle::Colour(bNameFree ? EDabdabaUIColour::Teal : EDabdabaUIColour::Saffron)));
	}
	if (ArriveButton)
	{
		ArriveButton->SetIsEnabled(IsNameReady());
	}
}

bool UDabdabaCreatorScreen::IsNameReady() const
{
	return bNameFree && !FirstName.TrimStartAndEnd().IsEmpty() && !FamilyName.TrimStartAndEnd().IsEmpty() && CheckedName == FullName() && !bCreating;
}

void UDabdabaCreatorScreen::Create()
{
	const UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	if (!Creator || !Backend || bCreating)
	{
		return;
	}
	bCreating = true;
	SetStatus(DabdabaText::Get(TEXT("Creator.Creating")), false);
	// The title screen listed the characters moments ago; the server refuses a slot that has been taken since.
	TArray<int32> Used;
	if (const UDabdabaTitleScreen* Title = GetManager() ? Cast<UDabdabaTitleScreen>(GetManager()->FindScreen(UDabdabaTitleScreen::StaticClass())) : nullptr)
	{
		Used = Title->GetUsedSlots();
	}
	const int32 FreeSlot = FirstFreeSlot(Used, MaxCharacters);
	if (FreeSlot == INDEX_NONE)
	{
		HandleCreated(false, FString(), TEXT("character_limit"));
		return;
	}
	Creator->CreateCharacter(FreeSlot, FullName(), Argument, Look);
}

void UDabdabaCreatorScreen::HandleCreated(bool bSuccess, const FString& CharacterId, const FString& Reason)
{
	bCreating = false;
	if (!bSuccess)
	{
		SetStatus(DabdabaText::Reason(Reason), true);
		return;
	}
	if (UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>())
	{
		Backend->ListCharacters();
	}
	Close();
}

UWidget* UDabdabaCreatorScreen::BuildPicker(const FDabdabaUI& UI, const TCHAR* Kind, const FText& Label, FName Current, TFunction<void(FName)> OnPick) const
{
	TArray<UWidget*> Buttons;
	for (const FDabdabaAppearanceRow& Row : UDabdabaAppearanceLibrary::GetOptions(this, Kind))
	{
		const FName Id(*Row.Id);
		Buttons.Add(UI.Button(FText::FromString(Row.DisplayName), [Id, OnPick]() { OnPick(Id); }, Id == Current ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline, 40.f));
	}
	return UI.Column({ UI.Small(Label), UI.Wrap(Buttons, 6.f) }, 4.f);
}

UWidget* UDabdabaCreatorScreen::BuildOptions(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Items;
	switch (Tab)
	{
	case EDabdabaCreatorTab::Body:
	{
		Items.Add(UI.Slider(DabdabaText::Format(TEXT("Creator.Height"), FMath::RoundToInt(Look.HeightCm)), Look.HeightCm, 145.f, 200.f, [this](float Value) { Change([Value](FDabdabaAppearance& A) { A.HeightCm = Value; }); }));
		Items.Add(UI.Slider(DabdabaText::Format(TEXT("Creator.Weight"), FMath::RoundToInt(Look.WeightKg)), Look.WeightKg, 40.f, 130.f, [this](float Value) { Change([Value](FDabdabaAppearance& A) { A.WeightKg = Value; }); }));
		Items.Add(UI.Slider(DabdabaText::Get(TEXT("Creator.Age")), Look.AgeLines, 0.f, 1.f, [this](float Value) { Change([Value](FDabdabaAppearance& A) { A.AgeLines = Value; }); }));
		TArray<UWidget*> Tattoos;
		for (const FDabdabaAppearanceRow& Row : UDabdabaAppearanceLibrary::GetOptions(this, TEXT("tattoo")))
		{
			const FName Id(*Row.Id);
			Tattoos.Add(UI.Button(FText::FromString(Row.DisplayName), [this, Id]() { Change([Id](FDabdabaAppearance& A) { if (A.Tattoos.Remove(Id) == 0) { A.Tattoos.Add(Id); } }); },
				Look.Tattoos.Contains(Id) ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline, 40.f));
		}
		Items.Add(UI.Small(DabdabaText::Get(TEXT("Creator.Tattoos"))));
		Items.Add(UI.Wrap(Tattoos, 6.f));
		break;
	}
	case EDabdabaCreatorTab::Face:
	{
		TArray<UWidget*> Presets;
		for (const FDabdabaAppearanceRow& Row : UDabdabaAppearanceLibrary::GetOptions(this, TEXT("face_preset")))
		{
			const int32 Index = Row.Index;
			Presets.Add(UI.Sized(UI.Button(FText::AsNumber(Index + 1), [this, Index]() { Change([Index](FDabdabaAppearance& A) { A.FacePreset = Index; }); }, Index == Look.FacePreset ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline, 40.f), 50.f));
		}
		Items.Add(UI.Small(DabdabaText::Get(TEXT("Creator.FacePreset"))));
		Items.Add(UI.Wrap(Presets, 6.f));
		const TArray<FName> Sliders = UDabdabaAppearanceLibrary::GetFaceSliderNames(this);
		for (int32 Index = 0; Index < Sliders.Num(); ++Index)
		{
			const float Value = Look.FaceSliders.IsValidIndex(Index) ? Look.FaceSliders[Index] : 0.f;
			Items.Add(UI.Slider(FText::FromString(FName::NameToDisplayString(Sliders[Index].ToString().Replace(TEXT("_"), TEXT(" ")), false)), Value, -1.f, 1.f, [this, Index](float New)
			{
				Change([Index, New](FDabdabaAppearance& A) { if (A.FaceSliders.Num() <= Index) { A.FaceSliders.SetNumZeroed(Index + 1); } A.FaceSliders[Index] = New; });
			}));
		}
		break;
	}
	case EDabdabaCreatorTab::Skin:
	{
		TArray<UWidget*> Tones;
		for (const FDabdabaAppearanceRow& Row : UDabdabaAppearanceLibrary::GetOptions(this, TEXT("skin_tone")))
		{
			const int32 Index = Row.Index;
			const bool bChosen = Index == Look.SkinTone;
			const FLinearColor Colour = UDabdabaAppearanceLibrary::GetOptionColour(Row);
			UWidget* Dot = UI.Canvas(FVector2D(40.0, 40.0), [Colour, bChosen](FDabdabaPainter& P)
			{
				P.Circle(P.Size() * 0.5f, 18.f, Colour);
				if (bChosen)
				{
					P.NextLayer();
					P.Ring(P.Size() * 0.5f, 18.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper), 3.f);
				}
			});
			Tones.Add(UI.Tappable(Dot, [this, Index]() { Change([Index](FDabdabaAppearance& A) { A.SkinTone = Index; }); }, EDabdabaButtonStyle::Bare, FMargin(2.f), 22.f));
		}
		Items.Add(UI.Small(DabdabaText::Format(TEXT("Creator.SkinTone"), Look.SkinTone + 1)));
		Items.Add(UI.Wrap(Tones, 0.f));
		TArray<FText> Types;
		for (const FDabdabaAppearanceRow& Row : UDabdabaAppearanceLibrary::GetOptions(this, TEXT("body_type")))
		{
			Types.Add(FText::FromString(Row.DisplayName));
		}
		Items.Add(UI.Choice(DabdabaText::Get(TEXT("Creator.BodyType")), Types, Look.BodyType, [this](int32 Index) { Change([Index](FDabdabaAppearance& A) { A.BodyType = Index; }); }));
		break;
	}
	case EDabdabaCreatorTab::Hair:
		Items.Add(BuildPicker(UI, TEXT("hair"), DabdabaText::Get(TEXT("Creator.Hair")), Look.Hair, [this](FName Id) { Change([Id](FDabdabaAppearance& A) { A.Hair = Id; }); }));
		Items.Add(BuildPicker(UI, TEXT("hair_colour"), DabdabaText::Get(TEXT("Creator.HairColour")), Look.HairColour, [this](FName Id) { Change([Id](FDabdabaAppearance& A) { A.HairColour = Id; }); }));
		Items.Add(BuildPicker(UI, TEXT("facial_hair"), DabdabaText::Get(TEXT("Creator.FacialHair")), Look.FacialHair, [this](FName Id) { Change([Id](FDabdabaAppearance& A) { A.FacialHair = Id; }); }));
		break;
	case EDabdabaCreatorTab::Clothes:
	{
		// Only starter clothes here; everything else is bought or earned in the city.
		TArray<UWidget*> Clothes;
		for (const FDabdabaAppearanceRow& Row : UDabdabaAppearanceLibrary::GetOptions(this, TEXT("clothing")))
		{
			EDabdabaClothingSlot WornOn;
			if (!Row.bStarter || !UDabdabaWardrobeApp::SlotFromId(Row.Slot, WornOn))
			{
				continue;
			}
			const FName Id(*Row.Id);
			Clothes.Add(UI.Button(FText::FromString(Row.DisplayName), [this, Id, WornOn]() { Change([Id, WornOn](FDabdabaAppearance& A) { A.SetClothing(WornOn, Id); }); },
				Look.GetClothing(WornOn) == Id ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline, 40.f));
		}
		Items.Add(UI.Small(DabdabaText::Get(TEXT("Creator.Clothes"))));
		Items.Add(UI.Wrap(Clothes, 6.f));
		break;
	}
	case EDabdabaCreatorTab::Family:
		Items.Add(UI.Para(DabdabaText::Get(TEXT("Creator.MarkAbout")), EDabdabaUIColour::Faint));
		Items.Add(BuildPicker(UI, TEXT("mark_shape"), DabdabaText::Get(TEXT("Creator.MarkShape")), Look.MarkShape, [this](FName Id) { Change([Id](FDabdabaAppearance& A) { A.MarkShape = Id; }); }));
		Items.Add(BuildPicker(UI, TEXT("mark_site"), DabdabaText::Get(TEXT("Creator.MarkSite")), Look.MarkSite, [this](FName Id) { Change([Id](FDabdabaAppearance& A) { A.MarkSite = Id; }); }));
		Items.Add(BuildPicker(UI, TEXT("voice"), DabdabaText::Get(TEXT("Creator.Voice")), Look.Voice, [this](FName Id) { Change([Id](FDabdabaAppearance& A) { A.Voice = Id; }); }));
		break;
	}
	return MainScroll(UI, UI.Column(Items));
}

UWidget* UDabdabaCreatorScreen::Build(const FDabdabaUI& UI)
{
	static const TCHAR* const TabKeys[] = { TEXT("Creator.Tab.Body"), TEXT("Creator.Tab.Face"), TEXT("Creator.Tab.Skin"), TEXT("Creator.Tab.Hair"), TEXT("Creator.Tab.Clothes"), TEXT("Creator.Tab.Family") };
	TArray<FDabdabaItem> Tabs;
	Tabs.Add(UI.Section(DabdabaText::Get(TEXT("Creator.Title"))));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TabKeys); ++Index)
	{
		const EDabdabaCreatorTab Each = static_cast<EDabdabaCreatorTab>(Index);
		Tabs.Add(UI.Button(DabdabaText::Get(TabKeys[Index]), [this, Each]() { Tab = Each; Redraw(); }, Each == Tab ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
	}
	Tabs.Add(FDabdabaItem(UI.Space(0.f), 1.f));
	Tabs.Add(UI.Button(DabdabaText::Get(TEXT("Common.Back")), [this]() { Close(); }, EDabdabaButtonStyle::Bare));

	UWidget* Figure = nullptr;
	if (Preview && Preview->GetPicture())
	{
		UBorder* Frame = UI.Box(nullptr, EDabdabaUIColour::PictureSlot, 12.f, FMargin(0.f));
		FSlateBrush Brush;
		Brush.SetResourceObject(Preview->GetPicture());
		Frame->SetBrush(Brush);
		Figure = Frame;
	}
	else
	{
		Figure = UI.Box(UI.Para(DabdabaText::Format(TEXT("Creator.NoPreview"), Look.SkinTone + 1), EDabdabaUIColour::Faint), EDabdabaUIColour::PictureSlot, 12.f, FMargin(16.f));
	}
	UWidget* Middle = UI.Column({
		FDabdabaItem(UI.Sized(Figure, 240.f), 1.f, HAlign_Center),
		FDabdabaItem(UI.Row({
			UI.Button(DabdabaText::Get(TEXT("Creator.TurnLeft")), [this]() { if (Preview) { Preview->Turn(-30.f); } }),
			UI.Button(DabdabaText::Get(TEXT("Creator.TurnRight")), [this]() { if (Preview) { Preview->Turn(30.f); } }) }), 0.f, HAlign_Center) });

	const auto NameBox = [this, &UI](const TCHAR* Hint, FString& Target)
	{
		return UI.Input(DabdabaText::Get(Hint), Target, [this, &Target](const FString& Value)
		{
			Target = Value;
			NameEditedAt = FPlatformTime::Seconds();
			RefreshName();
		}, 16);
	};
	// Both strings are members of this screen, so the references outlive the boxes.
	UWidget* Names = UI.Row({ FDabdabaItem(NameBox(TEXT("Creator.FirstName"), FirstName), 1.f), FDabdabaItem(NameBox(TEXT("Creator.FamilyName"), FamilyName), 1.f) }, 6.f);
	NameNoteText = UI.Small(NameNote);
	ArriveButton = UI.Button(DabdabaText::Get(TEXT("Creator.Arrive")), [this]() { Create(); }, EDabdabaButtonStyle::Primary);
	RefreshName();
	UWidget* Right = UI.Column({
		UI.Heading(DabdabaText::Get(TabKeys[static_cast<int32>(Tab)]), 28.f),
		FDabdabaItem(BuildOptions(UI), 1.f),
		UI.Small(DabdabaText::Get(TEXT("Creator.Name"))),
		Names,
		NameNoteText.Get(),
		StatusLine(UI),
		ArriveButton.Get() }, 6.f);

	return UI.Row({
		UI.Sized(UI.Box(UI.Column(Tabs, 6.f), EDabdabaUIColour::Ink, 0.f, FMargin(12.f, 14.f)), 150.f),
		FDabdabaItem(UI.Box(Middle, EDabdabaUIColour::Clear, 0.f, FMargin(12.f)), 1.f),
		UI.Sized(UI.Box(Right, EDabdabaUIColour::Ink, 0.f, FMargin(16.f, 12.f)), 320.f) }, 0.f);
}
