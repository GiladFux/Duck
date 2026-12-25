#pragma once

#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "DuckGameViewportClient.generated.h"

/** Passes typed characters to the co-op screen's text fields. */
UCLASS()
class DUCK_API UDuckGameViewportClient : public UGameViewportClient
{
	GENERATED_BODY()

public:
	virtual bool InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character) override;
};
