#include "Stage/DuckWorldBuilder.h"

void ADuckWorldBuilder::SetArenaAct(uint8 Act)
{
	if (!HasAuthority() || ArenaAct == Act) return;
	ArenaAct = Act;
	ShowArenaAct(false);
	ForceNetUpdate();
}

void ADuckWorldBuilder::OnRep_ArenaAct() { ShowArenaAct(false); }

/** Moves the arena of this chapter into the given act. Collision has to end up the same on every machine. */
void ADuckWorldBuilder::ShowArenaAct(bool bAtOnce)
{
}

bool ADuckWorldBuilder::IsArenaDeadly(const FVector& Feet) const { return false; }

float ADuckWorldBuilder::GetArenaRadius() const { return BossFloorRadius; }

void ADuckWorldBuilder::SetDial(float Degrees, float DegreesPerSecond) {}

bool ADuckWorldBuilder::IsInLight(const FVector& Point) const { return Point.Y > BossArenaCenter.Y; }

TArray<FVector> ADuckWorldBuilder::GetPerches() const
{
	TArray<FVector> Perches;
	for (double Yaw : {45., 135., 225., 315.}) Perches.Add(BossArenaCenter + FRotator(0., Yaw, 0.).Vector() * 3000. + FVector(0., 0., 560.));
	return Perches;
}
