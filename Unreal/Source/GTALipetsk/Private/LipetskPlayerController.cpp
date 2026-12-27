#include "LipetskPlayerController.h"
#include "LipetskCityWorld.h"
#include "LipetskCharacter.h"
#include "LipetskVehicle.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "MediaPlayer.h"
#include "MediaSoundComponent.h"
#include "Misc/Paths.h"
ALipetskCityWorld* ALipetskPlayerController::City(){if(!CachedCity)CachedCity=Cast<ALipetskCityWorld>(UGameplayStatics::GetActorOfClass(this,ALipetskCityWorld::StaticClass()));return CachedCity;}
void ALipetskPlayerController::BeginPlay(){Super::BeginPlay();PrimaryActorTick.bCanEverTick=true;
 Radio=NewObject<UMediaPlayer>(this);RadioSound=NewObject<UMediaSoundComponent>(this);AddInstanceComponent(RadioSound);RadioSound->RegisterComponent();RadioSound->SetMediaPlayer(Radio);RadioSound->SetVolumeMultiplier(.60f);
 if(Radio){Radio->OnEndReached.AddDynamic(this,&ALipetskPlayerController::RadioEnded);Radio->OnMediaOpened.AddDynamic(this,&ALipetskPlayerController::RadioOpened);Radio->OnMediaOpenFailed.AddDynamic(this,&ALipetskPlayerController::RadioOpenFailed);}ScanRadio();}
