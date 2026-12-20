#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "DuckLandscapeMesh.generated.h"

// UE 5.9 derives the physics cache key from the body settings and the data
// provider's mesh ID. The default procedural provider leaves that ID empty.
// Include actual collision vertices and indices, including partial builds.
UCLASS()
class UDuckLandscapeMesh final : public UProceduralMeshComponent
{
	GENERATED_BODY()
public:
	virtual void GetMeshId(FString& OutMeshId) override
	{
		OutMeshId = TEXT("DuckLandscape");
		for (int32 I = 0; I < GetNumSections(); ++I)
		{
			const FProcMeshSection* Section = GetProcMeshSection(I);
			if (!Section || !Section->bEnableCollision) continue;
			uint32 Positions = 0;
			for (const auto& Vertex : Section->ProcVertexBuffer)
				Positions = FCrc::MemCrc32(&Vertex.Position, sizeof(Vertex.Position), Positions);
			const auto& Indices = Section->ProcIndexBuffer;
			const uint32 Faces = FCrc::MemCrc32(Indices.GetData(), Indices.Num() * sizeof(uint32));
			OutMeshId += FString::Printf(TEXT("_%d_%d_%08X_%08X"), I, Indices.Num(), Positions, Faces);
		}
	}
};
