#include "PogonyaGameViewportClient.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

// Общее пространство имён для текстов меню, чтобы Unreal мог их локализовать.
#define LOCTEXT_NAMESPACE "PogonyaMainMenu"

// ViewportClient получает Tick при обновлении игрового окна.
// Здесь мы ждём готовности карты и решаем, пора ли показать меню.
void UPogonyaGameViewportClient::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // Пропускаем кадр, если мир ещё не создан или меню для этого мира уже проверено.
    // Так виджет не создаётся заново в каждом кадре.
    UWorld* CurrentWorld = GetWorld();
    if (!CurrentWorld || CheckedWorld.Get() == CurrentWorld)
    {
        return;
    }

    // При смене мира убираем виджет и ссылки, оставшиеся от прежней карты.
    if (MainMenu.IsValid())
    {
        RemoveViewportWidgetContent(MainMenu.ToSharedRef());
        MainMenu.Reset();
        MenuController.Reset();
    }

    // Показываем меню на L_Sector04 в одиночном режиме с графикой.
    // Сетевой запуск, автотест и режим предпросмотра проходят мимо меню.
    const TCHAR* CommandLine = FCommandLine::Get();
    if (!FApp::CanEverRender() || CurrentWorld->GetNetMode() != NM_Standalone ||
        !CurrentWorld->GetMapName().EndsWith(TEXT("L_Sector04")) ||
        FParse::Param(CommandLine, TEXT("PogonyaBlueprintSelfTest")) ||
        FParse::Param(CommandLine, TEXT("PogonyaBlueprintPreview")))
    {
        CheckedWorld = CurrentWorld;
        return;
    }

    // Ждём готовности окна, локального контроллера и начала игры. До этого вернёмся к проверке в следующем кадре.
    APlayerController* Controller = CurrentWorld->GetFirstPlayerController();
    if (!Viewport || !Controller || !Controller->IsLocalController() || !CurrentWorld->HasBegunPlay())
    {
        return;
    }

    CheckedWorld = CurrentWorld;
    // Ставим мир на паузу, затем показываем меню, если пауза включилась.
    if (Controller->SetPause(true))
    {
        ShowMainMenu(*Controller);
    }
}

// Собираем виджеты Slate и направляем ввод в интерфейс.
void UPogonyaGameViewportClient::ShowMainMenu(APlayerController& Controller)
{
    MenuController = &Controller;
    // Запоминаем видимость курсора до открытия меню, чтобы восстановить её при старте.
    bPreviousCursorVisibility = Controller.bShowMouseCursor;

    TSharedPtr<SWidgetSwitcher> Pages;
    TSharedPtr<SButton> PlayButton;
    TSharedPtr<SButton> BackButton;

    // SBorder задаёт тёмный фон и центрирует содержимое.
    MainMenu = SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0.018f, 0.027f, 0.04f))
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        [
            // SWidgetSwitcher показывает один экран за раз: 0 — главное меню, 1 — управление.
            SAssignNew(Pages, SWidgetSwitcher)
            + SWidgetSwitcher::Slot()
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
                [
                    SNew(STextBlock)
                    .Text(LOCTEXT("Title", "ПОГОНЯ"))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 46))
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 32)
                [
                    SNew(STextBlock)
                    .Text(LOCTEXT("Sector", "СЕКТОР 04"))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
                    .ColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.58f, 0.2f)))
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
                [
                    // Кнопка «Играть» вызывает StartPlaying, где снимается пауза и закрывается меню.
                    SAssignNew(PlayButton, SButton)
                    .HAlign(HAlign_Center).ContentPadding(FMargin(24, 12))
                    .Text(LOCTEXT("Play", "Играть"))
                    .OnClicked_Lambda([this]()
                    {
                        StartPlaying();
                        return FReply::Handled();
                    })
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
                [
                    SNew(SButton)
                    .HAlign(HAlign_Center).ContentPadding(FMargin(24, 12))
                    // «Управление» открывает экран подсказок и переводит фокус на «Назад».
                    .Text(LOCTEXT("Controls", "Управление"))
                    .OnClicked_Lambda([this]()
                    {
                        const TSharedPtr<SWidgetSwitcher> Switcher = MenuPages.Pin();
                        const TSharedPtr<SButton> Back = MenuBackButton.Pin();
                        Switcher->SetActiveWidgetIndex(1);
                        return FReply::Handled().SetUserFocus(Back.ToSharedRef());
                    })
                ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SButton)
                    .HAlign(HAlign_Center).ContentPadding(FMargin(24, 12))
                    // «Выход» вызывает QuitGame через сохранённый контроллер игрока.
                    .Text(LOCTEXT("Quit", "Выход"))
                    .OnClicked_Lambda([this]()
                    {
                        if (APlayerController* Player = MenuController.Get())
                        {
                            UKismetSystemLibrary::QuitGame(this, Player, EQuitPreference::Quit, false);
                        }
                        return FReply::Handled();
                    })
                ]
            ]
            + SWidgetSwitcher::Slot()
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
                [
                    SNew(STextBlock)
                    .Text(LOCTEXT("ControlsTitle", "Управление"))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)
                [
                    SNew(STextBlock)
                    // Это текст подсказок. Он показывает клавиши, настроенные для игры.
                    .Text(LOCTEXT("Bindings", "WASD — движение\nМышь — обзор\nShift — бег\nПробел — прыжок\nE — взаимодействие\nЛевая кнопка мыши — удар\nR — новый раунд"))
                    .Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
                ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    // «Назад» возвращает экран главного меню и фокус на кнопку «Играть».
                    SAssignNew(BackButton, SButton)
                    .HAlign(HAlign_Center).ContentPadding(FMargin(24, 12))
                    .Text(LOCTEXT("Back", "Назад"))
                    .OnClicked_Lambda([this]()
                    {
                        const TSharedPtr<SWidgetSwitcher> Switcher = MenuPages.Pin();
                        const TSharedPtr<SButton> Play = MenuPlayButton.Pin();
                        Switcher->SetActiveWidgetIndex(0);
                        return FReply::Handled().SetUserFocus(Play.ToSharedRef());
                    })
                ]
            ]
        ];

    // Сохраняем слабые ссылки на переключатель и кнопки для обработчиков нажатий.
    MenuPages = Pages;
    MenuPlayButton = PlayButton;
    MenuBackButton = BackButton;
    // Добавляем меню поверх игрового вида с порядком отрисовки 100.
    AddViewportWidgetContent(MainMenu.ToSharedRef(), 100);
    // Ввод получает интерфейс. Начальный фокус ставим на «Играть» и включаем курсор.
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(PlayButton);
    Controller.SetInputMode(InputMode);
    Controller.bShowMouseCursor = true;
}

// Возвращаемся к игре по кнопке «Играть».
void UPogonyaGameViewportClient::StartPlaying()
{
    APlayerController* Controller = MenuController.Get();
    // Снимаем паузу через сохранённый контроллер. Если это не получилось, оставляем меню открытым.
    if (!Controller || !Controller->SetPause(false))
    {
        return;
    }

    // Восстанавливаем курсор, возвращаем игровой ввод и удаляем виджет с экрана.
    Controller->bShowMouseCursor = bPreviousCursorVisibility;
    Controller->SetInputMode(FInputModeGameOnly());
    RemoveViewportWidgetContent(MainMenu.ToSharedRef());
    MainMenu.Reset();
    MenuController.Reset();
}

#undef LOCTEXT_NAMESPACE
