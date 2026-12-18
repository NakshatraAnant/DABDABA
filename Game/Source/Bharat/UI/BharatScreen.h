// Base classes of every screen: building in code, redraw, server calls, confirmation and status text.

#pragma once

#include "Backend/BharatBackendTypes.h"
#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "UI/BharatText.h"
#include "UI/BharatWidgets.h"
#include "BharatScreen.generated.h"

class ABharatCharacter;
class ABharatPlayerController;
class ABharatPlayerState;
class FJsonObject;
class UBharatUIManager;

UCLASS(Abstract)
class BHARAT_API UBharatScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Rebuilds the content on the next frame. Several calls in one frame cost one rebuild. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void Redraw() { bDirty = true; }

	/** Rebuilds now; used when the widget is created and by tests. */
	void RedrawNow();

	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void Close();

	/** An id passed by whatever opened the screen, such as a history session or a player. */
	void SetArgument(const FString& InArgument) { Argument = InArgument; }
	const FString& GetArgument() const { return Argument; }

	/** True when the screen takes touches from the game below it. */
	virtual bool IsModal() const { return true; }

	/** True for the phone and its apps: holding them while driving is an offence the server watches for. */
	virtual bool IsPhoneScreen() const { return false; }
	virtual void OnShown() {}
	virtual void OnClosed() {}

	UBharatUIManager* GetManager() const;

	template <typename T>
	T* Sub() const
	{
		const UGameInstance* Game = GetGameInstance();
		return Game ? Game->GetSubsystem<T>() : nullptr;
	}

	ABharatPlayerController* GetBharatController() const;
	ABharatPlayerState* GetBharatPlayerState() const;
	ABharatCharacter* GetBharatCharacter() const;
	FString GetCharacterId() const;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Builds the whole content. Must cope with no player, world or server. */
	virtual UWidget* Build(const FBharatUI& UI) { return UI.Space(0.f); }
	/** Called four times a second while shown (D-612). */
	virtual void Poll() {}
	virtual EBharatUIColour GetBackground() const { return EBharatUIColour::Ink; }
	/** Content inside the safe area of a phone with a camera cut-out. */
	virtual bool UsesSafeArea() const { return true; }

	/** A scroll box that keeps its place when the screen redraws. One per screen. */
	UScrollBox* MainScroll(const FBharatUI& UI, UWidget* Content);

	/** Calls a Nakama RPC. The result never arrives after the screen has gone. Failures become the status text. */
	void CallRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, TFunction<void(const FJsonObject&)> OnOk);
	/** A payload that already holds character_id. */
	TSharedRef<FJsonObject> CharacterPayload() const;
	/** Adds a fresh idempotency key, which every money call needs. */
	static void AddKey(const TSharedRef<FJsonObject>& Payload);

	void SetStatus(const FText& Text, bool bError);
	UWidget* StatusLine(const FBharatUI& UI) const;

	/** Asks before spending, deleting or blocking. */
	void Confirm(const FText& Title, const FText& Body, const FText& Yes, TFunction<void()> OnYes);

	FString Argument;
	int32 Pending = 0;

private:
	bool IsTyping() const;
	UWidget* BuildConfirm(const FBharatUI& UI);

	UPROPERTY() TObjectPtr<class UBorder> Root;
	UPROPERTY() TObjectPtr<UScrollBox> KeptScroll;

	bool bDirty = false;
	float PollClock = 0.f;
	FText Status;
	bool bStatusError = false;

	bool bConfirming = false;
	FText ConfirmTitle;
	FText ConfirmBody;
	FText ConfirmYes;
	TFunction<void()> ConfirmAction;
};

/** A phone app that fills the screen: title, a line of help, a close button, then its own content. */
UCLASS(Abstract)
class BHARAT_API UBharatAppScreen : public UBharatScreen
{
	GENERATED_BODY()

public:
	virtual bool IsPhoneScreen() const override { return GoesBackToPhone(); }

protected:
	virtual UWidget* Build(const FBharatUI& UI) override final;
	virtual UWidget* BuildApp(const FBharatUI& UI) { return UI.Space(0.f); }
	/** Extra widgets between the title and the close button. */
	virtual UWidget* BuildHeader(const FBharatUI&) { return nullptr; }
	/** String keys are App.<Name>.Title and App.<Name>.Help. */
	virtual FName GetAppName() const { return NAME_None; }
	/** Apps go back to the phone's home screen; other pages only close. */
	virtual bool GoesBackToPhone() const { return true; }
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::Panel; }
};
