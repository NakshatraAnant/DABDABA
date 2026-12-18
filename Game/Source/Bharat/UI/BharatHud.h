// The HUD on foot and on the road, and the layout players can move and resize (design/mockups/Main.dc.html).

#pragma once

#include "Character/BharatCharacterTypes.h"
#include "CoreMinimal.h"
#include "History/BharatHistoryTypes.h"
#include "UI/BharatScreen.h"
#include "Vehicles/BharatVehicleDocumentsComponent.h"
#include "BharatHud.generated.h"

class ABharatVehiclePawn;
class ABharatVendorCart;
class UBharatHistoryPlayerComponent;
class UBharatMapSubsystem;
struct FBharatClientPrefs;

/** One control on the HUD: where its centre sits, measured from a screen corner. */
struct BHARAT_API FBharatHudControl
{
	FName Id;
	FVector2D Anchor = FVector2D(1.0, 1.0);
	FVector2D Centre = FVector2D::ZeroVector;
	float Size = 60.f;

	/** The controls for one mode after the player's moves, swaps, size and left-handed choice. */
	static TArray<FBharatHudControl> Layout(bool bVehicle, const FBharatClientPrefs& Prefs);
	static const TArray<FBharatHudControl>& Defaults(bool bVehicle);
};

/** Thumb stick maths, apart from any widget so it can be tested. */
struct BHARAT_API FBharatStick
{
	static constexpr float Radius = 58.f;
	static constexpr float DeadZone = 0.12f;

	/** -1..1 on both axes, up is +Y. Nothing inside the dead zone, and never longer than 1. */
	static FVector2D Read(const FVector2f& Start, const FVector2f& Now);
};

UCLASS()
class BHARAT_API UBharatHud : public UBharatScreen
{
	GENERATED_BODY()

public:
	virtual bool IsModal() const override { return false; }
	virtual void OnShown() override;
	virtual void OnClosed() override;

	/** Shows a word and an arrow for a sound, when visual sound cues are on. Called by sound code and Blueprints. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void AddSoundCue(const FText& Label, const FVector& Location);

	/** The worst thing wrong with the body, as a short label, with its part. */
	static FText DescribeInjury(const TArray<FBharatBodyPartState>& Parts, EBharatBodyPart& OutPart);
	static FText PartName(EBharatBodyPart Part);
	/** Draws the six body parts. Hurt parts are filled; breaks carry a line and bandages a band. */
	static void DrawBody(FBharatPainter& Painter, const TArray<FBharatBodyPartState>& Parts, EBharatUIColour Healthy);

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::Clear; }

