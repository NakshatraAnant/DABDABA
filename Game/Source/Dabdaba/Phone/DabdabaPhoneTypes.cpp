// Copyright DABDABA. All rights reserved.

#include "Phone/DabdabaPhoneTypes.h"

DEFINE_LOG_CATEGORY(LogDabdabaPhone);

const TArray<FName>& DabdabaPhoneApps::All()
{
	static const TArray<FName> Apps = {Map, Jobs, Bank, Messages, Contacts, Chirp, Camera, Store, Faction, Kaagaz, Health, Settings, Taxi, Food, History, Wardrobe, Bahi};
	return Apps;
}

FName DabdabaPhoneApps::Resolve(FName App)
{
	if (All().Contains(App))
	{
		return App;
	}
	static const TMap<FName, FName> Aliases = {
		{TEXT("police"), Kaagaz}, {TEXT("law"), Kaagaz}, {TEXT("challan"), Kaagaz}, {TEXT("documents"), Kaagaz}, {TEXT("rto"), Kaagaz},
		{TEXT("job"), Jobs}, {TEXT("work"), Jobs}, {TEXT("wallet"), Bank}, {TEXT("economy"), Bank}, {TEXT("property"), Bank},
		{TEXT("hospital"), Health}, {TEXT("needs"), Health}, {TEXT("phone"), Messages}, {TEXT("events"), Chirp}, {TEXT("news"), Chirp},
		{TEXT("itihaas"), History}, {TEXT("story"), Bahi}, {TEXT("gang"), Faction}};
	const FName* Found = Aliases.Find(App);
	return Found ? *Found : Messages;
}

int32 FDabdabaNotificationQueue::Push(const FDabdabaPhoneNotification& Notification, double NowSeconds, const FString& ActionId)
{
	if (History.Num() > 0)
	{
		const FDabdabaPhoneNotificationEntry& Last = History[0];
		if (NowSeconds - Last.ReceivedSeconds < DuplicateWindowSeconds && Last.Notification.App == Notification.App
			&& Last.Notification.Title.EqualTo(Notification.Title) && Last.Notification.Body.EqualTo(Notification.Body))
		{
			return 0;
		}
	}
	FDabdabaPhoneNotificationEntry Entry;
	Entry.Id = NextId++;
	Entry.Notification = Notification;
	Entry.Notification.App = DabdabaPhoneApps::Resolve(Notification.App);
	Entry.ReceivedSeconds = NowSeconds;
	Entry.ActionId = ActionId;
	History.Insert(Entry, 0);
	if (Notification.Severity == EDabdabaNotificationSeverity::Urgent)
	{
		Waiting.Insert(Entry.Id, 0);
		CurrentBanner = 0;
	}
	else
	{
		Waiting.Add(Entry.Id);
	}
	if (History.Num() > MaxHistory)
	{
		History.SetNum(MaxHistory);
	}
	return Entry.Id;
}

const FDabdabaPhoneNotificationEntry* FDabdabaNotificationQueue::GetBanner(double NowSeconds)
{
	if (CurrentBanner != 0 && NowSeconds - BannerStartedAt >= BannerSeconds)
	{
		CurrentBanner = 0;
	}
	while (CurrentBanner == 0 && Waiting.Num() > 0)
	{
		const int32 Next = Waiting[0];
		Waiting.RemoveAt(0);
		// Entries can fall off the history while they wait.
		if (Find(Next))
		{
			CurrentBanner = Next;
			BannerStartedAt = NowSeconds;
		}
	}
	return CurrentBanner != 0 ? Find(CurrentBanner) : nullptr;
}

void FDabdabaNotificationQueue::DismissBanner()
{
	CurrentBanner = 0;
}

void FDabdabaNotificationQueue::MarkAppRead(FName App)
{
	for (FDabdabaPhoneNotificationEntry& Entry : History)
	{
		Entry.bRead |= Entry.Notification.App == App;
	}
}

int32 FDabdabaNotificationQueue::CountUnread(FName App) const
{
	int32 Count = 0;
	for (const FDabdabaPhoneNotificationEntry& Entry : History)
	{
		Count += !Entry.bRead && (App.IsNone() || Entry.Notification.App == App) ? 1 : 0;
	}
	return Count;
}

const FDabdabaPhoneNotificationEntry* FDabdabaNotificationQueue::Find(int32 Id) const
{
	return History.FindByPredicate([Id](const FDabdabaPhoneNotificationEntry& Entry) { return Entry.Id == Id; });
}
