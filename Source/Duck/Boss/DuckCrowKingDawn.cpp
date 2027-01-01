#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowKingShared.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"
#include "EngineUtils.h"

bool ADuckCrowKing::BeginDawn(ECrowAttack Next, ADuckPlayerCharacter& Target)
{
	return false;
}

void ADuckCrowKing::TickSun(float DeltaTime)
{
}

void ADuckCrowKing::ClearSun()
{
}