private:
	struct FSoundCue
	{
		FText Label;
		FVector Location;
		double Until = 0.0;
	};

	ABharatVehiclePawn* GetDrivenVehicle() const;
	ABharatVehiclePawn* GetVehicle() const;
	AActor* FindInteractable(FText& OutLabel) const;
	void PressContext();
	void PressControl(FName Id, bool bDown);
	void Say(const FText& Words, double Seconds);
	const FBharatClientPrefs& GetPrefs() const;
	void DriveInput(float DeltaSeconds);
	uint32 Signature() const;
	void UpdateTexts();
	void UpdateStrip();
	void UpdateBanner();
	void DrawCues(FBharatPainter& Painter) const;
	void DrawStars(FBharatPainter& Painter) const;
	void BuildThumbAreas(const FBharatUI& UI, UCanvasPanel* Panel);
	void BindHistory();
	/** Opens the screens other systems ask for: heist invites, vendor carts, the licence quiz, custody. */
	void BindActions();
	void Reveal() { RevealUntil = FPlatformTime::Seconds() + 4.0; }
	bool ShowsQuietParts() const;

	UWidget* BuildTopLeft(const FBharatUI& UI);
	UWidget* BuildTopRight(const FBharatUI& UI);
	UWidget* BuildDowned(const FBharatUI& UI);
	UWidget* BuildStrip(const FBharatUI& UI);
	void BuildControls(const FBharatUI& UI, UCanvasPanel* Panel);

	UFUNCTION() void HandlePrefs();
	UFUNCTION() void HandleLine(const FBharatHistoryDialogueLine& Line);
	UFUNCTION() void HandleNotice(const FText& Message);
	UFUNCTION() void HandleHorn(ABharatVehiclePawn* Vehicle);
	UFUNCTION() void HandleHeistInvite(const FText& LeaderName, FName HeistId);
	UFUNCTION() void HandleCartOpened(ABharatVendorCart* Cart, APawn* Customer);
	UFUNCTION() void HandleCourseProgress(int32 NextGate, int32 GateCount, int32 MinorFaults, const FText& LastFault);
	UFUNCTION() void HandleCourseFinished(bool bPassed, const FText& Reason);
	UFUNCTION() void HandlePointUsed(AActor* Point, APawn* User);
	UFUNCTION() void HandleDocuments(const FBharatVehicleDocuments& Documents, const FText& DriverName);
	UFUNCTION() void HandleQuizStarted(const TArray<FName>& QuestionIds, int32 SecondsAllowed);

	UPROPERTY() TObjectPtr<UTextBlock> ZoneText;
	UPROPERTY() TObjectPtr<UTextBlock> TimeText;
	UPROPERTY() TObjectPtr<UTextBlock> MoneyText;
	UPROPERTY() TObjectPtr<UTextBlock> UnreadText;
	UPROPERTY() TObjectPtr<UTextBlock> SpeedText;
	UPROPERTY() TObjectPtr<UTextBlock> GearText;
	UPROPERTY() TObjectPtr<UTextBlock> FuelText;
	UPROPERTY() TObjectPtr<UTextBlock> HelmetText;
	UPROPERTY() TObjectPtr<UTextBlock> PillionText;
	UPROPERTY() TObjectPtr<UTextBlock> InjuryText;
	UPROPERTY() TObjectPtr<UTextBlock> ContextText;
	UPROPERTY() TObjectPtr<UTextBlock> TaskText;
	UPROPERTY() TObjectPtr<UTextBlock> SubtitleText;
	UPROPERTY() TObjectPtr<UTextBlock> AmmoText;
	UPROPERTY() TObjectPtr<UTextBlock> DownedText;
	UPROPERTY() TObjectPtr<UWidget> ContextBox;
	UPROPERTY() TObjectPtr<UWidget> TaskBox;
	UPROPERTY() TObjectPtr<UWidget> SubtitleBox;
	UPROPERTY() TObjectPtr<UWidget> BodyBox;
	UPROPERTY() TObjectPtr<UWidget> InfoBox;
	UPROPERTY() TObjectPtr<UBharatCanvas> MiniMap;
	UPROPERTY() TObjectPtr<UBharatCanvas> Stars;
	UPROPERTY() TObjectPtr<UBharatCanvas> Stick;
	UPROPERTY() TObjectPtr<UBharatCanvas> Cues;
	UPROPERTY() TObjectPtr<UBorder> BannerSlot;

	uint32 BuiltSignature = 0;
	int32 ShownBanner = 0;
	double RevealUntil = 0.0;

	bool bStickHeld = false;
	FVector2f StickStart = FVector2f::ZeroVector;
	FVector2f StickNow = FVector2f::ZeroVector;
	FVector2f LookLast = FVector2f::ZeroVector;
	float Throttle = 0.f;
	float Brake = 0.f;
	TWeakObjectPtr<ABharatVehiclePawn> LastDriven;

	FText Subtitle;
	double SubtitleUntil = 0.0;
	TArray<FSoundCue> SoundCues;
	TWeakObjectPtr<UBharatHistoryPlayerComponent> BoundHistory;
	TWeakObjectPtr<UObject> BoundVehicleMessages;
	TWeakObjectPtr<UObject> BoundCrime;
	TWeakObjectPtr<UObject> BoundQuiz;
};
