// Copyright DABDABA. All rights reserved.

#include "Backend/DabdabaBackendJson.h"

#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace DabdabaBackendJson
{
	TSharedPtr<FJsonObject> ParseObject(const FString& Text)
	{
		TSharedPtr<FJsonObject> Object;
		if (Text.IsEmpty())
		{
			return nullptr;
		}
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Object))
		{
			return nullptr;
		}
		return Object;
	}

	FString Write(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	int64 GetInt64(const FJsonObject& Object, const FString& Field, int64 Default)
	{
		const TSharedPtr<FJsonValue> Value = Object.TryGetField(Field);
		if (!Value.IsValid() || Value->IsNull())
		{
			return Default;
		}
		double Number = 0.0;
		if (Value->TryGetNumber(Number))
		{
			return static_cast<int64>(Number);
		}
		// Some backends send big integers as strings.
		FString Text;
		if (Value->TryGetString(Text) && Text.IsNumeric())
		{
			return FCString::Atoi64(*Text);
		}
		return Default;
	}

	FString GetString(const FJsonObject& Object, const FString& Field, const FString& Default)
	{
		FString Out;
		return Object.TryGetStringField(Field, Out) ? Out : Default;
	}

	bool GetBool(const FJsonObject& Object, const FString& Field, bool Default)
	{
		bool Out = Default;
		return Object.TryGetBoolField(Field, Out) ? Out : Default;
	}

	double GetNumber(const FJsonObject& Object, const FString& Field, double Default)
	{
		double Out = Default;
		return Object.TryGetNumberField(Field, Out) ? Out : Default;
	}

	TSharedPtr<FJsonObject> GetObject(const FJsonObject& Object, const FString& Field)
	{
		const TSharedPtr<FJsonObject>* Out = nullptr;
		return Object.TryGetObjectField(Field, Out) && Out ? *Out : nullptr;
	}

	bool ReadTransform(const FJsonObject& Object, FTransform& Out)
	{
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;
		if (!Object.TryGetNumberField(TEXT("x"), X) || !Object.TryGetNumberField(TEXT("y"), Y) || !Object.TryGetNumberField(TEXT("z"), Z))
		{
			return false;
		}
		const double Yaw = GetNumber(Object, TEXT("yaw"));
		Out = FTransform(FRotator(0.0, Yaw, 0.0), FVector(X, Y, Z));
		return true;
	}

	TSharedRef<FJsonObject> WriteTransform(const FTransform& Transform)
	{
		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		const FVector Location = Transform.GetLocation();
		Object->SetNumberField(TEXT("x"), FMath::RoundToDouble(Location.X));
		Object->SetNumberField(TEXT("y"), FMath::RoundToDouble(Location.Y));
		Object->SetNumberField(TEXT("z"), FMath::RoundToDouble(Location.Z));
		Object->SetNumberField(TEXT("yaw"), FMath::RoundToDouble(Transform.Rotator().Yaw));
		return Object;
	}

	EDabdabaFaction ParseFaction(const FString& Id)
	{
		static const TMap<FString, EDabdabaFaction> Map = {
			{TEXT("police"), EDabdabaFaction::Police},
			{TEXT("bichhoo_company"), EDabdabaFaction::BichhooCompany},
			{TEXT("laal_topi"), EDabdabaFaction::LaalTopi},
			{TEXT("sona_syndicate"), EDabdabaFaction::SonaSyndicate},
			{TEXT("medics"), EDabdabaFaction::Medics},
			{TEXT("city_hall"), EDabdabaFaction::CityHall},
			{TEXT("media"), EDabdabaFaction::Media},
		};
		const EDabdabaFaction* Found = Map.Find(Id.ToLower());
		return Found ? *Found : EDabdabaFaction::None;
	}

	FString FactionToId(EDabdabaFaction Faction)
	{
		switch (Faction)
		{
		case EDabdabaFaction::Police: return TEXT("police");
		case EDabdabaFaction::BichhooCompany: return TEXT("bichhoo_company");
		case EDabdabaFaction::LaalTopi: return TEXT("laal_topi");
		case EDabdabaFaction::SonaSyndicate: return TEXT("sona_syndicate");
		case EDabdabaFaction::Medics: return TEXT("medics");
		case EDabdabaFaction::CityHall: return TEXT("city_hall");
		case EDabdabaFaction::Media: return TEXT("media");
		case EDabdabaFaction::None:
		default: return FString();
		}
	}

	EDabdabaLicenceClass ParseLicence(const FString& Id)
	{
		const FString Lower = Id.ToLower();
		if (Lower == TEXT("mcwog")) { return EDabdabaLicenceClass::Mcwog; }
		if (Lower == TEXT("mcwg")) { return EDabdabaLicenceClass::Mcwg; }
		if (Lower == TEXT("auto")) { return EDabdabaLicenceClass::Auto; }
		if (Lower == TEXT("lmv")) { return EDabdabaLicenceClass::Lmv; }
		return EDabdabaLicenceClass::None;
	}

	namespace
	{
		/** Flags may come nested under "flags" or at the top level; nested wins. */
		bool FlagOf(const FJsonObject& Payload, const TSharedPtr<FJsonObject>& Flags, const TCHAR* Name)
		{
			if (Flags.IsValid() && Flags->HasField(Name))
			{
				return GetBool(*Flags, Name);
			}
			return GetBool(Payload, Name);
		}
	}

	FDabdabaSessionValidation ParseSessionValidation(const FJsonObject& Payload)
	{
		FDabdabaSessionValidation Out;
		const TSharedPtr<FJsonObject> Character = GetObject(Payload, TEXT("character"));
		const TSharedPtr<FJsonObject> Flags = GetObject(Payload, TEXT("flags"));

		if (FlagOf(Payload, Flags, TEXT("banned")))
		{
			Out.Reason = TEXT("banned");
			Out.BanReason = Flags.IsValid() ? GetString(*Flags, TEXT("ban_reason")) : GetString(Payload, TEXT("ban_reason"));
			return Out;
		}
		if (!Character.IsValid())
		{
			Out.Reason = TEXT("character_missing");
			return Out;
		}

		FDabdabaPlayerProfile& Profile = Out.Profile;
		Profile.UserId = GetString(Payload, TEXT("user_id"));
		Profile.CharacterId = GetString(*Character, TEXT("id"), GetString(*Character, TEXT("character_id")));
		Profile.CharacterName = GetString(*Character, TEXT("name"));
		Profile.Level = static_cast<int32>(FMath::Clamp<int64>(GetInt64(*Character, TEXT("level"), 1), 1, 100));
		Profile.bVoiceEligible = FlagOf(Payload, Flags, TEXT("voice_eligible"));
		Out.bNewPlayer = FlagOf(Payload, Flags, TEXT("new_player"));
		Profile.bTextMuted = FlagOf(Payload, Flags, TEXT("muted"));
		Profile.bVoiceShadowMuted = FlagOf(Payload, Flags, TEXT("shadow_muted"));
		Profile.bIsModerator = FlagOf(Payload, Flags, TEXT("moderator"));
		Profile.bHasWeaponLicence = GetBool(Payload, TEXT("weapon_licence"));

		if (const TSharedPtr<FJsonObject> Faction = GetObject(Payload, TEXT("faction")))
		{
			Profile.Faction = ParseFaction(GetString(*Faction, TEXT("faction_id")));
			Profile.FactionRank = static_cast<int32>(FMath::Clamp<int64>(GetInt64(*Faction, TEXT("rank")), 0, 10));
		}
		const TArray<TSharedPtr<FJsonValue>>* GuidePlaces = nullptr;
		if (Payload.TryGetArrayField(TEXT("guide_places"), GuidePlaces) && GuidePlaces)
		{
			for (const TSharedPtr<FJsonValue>& Value : *GuidePlaces)
			{
				FString Id;
				if (Value.IsValid() && Value->TryGetString(Id) && !Id.IsEmpty())
				{
					Profile.GuidePlaces.AddUnique(FName(*Id));
				}
			}
		}
		// Nakama sends {status, suspended_until, classes:[{licence_class, kind}]}. A learner's licence counts as held
		// here; whether a job accepts a learner is decided by Nakama.
		if (const TSharedPtr<FJsonObject> LicenceState = GetObject(Payload, TEXT("licences")))
		{
			Profile.bLicenceSuspended = GetString(*LicenceState, TEXT("status"), TEXT("valid")) != TEXT("valid");
			const TArray<TSharedPtr<FJsonValue>>* Classes = nullptr;
			if (LicenceState->TryGetArrayField(TEXT("classes"), Classes) && Classes)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Classes)
				{
					const TSharedPtr<FJsonObject>* Entry = nullptr;
					if (Value.IsValid() && Value->TryGetObject(Entry) && Entry && Entry->IsValid())
					{
						const EDabdabaLicenceClass Licence = ParseLicence(GetString(**Entry, TEXT("licence_class")));
						if (Licence != EDabdabaLicenceClass::None)
						{
							Profile.Licences.AddUnique(Licence);
						}
					}
				}
			}
		}
		Profile.CivicReputation = static_cast<int32>(FMath::Clamp<int64>(GetInt64(*Character, TEXT("civic_rep")), -100, 100));
		Profile.StreetReputation = static_cast<int32>(FMath::Clamp<int64>(GetInt64(*Character, TEXT("street_rep")), -100, 100));

		Out.TotalXp = FMath::Max<int64>(0, GetInt64(*Character, TEXT("xp")));
		Out.Appearance = GetObject(*Character, TEXT("appearance"));
		Out.PlaytimeSeconds = GetInt64(*Character, TEXT("playtime_s"), -1);
		Out.SavedState = GetObject(*Character, TEXT("state"));
		// A character that has never been saved has never been in the city.
		Out.bFirstJoin = !Out.SavedState.IsValid() || Out.SavedState->Values.Num() == 0;
		if (const TSharedPtr<FJsonObject> Home = GetObject(Payload, TEXT("home")))
		{
			Out.HomeId = GetString(*Home, TEXT("flat_id"), GetString(*Home, TEXT("room_id")));
		}
		if (const TSharedPtr<FJsonObject> ReturnTo = GetObject(*Character, TEXT("return_to")))
		{
			Out.bHasReturnTo = ReadTransform(*ReturnTo, Out.ReturnTo);
		}
		const TArray<TSharedPtr<FJsonValue>>* Wardrobe = nullptr;
		Out.bWardrobeKnown = Character->TryGetArrayField(TEXT("wardrobe"), Wardrobe) && Wardrobe;
		if (Out.bWardrobeKnown)
		{
			for (const TSharedPtr<FJsonValue>& Value : *Wardrobe)
			{
				FString Id;
				if (Value.IsValid() && Value->TryGetString(Id) && !Id.IsEmpty())
				{
					Out.Wardrobe.AddUnique(FName(*Id));
				}
			}
		}

		if (Profile.UserId.IsEmpty() || Profile.CharacterId.IsEmpty())
		{
			Out.Reason = TEXT("invalid_session");
			return Out;
		}
		Out.bValid = true;
		return Out;
	}

	bool ParseAccountProfile(const FJsonObject& Payload, FDabdabaAccountProfile& Out)
	{
		const TSharedPtr<FJsonObject> Nested = GetObject(Payload, TEXT("profile"));
		const FJsonObject& Profile = Nested.IsValid() ? *Nested : Payload;
		if (!Profile.HasField(TEXT("user_id")) && !Profile.HasField(TEXT("birth_year")))
		{
			return false;
		}
		FDabdabaAccountProfile Parsed;
		Parsed.UserId = GetString(Profile, TEXT("user_id"));
		Parsed.BirthYear = static_cast<int32>(GetInt64(Profile, TEXT("birth_year")));
		Parsed.bVoiceEligible = GetBool(Profile, TEXT("voice_eligible"));
		Parsed.NewPlayerUntilUnix = GetInt64(Profile, TEXT("new_player_until")) / 1000; // Nakama sends milliseconds
		Parsed.PlaytimeTodaySeconds = static_cast<int32>(GetInt64(Profile, TEXT("playtime_today_s")));
		Parsed.DailyLimitSeconds = static_cast<int32>(GetInt64(Profile, TEXT("daily_limit_s")));
		if (const TSharedPtr<FJsonObject> Consents = GetObject(Profile, TEXT("consents")))
		{
			Parsed.bConsentAnalytics = GetBool(*Consents, TEXT("analytics"));
			Parsed.bConsentCrashReports = GetBool(*Consents, TEXT("crash_reports"));
			Parsed.bConsentPersonalisedAds = GetBool(*Consents, TEXT("personalised_ads"));
		}
		Out = Parsed;
		return true;
	}

	TArray<FDabdabaCharacterSummary> ParseCharacterList(const FJsonObject& Payload)
	{
		TArray<FDabdabaCharacterSummary> Out;
		const TArray<TSharedPtr<FJsonValue>>* Characters = nullptr;
		if (!Payload.TryGetArrayField(TEXT("characters"), Characters) || !Characters)
		{
			return Out;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Characters)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !Object->IsValid())
			{
				continue;
			}
			FDabdabaCharacterSummary Summary;
			Summary.CharacterId = GetString(**Object, TEXT("id"), GetString(**Object, TEXT("character_id")));
			Summary.Name = GetString(**Object, TEXT("name"));
			Summary.ServerId = GetString(**Object, TEXT("server_id"));
			Summary.Slot = static_cast<int32>(GetInt64(**Object, TEXT("slot")));
			Summary.Level = static_cast<int32>(GetInt64(**Object, TEXT("level"), 1));
			if (!Summary.CharacterId.IsEmpty())
			{
				Out.Add(Summary);
			}
		}
		return Out;
	}

	FString ExtractErrorReason(int32 HttpStatus, const FString& Body)
	{
		if (const TSharedPtr<FJsonObject> Error = ParseObject(Body))
		{
			FString Message = GetString(*Error, TEXT("message"), GetString(*Error, TEXT("error")));
			Message.TrimStartAndEndInline();
			if (const TSharedPtr<FJsonObject> Inner = ParseObject(Message))
			{
				const FString Reason = GetString(*Inner, TEXT("reason"));
				if (!Reason.IsEmpty())
				{
					return Reason;
				}
			}
			const FString Reason = GetString(*Error, TEXT("reason"));
			if (!Reason.IsEmpty())
			{
				return Reason;
			}
			if (!Message.IsEmpty())
			{
				return Message;
			}
		}
		switch (HttpStatus)
		{
		case 400: return TEXT("bad_request");
		case 401: return TEXT("unauthenticated");
		case 403: return TEXT("forbidden");
		case 404: return TEXT("not_found");
		case 409: return TEXT("conflict");
		case 429: return TEXT("rate_limited");
		default: return HttpStatus >= 500 ? TEXT("server_error") : FString::Printf(TEXT("http_%d"), HttpStatus);
		}
	}

	FDabdabaRpcResult ParseRpcResponse(bool bConnected, int32 HttpStatus, const FString& Body)
	{
		FDabdabaRpcResult Result;
		Result.HttpStatus = HttpStatus;
		if (!bConnected || HttpStatus == 0)
		{
			Result.Reason = TEXT("no_connection");
			return Result;
		}
		if (HttpStatus < 200 || HttpStatus >= 300)
		{
			Result.Reason = ExtractErrorReason(HttpStatus, Body);
			return Result;
		}
		FString Trimmed = Body;
		Trimmed.TrimStartAndEndInline();
		if (Trimmed.IsEmpty())
		{
			// An RPC may legitimately return nothing ({} in CONTRACTS); treat it as an empty object.
			Result.bOk = true;
			Result.Payload = MakeShared<FJsonObject>();
			return Result;
		}
		TSharedPtr<FJsonObject> Object = ParseObject(Trimmed);
		// Without ?unwrap Nakama wraps the payload: {"id":"rpc_id","payload":"<json text>"}.
		if (Object.IsValid() && Object->HasTypedField<EJson::String>(TEXT("payload")) && Object->HasField(TEXT("id")))
		{
			Object = ParseObject(GetString(*Object, TEXT("payload")));
			if (!Object.IsValid())
			{
				Object = MakeShared<FJsonObject>();
			}
		}
		if (!Object.IsValid())
		{
			Result.Reason = TEXT("bad_response");
			return Result;
		}
		Result.bOk = true;
		Result.Payload = Object;
		return Result;
	}

	bool ParseChatMessage(const FJsonObject& Message, FDabdabaChatMessage& Out)
	{
		FDabdabaChatMessage Parsed;
		Parsed.ChannelId = GetString(Message, TEXT("channel_id"));
		Parsed.MessageId = GetString(Message, TEXT("message_id"));
		Parsed.SenderId = GetString(Message, TEXT("sender_id"));
		Parsed.SenderName = GetString(Message, TEXT("username"));
		Parsed.ContentJson = GetString(Message, TEXT("content"));
		if (const TSharedPtr<FJsonObject> Content = ParseObject(Parsed.ContentJson))
		{
			Parsed.Text = GetString(*Content, TEXT("text"));
		}
		FDateTime Created;
		if (FDateTime::ParseIso8601(*GetString(Message, TEXT("create_time")), Created))
		{
			Parsed.CreatedAtUnix = Created.ToUnixTimestamp();
		}
		if (Parsed.ChannelId.IsEmpty())
		{
			return false;
		}
		Out = Parsed;
		return true;
	}
}
