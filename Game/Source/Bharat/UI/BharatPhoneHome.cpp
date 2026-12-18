// See BharatPhoneHome.h.

#include "UI/BharatPhoneHome.h"

#include "Components/Image.h"
#include "Core/BharatTimeSubsystem.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Net/BharatPlayerController.h"
#include "Phone/BharatPhoneComponent.h"
#include "UI/BharatUIManager.h"

const TArray<UBharatPhoneHome::FTile>& UBharatPhoneHome::Tiles()
{
	using C = EBharatUIColour;
	static const TArray<FTile> All = {
		{ BharatPhoneApps::Map, C::Teal, C::Ink }, { BharatPhoneApps::Jobs, C::Saffron, C::Ink }, { BharatPhoneApps::Bank, C::Paper, C::Ink },
		{ BharatPhoneApps::Messages, C::PoliceBlue, C::Paper }, { BharatPhoneApps::Contacts, C::Line, C::Paper }, { BharatPhoneApps::Chirp, C::Siren, C::Ink },
		{ BharatPhoneApps::Taxi, C::Saffron, C::Ink }, { BharatPhoneApps::Food, C::Teal, C::Ink }, { BharatPhoneApps::Health, C::Siren, C::Ink },
		{ BharatPhoneApps::Kaagaz, C::Saffron, C::Ink }, { BharatPhoneApps::Faction, C::Line, C::Paper }, { BharatPhoneApps::History, C::Gold, C::Ink },
		{ BharatPhoneApps::Wardrobe, C::Violet, C::Paper }, { BharatPhoneApps::Store, C::Gold, C::Ink }, { BharatPhoneApps::Camera, C::Line, C::Paper },
		{ BharatPhoneApps::Settings, C::Line, C::Paper } };
	return All;
}

void UBharatPhoneHome::OnShown()
{
	if (UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>())
	{
		Economy->RefreshWallet();
	}
}

UTexture2D* UBharatPhoneHome::LoadWallpaper() const
{
	const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
	const FName Id = Phone ? Phone->GetWallpaper() : NAME_None;
	const FString Package = TEXT("/Game/UI/Wallpapers/T_") + Id.ToString();
	return !Id.IsNone() && FPackageName::DoesPackageExist(Package) ? LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".T_") + Id.ToString())) : nullptr;
}