void ALipetskPlayerController::SetupInputComponent(){Super::SetupInputComponent();
#define KEY(k,m) InputComponent->BindKey(EKeys::k,IE_Pressed,this,&ALipetskPlayerController::m)
 KEY(L,TogglePanel);KEY(Tab,NextPage);KEY(F,ChangeCar);KEY(U,Fuel);KEY(M,GPS);KEY(F4,RadioToggle);KEY(F5,RadioPrevious);KEY(F6,RadioNext);KEY(F9,RadioVolumeStep);KEY(LeftBracket,SelectPrevious);KEY(RightBracket,SelectNext);KEY(One,Key1);KEY(Two,Key2);KEY(Three,Key3);KEY(Four,Key4);KEY(Five,Key5);KEY(Six,Key6);KEY(Seven,Key7);KEY(Eight,Key8);KEY(Nine,Key9);
#undef KEY
}
void ALipetskPlayerController::TogglePanel(){PanelOpen=!PanelOpen;}
void ALipetskPlayerController::NextPage(){if(PanelOpen)Page=(Page+1)%3;}
void ALipetskPlayerController::Act(int K){if(PanelOpen&&City()&&GetPawn())City()->MayorAction(Page,K,GetPawn()->GetActorLocation());}
void ALipetskPlayerController::ChangeCar(){if(PanelOpen||!GetPawn())return;
 if(auto* V=Cast<ALipetskVehicle>(GetPawn())){if(SavedCharacter&&FMath::Abs(V->SpeedMps())<1.0){FVector Exit=V->GetActorLocation()+V->GetActorRightVector()*185.f+FVector(0,0,45);SavedCharacter->SetActorLocation(Exit,true);SavedCharacter->SetActorHiddenInGame(false);SavedCharacter->SetActorEnableCollision(true);Possess(SavedCharacter);SavedCharacter=nullptr;if(Radio)Radio->Pause();}return;}
 auto* P=Cast<ALipetskCharacter>(GetPawn());if(!P)return;ALipetskVehicle* Near=nullptr;float Best=500;for(TActorIterator<ALipetskVehicle> It(GetWorld());It;++It){float D=FVector::Dist(P->GetActorLocation(),It->GetActorLocation());if(D<Best&&!It->GetController()){Near=*It;Best=D;}}
 if(Near){SavedCharacter=P;P->SetActorHiddenInGame(true);P->SetActorEnableCollision(false);Possess(Near);SetControlRotation(Near->GetActorRotation());ScanRadio();if(RadioEnabled&&Radio&&!Radio->IsReady())OpenRadio(0);else if(RadioEnabled&&Radio)Radio->Play();}else if(City())City()->Report(TEXT("Подойдите к припаркованному автомобилю."));
}
void ALipetskPlayerController::Fuel(){if(!PanelOpen&&City())City()->Refuel(Cast<ALipetskVehicle>(GetPawn()));}
void ALipetskPlayerController::GPS(){if(!City()||!GetPawn())return;if(CurrentRoute.Num()){CurrentRoute.Empty();return;}CurrentRoute=City()->Detour(GetPawn()->GetActorLocation(),FVector(39000,24400,100));City()->Report(TEXT("GPS: маршрут к городской точке. M — убрать."));}
void ALipetskPlayerController::ScanRadio(){FString Dir=FPaths::Combine(FPlatformProcess::BaseDir(),TEXT("radio"));if(!FPaths::DirectoryExists(Dir)&&FPaths::DirectoryExists(FPaths::Combine(FPaths::ProjectDir(),TEXT("radio"))))Dir=FPaths::Combine(FPaths::ProjectDir(),TEXT("radio"));IFileManager::Get().MakeDirectory(*Dir,true);TArray<FString> Names;IFileManager::Get().FindFiles(Names,*FPaths::Combine(Dir,TEXT("*")),true,false);Tracks.Empty();for(auto& Name:Names)if(Name.EndsWith(TEXT(".mp3"),ESearchCase::IgnoreCase))Tracks.Add(FPaths::ConvertRelativePathToFull(FPaths::Combine(Dir,Name)));Tracks.Sort();TrackIndex=FMath::Clamp(TrackIndex,0,FMath::Max(0,Tracks.Num()-1));}
void ALipetskPlayerController::OpenRadio(int Direction){ScanRadio();if(!Radio||Tracks.Num()==0){RadioRequested=false;return;}TrackIndex=(TrackIndex+Direction+Tracks.Num())%Tracks.Num();RadioRequested=Radio->OpenFile(Tracks[TrackIndex]);RadioFailed=!RadioRequested;}
void ALipetskPlayerController::RadioOpened(const FString&){RadioRequested=false;RadioFailed=false;if(RadioEnabled&&Cast<ALipetskVehicle>(GetPawn()))Radio->Play();}
void ALipetskPlayerController::RadioOpenFailed(const FString&){RadioRequested=false;RadioFailed=true;}
void ALipetskPlayerController::RadioEnded(){if(RadioEnabled&&Cast<ALipetskVehicle>(GetPawn()))OpenRadio(1);}
void ALipetskPlayerController::RadioToggle(){if(!Cast<ALipetskVehicle>(GetPawn()))return;RadioEnabled=!RadioEnabled;if(!Radio)return;if(!RadioEnabled)Radio->Pause();else if(Radio->IsReady())Radio->Play();else OpenRadio(0);}
void ALipetskPlayerController::RadioPrevious(){if(Cast<ALipetskVehicle>(GetPawn())){RadioEnabled=true;OpenRadio(-1);}}
void ALipetskPlayerController::RadioNext(){if(Cast<ALipetskVehicle>(GetPawn())){RadioEnabled=true;OpenRadio(1);}}
void ALipetskPlayerController::RadioVolumeStep(){RadioVolume=(RadioVolume+20)%120;if(RadioSound)RadioSound->SetVolumeMultiplier(RadioVolume*.01f);}
FString ALipetskPlayerController::RadioStatus()const{if(!Cast<ALipetskVehicle>(GetPawn()))return {};if(!RadioEnabled)return TEXT("Радио: выкл. | F4");if(Tracks.IsEmpty())return TEXT("Радио: добавьте свои MP3 в папку radio");if(RadioFailed)return TEXT("Радио: формат/декодер недоступен. F6 — следующий");return FString::Printf(TEXT("Радио: %s (%d%%) | F4/F5/F6/F9"),*FPaths::GetBaseFilename(Tracks[TrackIndex]),RadioVolume);}
void ALipetskPlayerController::Tick(float D){Super::Tick(D);if(Radio&&RadioEnabled&&Cast<ALipetskVehicle>(GetPawn())){if(PanelOpen&&Radio->IsPlaying())Radio->Pause();else if(!PanelOpen&&Radio->IsReady()&&!Radio->IsPlaying()&&!RadioRequested&&!RadioFailed)Radio->Play();}}
