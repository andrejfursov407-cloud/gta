#include "LipetskVehicle.h"
#include "LipetskCityWorld.h"
#include "LipetskPlayerController.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "city_economy.hpp"
ALipetskVehicle::ALipetskVehicle(){
 PrimaryActorTick.bCanEverTick=true;
 Collision=CreateDefaultSubobject<UBoxComponent>(TEXT("VehicleCollision"));Collision->InitBoxExtent({220,90,78});Collision->SetCollisionProfileName(TEXT("Pawn"));SetRootComponent(Collision);
 static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
 static ConstructorHelpers::FObjectFinder<UStaticMesh> Wheel(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
 Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));Body->SetupAttachment(Collision);Body->SetStaticMesh(Cube.Object);Body->SetRelativeScale3D({4.3,1.8,.85});Body->SetRelativeLocation({0,0,-12});Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Cabin=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cabin"));Cabin->SetupAttachment(Collision);Cabin->SetStaticMesh(Cube.Object);Cabin->SetRelativeScale3D({2.0,1.55,.65});Cabin->SetRelativeLocation({-24,0,45});Cabin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 for(int X:{-1,1})for(int Y:{-1,1}){auto Name=FString::Printf(TEXT("Wheel_%d_%d"),X,Y);auto* W=CreateDefaultSubobject<UStaticMeshComponent>(*Name);W->SetupAttachment(Collision);W->SetStaticMesh(Wheel.Object);W->SetRelativeLocation({X*142.f,Y*88.f,-45});W->SetRelativeRotation({0,0,90});W->SetRelativeScale3D({.64,.64,.27});W->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
 Arm=CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));Arm->SetupAttachment(Collision);Arm->TargetArmLength=620;Arm->SetRelativeLocation({0,0,110});Arm->SetRelativeRotation({-12,0,0});Arm->bUsePawnControlRotation=true;
 Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));Camera->SetupAttachment(Arm,USpringArmComponent::SocketName);
}
void ALipetskVehicle::SetupPlayerInputComponent(UInputComponent* I){Super::SetupPlayerInputComponent(I);I->BindAxis(TEXT("MoveForward"),this,&ALipetskVehicle::SetThrottle);I->BindAxis(TEXT("MoveRight"),this,&ALipetskVehicle::SetSteer);I->BindAxis(TEXT("Turn"),this,&ALipetskVehicle::Turn);I->BindAxis(TEXT("LookUp"),this,&ALipetskVehicle::LookUp);}
void ALipetskVehicle::Turn(float V){AddControllerYawInput(V);}
void ALipetskVehicle::LookUp(float V){AddControllerPitchInput(V);}
void ALipetskVehicle::Tick(float D){Super::Tick(D);if(!GetController())return;D=FMath::Clamp(D,0.f,.06f);auto* PC=Cast<ALipetskPlayerController>(GetController());float T=(PC&&PC->IsPanelOpen())?0:Throttle;
 if(Fuel>0)Speed=FMath::Clamp(Speed+T*5.0f*D,-7.f,27.f);else Speed=FMath::FInterpTo(Speed,0.f,D,1.1f);
 if(FMath::Abs(T)<.1f)Speed=FMath::FInterpTo(Speed,0.f,D,.65f);
 float R=(PC&&PC->IsPanelOpen())?0:Steer;
 AddActorLocalRotation(FRotator(0,R*FMath::Clamp(Speed/3.f,-1.f,1.f)*70.f*D,0));
 const FVector Next=GetActorLocation()+GetActorForwardVector()*(Speed*D*100.f);
 auto* City=Cast<ALipetskCityWorld>(UGameplayStatics::GetActorOfClass(this,ALipetskCityWorld::StaticClass()));
 if(City&&!City->InClosedRoad(GetActorLocation())&&City->InClosedRoad(Next)){Speed=0;City->Report(TEXT("ДПС: ремонт дороги, используйте объезд."));return;}
 FHitResult Hit;SetActorLocation(Next,true,&Hit);if(Hit.bBlockingHit)Speed=0;
 Fuel=FMath::Max(0.f,Fuel-city::fuelUse(Speed,T,D));
}