UWidget* UBharatPhoneHome::BuildPhone(const FBharatUI& UI)
{
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
	auto Open = [this](FName App)
	{
		return [this, App]()
		{
			if (UBharatUIManager* Manager = GetManager())
			{
				Manager->OpenApp(App, FString());
			}
		};
	};
	Clock = UI.Small(FText::GetEmpty(), EBharatUIColour::Paper, true);
	TArray<FBharatItem> Rows = { UI.Row({ FBharatItem(Clock.Get(), 1.f), FBharatItem(UI.Icon(EBharatShape::Phone, EBharatUIColour::Muted, 12.f), 0.f, HAlign_Right, VAlign_Center) }) };
	ShownBank = Economy ? Economy->GetWallet().Bank : 0;
	Rows.Add(UI.Tappable(UI.Column({
		UI.Heading(BharatText::Rupees(ShownBank), 22.f),
		UI.Small(BharatText::Format(TEXT("Phone.Balance"), BharatText::Gold(Economy ? Economy->GetWallet().Gold : 0)), EBharatUIColour::Paper) }, 0.f), Open(BharatPhoneApps::Bank), EBharatButtonStyle::Selected, FMargin(10.f, 6.f), 12.f));

	TArray<FBharatItem> Grid;
	const TArray<FTile>& All = Tiles();
	for (int32 First = 0; First < All.Num(); First += 3)
	{
		TArray<FBharatItem> Line;
		for (int32 Index = First; Index < First + 3; ++Index)
		{
			if (!All.IsValidIndex(Index))
			{
				Line.Add(FBharatItem(UI.Space(1.f), 1.f));
				continue;
			}
			const FTile& Tile = All[Index];
			const int32 Unread = Phone ? Phone->GetUnreadCount(Tile.App) : 0;
			const FString Key = TEXT("Phone.App.") + Tile.App.ToString();
			UWidget* Letter = UI.Box(UI.Stack({ FBharatItem(UI.Text(BharatText::Get(Key + TEXT(".Short")), 15.f, Tile.Ink, true), 0.f, HAlign_Center, VAlign_Center) }), Tile.Fill, 10.f, FMargin(0.f));
			TArray<FBharatItem> Stack = { FBharatItem(UI.Sized(Letter, 36.f, 36.f), 0.f, HAlign_Center, VAlign_Center) };
			if (Unread > 0)
			{
				Stack.Add(FBharatItem(UI.Box(UI.Small(FText::AsNumber(FMath::Min(Unread, 99)), EBharatUIColour::Ink, true), EBharatUIColour::Saffron, 8.f, FMargin(5.f, 0.f)), 0.f, HAlign_Right, VAlign_Top));
			}
			// The name is under every tile, so nobody has to learn the letters.
			Line.Add(FBharatItem(UI.Tappable(UI.Column({ UI.Stack(Stack), FBharatItem(UI.Small(BharatText::Get(Key), EBharatUIColour::Paper), 0.f, HAlign_Center) }, 2.f), Open(Tile.App), EBharatButtonStyle::Bare, FMargin(0.f, 3.f)), 1.f));
		}
		Grid.Add(UI.Row(Line, 2.f));
	}
	Rows.Add(FBharatItem(MainScroll(UI, UI.Column(Grid, 4.f)), 1.f));

	const TArray<FBharatPhoneNotificationEntry> History = Phone ? Phone->GetHistory() : TArray<FBharatPhoneNotificationEntry>();
	ShownUnread = Phone ? Phone->GetUnreadCount(NAME_None) : 0;
	if (History.Num() > 0)
	{
		const FBharatPhoneNotificationEntry* Newest = &History[0];
		for (const FBharatPhoneNotificationEntry& Entry : History)
		{
			Newest = Entry.Id > Newest->Id ? &Entry : Newest;
		}
		const int32 Id = Newest->Id;
		Rows.Add(UI.Tappable(UI.Column({ UI.Section(Newest->Notification.Title, EBharatUIColour::Teal), UI.Small(Newest->Notification.Body, EBharatUIColour::Paper) }, 1.f), [this, Id]()
		{
			if (UBharatPhoneComponent* Each = UBharatPhoneComponent::Get(GetOwningPlayer()))
			{
				Each->OpenNotification(Id);
			}
		}, EBharatButtonStyle::Row, FMargin(10.f, 6.f), 10.f));
	}
	UWidget* Content = UI.Column(Rows, 6.f);
	if (UTexture2D* Wallpaper = LoadWallpaper())
	{
		UImage* Picture = UI.Make<UImage>();
		Picture->SetBrushFromTexture(Wallpaper);
		// Dimmed, so the names of the apps stay readable on any picture.
		Picture->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.35f));
		Content = UI.Stack({ Picture, Content });
	}
	return UI.Box(Content, EBharatUIColour::PhoneBody, 28.f, FMargin(12.f, 12.f), EBharatUIColour::Line, 3.f);
}

UWidget* UBharatPhoneHome::Build(const FBharatUI& UI)
{
	UCanvasPanel* Panel = UI.Panel();
	// Tapping anywhere outside the phone puts it away.
	UBharatButton* Outside = UI.Tappable(UI.Box(nullptr, EBharatUIColour::HudShade, 0.f), [this]() { Close(); }, EBharatButtonStyle::Bare, FMargin(0.f), 0.f);
	FBharatUI::PlaceFull(Panel, Outside, 0);
	UWidget* Words = UI.Sized(UI.Column({
		UI.Section(BharatText::Get(TEXT("Phone.Kicker"))),
		UI.Heading(BharatText::Get(TEXT("Phone.Headline")), 40.f),
		UI.Para(BharatText::Get(TEXT("Phone.Help"))) }, 8.f), 260.f);
	Words->SetVisibility(ESlateVisibility::HitTestInvisible);
	FBharatUI::Place(Panel, Words, FVector2D(0, 0.5), FVector2D(0, 0.5), FVector2D(60, 0), FVector2D::ZeroVector, 1);
	FBharatUI::Place(Panel, BuildPhone(UI), FVector2D(1, 0.5), FVector2D(1, 0.5), FVector2D(-70, 0), FVector2D(232, 366), 2);
	Poll();
	return Panel;
}

void UBharatPhoneHome::Poll()
{
	const UWorld* World = GetWorld();
	const UBharatTimeSubsystem* Time = World && World->IsGameWorld() ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	if (Clock && Time)
	{
		const FBharatGameTime Now = Time->GetGameTime();
		Clock->SetText(FText::FromString(FString::Printf(TEXT("%02d:%02d"), Now.Hour, Now.Minute)));
	}
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
	if ((Economy && Economy->GetWallet().Bank != ShownBank) || (Phone && Phone->GetUnreadCount(NAME_None) != ShownUnread))
	{
		Redraw();
	}
}
