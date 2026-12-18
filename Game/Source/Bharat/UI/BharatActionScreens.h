// Screens for actions on people nearby: player menu, heist crews, custody, vendor carts and the licence quiz.

#pragma once

#include "CoreMinimal.h"
#include "Law/BharatCrimeComponent.h"
#include "UI/BharatScreen.h"
#include "BharatActionScreens.generated.h"

class ABharatVendorCart;

/** What one player may do to another, from facts both clients already have. The server checks every action again. */
struct BHARAT_API FBharatPersonFacts
{
	bool bOfficerOnDuty = false;
	bool bTargetWanted = false;
	bool bTargetCuffed = false;
	bool bTargetIsMechanic = false;
	bool bLeadsWaitingCrew = false;
	bool bContact = false;

	/** Action ids in the order they are shown. Report and block are always there and never hidden by anything else. */
	TArray<FName> Actions() const;
};

/** The menu for one player nearby. The argument is their user id. */
UCLASS()
class BHARAT_API UBharatPersonScreen : public UBharatAppScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Person"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	ABharatCharacter* FindTarget() const;
	FBharatPersonFacts ReadFacts(const ABharatCharacter* Target) const;
	void Do(FName Action);

	TArray<FName> Shown;
};

/** Heist board: plan, invite, start and leave, plus the answer to an invite. Argument "heist|leader" is an open invite. */
UCLASS()
class BHARAT_API UBharatHeistScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	static bool ParseInvite(const FString& Invite, FName& OutHeist, FString& OutLeader);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Heist"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	UFUNCTION() void HandleView(const FBharatHeistView& View);
};

/** Shown while cuffed or jailed: time left, bail, and going quietly. The game stays visible behind it. */
UCLASS()
class BHARAT_API UBharatCustodyScreen : public UBharatScreen
{
	GENERATED_BODY()

public:
	virtual bool IsModal() const override { return false; }

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::Clear; }

private:
	UPROPERTY() TObjectPtr<UTextBlock> TimeLeft;
};

/** A vendor's price board. Buying repeats the price that was on screen, so a change in between is refused. */
UCLASS()
class BHARAT_API UBharatCartScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	void ShowCart(ABharatVendorCart* InCart);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Cart"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	TWeakObjectPtr<ABharatVendorCart> Cart;
	uint32 BoardHash = 0;
};

/** The written test at the licence office. */
UCLASS()
class BHARAT_API UBharatQuizScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	void Begin(const TArray<FName>& InQuestions, int32 InSeconds);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Quiz"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	void Send();
	UFUNCTION() void HandleFinished(bool bPassed, int32 Correct, int32 Questions);

	TArray<FName> QuestionIds;
	TArray<int32> Answers;
	double EndsAt = 0.0;
	bool bSent = false;
	bool bResult = false;
	bool bPass = false;
	int32 Right = 0;
	UPROPERTY() TObjectPtr<UTextBlock> Clock;
};
