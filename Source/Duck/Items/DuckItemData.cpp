#include "Items/DuckItemData.h"
#include "GAS/DuckProc.h"

FString UDuckItemData::GetTooltipText() const
{
	const FString Text = Description.ToString();
	return ActiveProcCoefficient < 0.f ? Text : Text + TEXT(" ") + DuckProcLine(DuckProcNumber(ActiveProcCoefficient));
}
