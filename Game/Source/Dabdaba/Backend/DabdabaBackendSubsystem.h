// Copyright DABDABA. All rights reserved.
//
// Client-side backend: Nakama session, login flow, client RPCs and realtime chat (CONTRACTS section 9, PLAN M1.2/M1.3).
// The age gate and DPDP consent screens belong to WS-G's UI: they watch OnLoginStateChanged and call SubmitAgeGate /
// SubmitConsent. Nothing here decides money or items; Nakama does.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaBackendSubsystem.generated.h"

class FDabdabaNakamaClient;
class FDabdabaNakamaSocket;

/** Persisted on the device: a random install id (not a hardware id) and the refresh token for silent sign-in. */
UCLASS()
class DABDABA_API UDabdabaBackendSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FString InstallId;

	UPROPERTY()
	FString RefreshToken;

	/** "device" or "google": how the stored session was created, to resume the same way. */
	UPROPERTY()
	FString AuthMethod;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaSessionChanged, bool, bSignedIn);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaLoginStateChanged, EDabdabaLoginState, NewState, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaProfileChanged, const FDabdabaAccountProfile&, Profile);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaChatMessageReceived, const FDabdabaChatMessage&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaSocketStateEvent, EDabdabaSocketState, State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaChannelJoinedEvent, bool, bOk, const FString&, Target, const FString&, ChannelIdOrReason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaCharactersListed, bool, bOk, const TArray<FDabdabaCharacterSummary>&, Characters);

UCLASS()
class DABDABA_API UDabdabaBackendSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Contract surface -------------------------------------------------------------------------------------------

	/** Calls a client RPC with the user session, refreshing the session first when needed (CONTRACTS section 9). */
	void CallRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FDabdabaRpcComplete OnComplete);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Backend")
	FDabdabaSessionChanged OnSessionChanged;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend")
	bool IsSignedIn() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend")
	const FDabdabaNakamaSession& GetSession() const { return Session; }

	/** Session token for the city server join URL (?nk=...). Empty when signed out. */
	const FString& GetSessionToken() const { return Session.Token; }

	// --- Login flow --------------------------------------------------------------------------------------------------

	/** Guest sign-in with this install's random id. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Login")
	void StartGuestLogin();

	/** Google Play Games sign-in: OnlineSubsystemGooglePlay server auth code, then Nakama authenticate/google. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Login")
	void StartGoogleLogin();

	/** Silent sign-in with the stored refresh token. Falls back to SignedOut when there is none or it expired. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Login")
	void TryResumeSession();

	/** Age gate answer (NeedsAgeGate). Year must be between 1900 and this year; Nakama decides adulthood. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Login")
	bool SubmitAgeGate(int32 BirthYear);

	/** DPDP consent answer (NeedsConsent); sends account_bootstrap. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Login")
	void SubmitConsent(const FString& ConsentVersion, bool bAnalytics, bool bCrashReports, bool bPersonalisedAds);

	/** Logs out on the server, forgets the stored refresh token and closes the socket. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Login")
	void SignOut();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend|Login")
	EDabdabaLoginState GetLoginState() const { return LoginState; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend|Login")
	const FString& GetLastLoginError() const { return LastLoginError; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend")
	const FDabdabaAccountProfile& GetProfile() const { return Profile; }

	/** Re-reads account_get_profile (after settings changes or a daily-limit update). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend")
	void RefreshProfile();

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Backend|Login")
	FDabdabaLoginStateChanged OnLoginStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Backend")
	FDabdabaProfileChanged OnProfileChanged;

	// --- Characters --------------------------------------------------------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Characters")
	void ListCharacters();

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Backend|Characters")
	FDabdabaCharactersListed OnCharactersListed;

	/**
	 * Permanent death, only by the player's own choice (Game design, "Death"). The player must type the character's
	 * name exactly; the UI shows what will be lost first. Sends character_delete {character_id, permanent_death:true}.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Characters")
	bool RequestPermanentDeath(const FString& CharacterId, const FString& CharacterName, const FString& TypedConfirmation, FDabdabaRpcCompleteDynamic OnComplete);

	// --- Blueprint RPC ---------------------------------------------------------------------------------------------

	/** Client RPC with a JSON object payload, for Blueprint screens. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend", meta = (AutoCreateRefTerm = "OnComplete"))
	void CallRpcJson(const FString& RpcId, const FString& PayloadJson, const FDabdabaRpcCompleteDynamic& OnComplete);

	// --- Realtime chat -----------------------------------------------------------------------------------------------

	/** Opens the realtime socket (done automatically on Ready). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Chat")
	void ConnectRealtime();

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Chat")
	void JoinChatChannel(const FString& Target, EDabdabaChatChannelType Type, bool bPersistence = true);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Chat")
	void LeaveChatChannel(const FString& ChannelId);

	/** Sends {"text": Text}; the server filter may reject it. Returns false if the socket is not connected. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Backend|Chat")
	bool SendChatMessage(const FString& ChannelId, const FString& Text);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend|Chat")
	EDabdabaSocketState GetSocketState() const;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Backend|Chat")
	FDabdabaChatMessageReceived OnChatMessage;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Backend|Chat")
	FDabdabaSocketStateEvent OnSocketStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Backend|Chat")
	FDabdabaChannelJoinedEvent OnChannelJoined;

	/** True for reasons that mean "this account has no profile yet" (go to the age gate). Public for tests. */
	static bool IsMissingProfileReason(const FString& Reason);

private:
	struct FQueuedRpc
	{
		FString RpcId;
		FString PayloadJson;
		FDabdabaRpcComplete OnComplete;
		bool bRetriedAfterRefresh = false;
	};

	void SetLoginState(EDabdabaLoginState NewState, const FString& Reason = FString());
	void HandleAuthenticated(bool bOk, const FDabdabaNakamaSession& NewSession, const FString& Reason, const FString& Method);
	void FetchProfileAfterAuth();
	void SetSession(const FDabdabaNakamaSession& NewSession);
	void ClearSession();
	void EnsureFreshSession(TFunction<void(bool)> Then);
	void SendQueued(FQueuedRpc&& Call);
	void LoadSave();
	void PersistSave();
	int64 NowUnix() const;

	TSharedPtr<FDabdabaNakamaClient> Client;
	TSharedPtr<FDabdabaNakamaSocket> Socket;
	FDabdabaNakamaSession Session;
	FDabdabaAccountProfile Profile;
	EDabdabaLoginState LoginState = EDabdabaLoginState::SignedOut;
	FString LastLoginError;
	int32 PendingBirthYear = 0;
	FString AuthMethod;

	bool bRefreshInFlight = false;
	TArray<TFunction<void(bool)>> RefreshWaiters;

	UPROPERTY(Transient)
	TObjectPtr<UDabdabaBackendSaveGame> SaveData;

	FDelegateHandle GoogleLoginHandle;

	static constexpr int64 RefreshMarginSeconds = 60;
};
