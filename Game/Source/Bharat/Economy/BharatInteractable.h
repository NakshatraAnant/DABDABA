// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"

#include "BharatInteractable.generated.h"

class APawn;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBharatInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Something the context button can use (docs/01_Game_design.md "Controls": Enter, Talk, Buy, Arrest). The HUD traces
 * the Interaction channel (Core/BharatCollision.h), shows GetInteractionLabel and calls Interact on the owning client;
 * implementations send their own server RPCs and the server validates them. C++ only; each
 * implementing actor exposes its own Blueprint functions. Proposed to move to Core (Shared-file
 * request in docs/manual/WS-F.md) so every workstream's interactables share it.
 */
class BHARAT_API IBharatInteractable
{
	GENERATED_BODY()

public:
	/** Button label for this user right now ("Buy", "Rob", "Collect"). Empty hides the button. */
	virtual FText GetInteractionLabel(APawn* User) const = 0;

	virtual bool CanInteract(APawn* User) const = 0;

	/** Runs on the client that pressed the button. */
	virtual void Interact(APawn* User) = 0;
};
