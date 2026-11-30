# FrameArmaVR — 0.2 (диагностика OpenXR и контроллеров)

Это **диагностическая программа**, а не готовый устанавливаемый мод для Arma 3.

## Что делает версия 0.2
- обнаруживает активный OpenXR runtime и HMD;
- проверяет поддержку D3D11 и Steam Frame Controller Interaction Profile;
- создаёт D3D11-backed OpenXR session;
- запрашивает позы хвата левого и правого контроллеров через OpenXR Actions;
- выводит координаты и ориентацию (кватернион X/Y/Z/W) левого и правого контроллеров относительно локального пространства шлема, чтобы проверить вращение запястья.

Для Steam Frame программа запрашивает профиль `XR_VALVE_frame_controller_interaction` и использует пути `/user/hand/left/input/grip/pose` и `/user/hand/right/input/grip/pose`. Если расширение не объявлено runtime, используется стандартный OpenXR Simple Controller profile как диагностический fallback.

## Важно
- Программа не рисует стереокартинку и не выводит изображение Arma 3 в шлем.
- Программа не изменяет файлы игры и не является PBO/модом.
- Сессия OpenXR запускается без графических слоёв: это тест получения tracking data, а не визуальное VR-приложение.
- Для теста SteamVR должен быть запущен, Steam Frame подключён, а OpenXR runtime выбран в SteamVR.
- Нажмите Enter в окне программы, чтобы завершить тест.

## Где взять тестовый EXE
После успешной сборки GitHub Actions прикрепляет архив `FrameArmaVR-Probe-Windows-x64` к запуску workflow **Windows x64 build** во вкладке Actions репозитория. В архиве находится `framearma_probe.exe`. Не запускайте файл, если сборка отмечена как failed.

## Сборка
Windows x64, CMake, MSVC C++ Build Tools, OpenXR loader/headers, Direct3D 11 SDK components.
GitHub Actions собирает бинарник автоматически.
