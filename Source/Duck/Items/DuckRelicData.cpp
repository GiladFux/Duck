#include "Items/DuckRelicData.h"
#include "Core/DuckBalance.h"
#include "GAS/DuckProc.h"

float UDuckRelicData::ComputeStackScale(int32 StackCount) const
{
	if (StackCount <= 0)
	{
		return 0.f;
	}

	switch (StackingMode)
	{
	case EDuckRelicStackingMode::Hyperbolic:
	{
		// Diminishing returns curve similar to Risk of Rain 2: 1 - 1 / (1 + 0.5 * Stacks) normalized
		const float Raw = 1.f - (1.f / (1.f + 0.5f * StackCount));
		return Raw * 3.0f;
	}
	case EDuckRelicStackingMode::Logarithmic:
		return 1.f + FMath::Log2(static_cast<float>(StackCount));
	case EDuckRelicStackingMode::Linear:
	default:
		return static_cast<float>(StackCount);
	}
}

FString UDuckRelicData::GetTooltipText() const
{
	const FString Text = Description.ToString();
	if (RelicId == TEXT("EchoArmory"))
	{
		const auto& A = DuckBalance::RelicRules().Armory;
		return Text + TEXT(" ") + DuckProcLine(FString::Printf(TEXT("%s sword, %s carbine, %s staff, %s scythe, %s halberd"),
			*DuckProcNumber(A.SwordProc), *DuckProcNumber(A.CarbineProc), *DuckProcNumber(A.StaffProc),
			*DuckProcNumber(A.ScytheProc), *DuckProcNumber(A.HalberdProc)));
	}
	return Synergy.ProcCoefficient < 0.f ? Text : Text + TEXT(" ") + DuckProcLine(DuckProcNumber(Synergy.ProcCoefficient));
}
