#include "Core/DuckGameViewportClient.h"
#include "Core/DuckPlayerController.h"
#include "Engine/World.h"

bool UDuckGameViewportClient::InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character)
{
	auto* PC = GetWorld() ? Cast<ADuckPlayerController>(GetWorld()->GetFirstPlayerController()) : nullptr;
	return (PC && PC->HandleTextFieldChar(Character)) || Super::InputChar(InViewport, ControllerId, Character);
}
