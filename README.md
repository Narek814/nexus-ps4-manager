# Nexus PS4 Manager

Личное Windows-приложение: каталог игр PS4 (поиск по названию и CUSA, проверка русской локализации по конкретному изданию), менеджер загрузок и локальной библиотеки собственных PKG, передача на PS4 с HEN 13.52 через документированный установщик пакетов.

Не содержит и не распространяет копии коммерческих игр.

```
dotnet test
```

Архитектура и этапы — `docs/ARCHITECTURE.md`.

## Запуск на Windows
Готовый exe собирает GitHub Actions (вкладка Actions → последний запуск `build` → артефакт `NexusPs4Manager-win-x64`).

```
NexusPs4Manager.exe --demo
```
`--demo` заполняет каталог вымышленными играми для проверки интерфейса. База: `%LOCALAPPDATA%\NexusPs4Manager\catalog.db`.

Сборка из исходников: `dotnet run --project src/Nexus.Ps4.App -- --demo` (нужен .NET 8 SDK на Windows).
