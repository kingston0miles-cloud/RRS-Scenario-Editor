#ifndef     RSE_PROJECT_H
#define     RSE_PROJECT_H

#include    "scenario/events.h"
#include    "scenario/scenario.h"

#include    <QDate>
#include    <QJsonObject>
#include    <QString>

namespace rse
{

enum class ScenarioTimeMode
{
    Automatic = 0,
    TimeOnly,
    DateOnly,
    DateTime
};

struct SourceNode
{
    QString id;
    QString sourcePath;
    int order = -1;
    int startOffset = -1;
    int endOffset = -1;
    int line = -1;
    QString rawText;
    QStringList dependencies;
};

struct SourceDocument
{
    QString originalLua;
    QByteArray originalLuaBytes;
    QString originalLuaSha256;
    QString baselineModelSha256;
    QVector<SourceNode> nodes;
    bool hasOpaqueLua = false;
    bool hasOpaqueXml = false;
    QStringList warnings;
};

//------------------------------------------------------------------------------
// Сведения о сценарии, не относящиеся к расстановке поездов
//------------------------------------------------------------------------------
struct ProjectInfo
{
    /// Имя каталога сценария (routes/<маршрут>/scenarios/<имя>)
    QString scenarioName;

    /// Описание (текст README.md)
    QString description;

    /// Время начала игры, с от начала суток; отрицательное - выбрать автоматически
    int startTime = -1;

    /// Режим задания календарного времени в RRS. Automatic сохраняет прежнее поведение.
    ScenarioTimeMode timeMode = ScenarioTimeMode::Automatic;
    QDate startDate;

    /// Целевая версия API RRS, относительно которой проверяется совместимость.
    QString targetRrsVersion = QStringLiteral("v1.10.0-devel");

    /// События (триггеры и действия)
    QVector<ScenarioEvent> events;

    /// Код Lua, не распознанный при импорте: сохраняется как есть. pre - объявления
    /// (функции, константы), пишутся до поездов; post - остальное, после событий
    QStringList opaquePre;
    QStringList opaquePost;

    /// Исходный Lua/XML-контекст и узлы сохранения, полученные при импорте.
    SourceDocument sourceDocument;

    /// Неизвестные поля корневого JSON проекта (сохраняются при следующем сохранении).
    QJsonObject extraProjectFields;

    /// Каталог маршрута и корень игры (для повторного открытия)
    QString routeDir;
    QString gameRoot;

    /// SHA-256 файла main.lua, записанного последним экспортом: проект помнит, что
    /// сам записал, и предупреждает, если файл после этого правился вручную
    /// (пусто - экспорта ещё не было или проект сохранён прежней версией редактора)
    QString exportedMainSha256;

    /// Момент последнего экспорта (с начала эпохи; -1 - неизвестно)
    qint64 exportedAt = -1;
};

/// Время начала игры по умолчанию: за 3 мин до первого отправления по графику,
/// без графиков - 12:00
int suggestStartTime(const Scenario &scenario);

/// Сохранить проект в файл (JSON). Пути к маршруту и игре записываются
/// относительно файла проекта, если возможно, и абсолютными
bool saveProject(const QString &path, const ProjectInfo &info, const Scenario &scenario,
                 QString *error = nullptr);

/// Содержимое проекта в виде байтов (для сравнения «изменён ли проект»)
QByteArray projectSnapshot(const ProjectInfo &info, const Scenario &scenario);
/// Отпечаток семантической модели для проверки, не изменились ли импортированные исходники.
QString sourceModelFingerprint(const ProjectInfo &info, const Scenario &scenario);

/// Прочитать проект. Длина, масса и признак автопилота поездов берутся из файла
/// (при необходимости их пересчитывают по каталогу)
bool loadProject(const QString &path, ProjectInfo *info, Scenario *scenario,
                 QString *error = nullptr);

/// Прочитать проект из байтов (снимок projectSnapshot: для отмены/повтора).
/// Пути маршрута и игры в снимке пустые - их восстанавливает вызывающий
bool loadProjectData(const QByteArray &data, ProjectInfo *info, Scenario *scenario,
                     QString *error = nullptr);

/// Каталог маршрута из файла проекта, не загружая поезда (найденный
/// относительный или абсолютный путь; пусто - не найден)
QString projectRouteDir(const QString &path);

} // namespace rse

#endif // RSE_PROJECT_H
