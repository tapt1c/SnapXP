# Установщик SnapXP 1.0

Откройте `SnapXP.iss` в **Inno Setup 5.6.1 Unicode** и нажмите **Compile**. Для сборки из командной строки из корня проекта выполните `ISCC.exe installer\SnapXP.iss`. Результат появится в `installer\output\SnapXP-1.0-Full-Setup.exe`.

В ZIP уже лежит опубликованный `build\SnapXP.exe` из релиза `v1.0-full`. Если вы используете файлы из репозитория, скачайте этот EXE в папку `build` или передайте путь к папке с ним через `/DPayloadDir="C:\path\to\files"`. [SnapXP.exe на GitHub](https://raw.githubusercontent.com/tapt1c/SnapXP/refs/heads/downloads-v1.0-full/SnapXP.exe)

Путь по умолчанию — `%LOCALAPPDATA%\SnapXP`. Установщик предназначен для Windows XP SP3 x86, работает от имени текущего пользователя и добавляет ярлык в меню «Пуск». При удалении он снимает автозапуск, если тот указывает на установленный экземпляр SnapXP.

Мастер показывает лицензионное уведомление на русском или английском и устанавливает оригинальную лицензию Win32++ вместе с приложением. В исходниках релиза нет отдельной лицензии SnapXP.
