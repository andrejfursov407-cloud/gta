#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "LipetskPlayerController.generated.h"
class ALipetskCharacter;class ALipetskVehicle;class ALipetskCityWorld;class UMediaPlayer;class UMediaSoundComponent;
UCLASS()
class GTALIPETSK_API ALipetskPlayerController:public APlayerController{
 GENERATED_BODY()
public:
 void BeginPlay()override;void SetupInputComponent()override;void Tick(float DeltaSeconds)override;
 bool IsPanelOpen()const{return PanelOpen;}
 int ActivePage()const{return Page;}
 FString RadioStatus()const;
 TArray<FVector> Route()const{return CurrentRoute;}
private:
 UPROPERTY() ALipetskCharacter* SavedCharacter=nullptr;
 UPROPERTY() ALipetskCityWorld* CachedCity=nullptr;
 UPROPERTY() UMediaPlayer* Radio=nullptr;
 UPROPERTY() UMediaSoundComponent* RadioSound=nullptr;
 TArray<FString> Tracks;int TrackIndex=0,RadioVolume=60;
 bool RadioEnabled=true,PanelOpen=false,RadioRequested=false,RadioFailed=false;int Page=0;
 TArray<FVector> CurrentRoute;
 ALipetskCityWorld* City();
 void TogglePanel();void NextPage();void ChangeCar();void Fuel();void GPS();
 void RadioToggle();void RadioPrevious();void RadioNext();void RadioVolumeStep();void ScanRadio();void OpenRadio(int Direction);
 UFUNCTION() void RadioEnded();
 UFUNCTION() void RadioOpened(const FString& Url);
 UFUNCTION() void RadioOpenFailed(const FString& Url);
 void Act(int Key);void SelectPrevious(){Act(-1);}void SelectNext(){Act(-2);}
 void Key1(){Act(1);}void Key2(){Act(2);}void Key3(){Act(3);}void Key4(){Act(4);}void Key5(){Act(5);}void Key6(){Act(6);}void Key7(){Act(7);}void Key8(){Act(8);}void Key9(){Act(9);}
};
