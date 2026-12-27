#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LipetskCityWorld.generated.h"
class UInstancedStaticMeshComponent;
class UStaticMesh;
class ALipetskVehicle;
struct FLipetskSimulation;

UCLASS()
class GTALIPETSK_API ALipetskCityWorld : public AActor {
    GENERATED_BODY()
public:
    ALipetskCityWorld();
    virtual ~ALipetskCityWorld();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    static FVector SpawnPosition();
    FString Summary() const;
    TArray<FString> PanelLines(int Page) const;
    void MayorAction(int Page, int Key, const FVector& Position);
    bool Refuel(ALipetskVehicle* Vehicle);
    bool InClosedRoad(const FVector& Position) const;
    int NearestPoint(const FVector& Position) const;
    TArray<FVector> Detour(const FVector& Start, const FVector& Destination) const;
    bool IsMayor() const;
    int Cash() const;
    FString Notice() const;
    void Report(const FString& Text);
private:
    TUniquePtr<FLipetskSimulation> Sim;
    UPROPERTY() USceneComponent* Root;
    UPROPERTY() UInstancedStaticMeshComponent* Closures;
    UPROPERTY() UInstancedStaticMeshComponent* Finished;
    UPROPERTY() TArray<ALipetskVehicle*> Vehicles;
    UPROPERTY() TMap<FString,UInstancedStaticMeshComponent*> Batches;
    UPROPERTY() UStaticMesh* Cube;
    UPROPERTY() UStaticMesh* Sphere;
    UPROPERTY() UStaticMesh* Cylinder;
    UInstancedStaticMeshComponent* Batch(const FString& Name, UStaticMesh* Mesh, FLinearColor Color, bool Solid);
    void Box(UInstancedStaticMeshComponent* Batch, FVector Metres, FVector SizeMetres, double Yaw=0);
    void BuildCity();
    void RefreshWorks();
    bool CanClose(int Edge) const;
    int NearestRoad(const FVector& Position) const;
};
