#include    "ui/export-dialog.h"

#include    "scenario/trip.h"

#include    <QCheckBox>
#include    <QComboBox>
#include    <QDateEdit>
#include    <QFileDialog>
#include    <QFileInfo>
#include    <QFormLayout>
#include    <QHash>
#include    <QHBoxLayout>
#include    <QHeaderView>
#include    <QLabel>
#include    <QLineEdit>
#include    <QPlainTextEdit>
#include    <QPushButton>
#include    <QTime>
#include    <QTimeEdit>
#include    <QTreeWidget>
#include    <QVBoxLayout>

namespace rse
{

//------------------------------------------------------------------------------
//
//------------------------------------------------------------------------------
ExportDialog::ExportDialog(const Route &route, const VehicleCatalog &catalog,
                           const Scenario &scenario, const ProjectInfo &info, QWidget *parent)
    : QDialog(parent)
    , route_(route)
    , catalog_(catalog)
    , scenario_(scenario)
    , info_(info)
{
    setWindowTitle(tr("Экспорт сценария"));
    resize(720, 640);

    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;

    name_edit_ = new QLineEdit(info.scenarioName, this);
    name_edit_->setPlaceholderText(tr("латиница, цифры, _ и -"));
    form->addRow(tr("Имя сценария (каталог):"), name_edit_);

    auto *start_row = new QHBoxLayout;
    const bool legacyTimeOnly = info.timeMode == ScenarioTimeMode::Automatic && info.startTime >= 0;
    const ScenarioTimeMode initialMode = legacyTimeOnly ? ScenarioTimeMode::TimeOnly : info.timeMode;
    const int start = info.startTime >= 0 ? info.startTime : suggestStartTime(scenario);

    time_mode_ = new QComboBox(this);
    time_mode_->addItem(tr("Автоматически по графикам"), static_cast<int>(ScenarioTimeMode::Automatic));
    time_mode_->addItem(tr("Только время (setTime)"), static_cast<int>(ScenarioTimeMode::TimeOnly));
    time_mode_->addItem(tr("Только дата (setDate)"), static_cast<int>(ScenarioTimeMode::DateOnly));
    time_mode_->addItem(tr("Дата и время (setDateTime)"), static_cast<int>(ScenarioTimeMode::DateTime));
    time_mode_->setCurrentIndex(time_mode_->findData(static_cast<int>(initialMode)));

    date_edit_ = new QDateEdit(info.startDate.isValid() ? info.startDate : QDate::currentDate(), this);
    date_edit_->setCalendarPopup(true);
    date_edit_->setDisplayFormat(QStringLiteral("dd.MM.yyyy"));
    start_edit_ = new QTimeEdit(QTime(0, 0).addSecs(start), this);
    start_edit_->setDisplayFormat(QStringLiteral("HH:mm:ss"));
    start_row->addWidget(time_mode_);
    start_row->addWidget(date_edit_);
    start_row->addWidget(start_edit_);
    start_row->addStretch(1);
    form->addRow(tr("Начало игры:"), start_row);

    target_version_ = new QComboBox(this);
    target_version_->addItem(tr("RRS 1.10.0-devel (проверено)"), QStringLiteral("v1.10.0-devel"));
    target_version_->addItem(tr("RRS 1.9.4 (частичная проверка)"), QStringLiteral("1.9.4"));
    target_version_->addItem(tr("RRS 1.9.3 (ограниченная совместимость)"), QStringLiteral("1.9.3"));
    int versionIndex = target_version_->findData(info.targetRrsVersion);
    if (versionIndex < 0 && !info.targetRrsVersion.isEmpty())
    {
        target_version_->addItem(tr("Неизвестная версия: %1").arg(info.targetRrsVersion), info.targetRrsVersion);
        versionIndex = target_version_->count() - 1;
    }
    target_version_->setCurrentIndex(versionIndex < 0 ? 0 : versionIndex);
    form->addRow(tr("Целевая версия RRS:"), target_version_);

    description_ = new QPlainTextEdit(info.description, this);
    description_->setMaximumHeight(110);
    description_->setPlaceholderText(tr("Текст для README.md сценария"));
    form->addRow(tr("Описание:"), description_);

    overwrite_ = new QCheckBox(tr("Заменить существующий сценарий с таким именем"), this);
    form->addRow(QString(), overwrite_);

    unsafe_export_ = new QCheckBox(tr("Разрешить принудительный экспорт с риском потери неизвестного Lua/XML"), this);
    unsafe_export_->setToolTip(tr("Используйте только после проверки предупреждений. Исходный main.lua и неизвестные XML будут сохранены рядом как .rse-original."));
    bool hasOpaqueTimetable = false;
    for (const PlacedTrain &t : scenario.trains())
        hasOpaqueTimetable = hasOpaqueTimetable || (t.timetable.valid && t.timetable.hasUnknownXml);
    const bool hasOpaque = info.sourceDocument.hasOpaqueLua || info.sourceDocument.hasOpaqueXml
        || !info.opaquePre.isEmpty() || !info.opaquePost.isEmpty() || hasOpaqueTimetable;
    unsafe_export_->setVisible(hasOpaque);
    form->addRow(QString(), unsafe_export_);

    triggers_ = new QCheckBox(tr("Дополнительные события маршрутов для поездов с автоведением"), this);
    triggers_->setChecked(false);
    triggers_->setToolTip(tr("Отправление со стоянки всегда запускается отдельным событием по времени. "
                             "Этот флажок дополнительно включает события приёма и прохода без остановки "
                             "для поездов с автоведением; маршруты с конфликтами координируются отдельно."));
    form->addRow(QString(), triggers_);

    // Пакет-дополнение (этап 29): копия сценария отдельным деревом для передачи
    addon_check_ = new QCheckBox(tr("Собрать пакет-дополнение (папку для копирования в игру)"), this);
    addon_check_->setToolTip(tr("Рядом с записью сценария собирается каталог с деревом "
                                "routes/<маршрут>/scenarios и cfg/trains - его можно передать "
                                "другому игроку целиком"));
    form->addRow(QString(), addon_check_);

    auto *addon_row = new QHBoxLayout;
    addon_dir_ = new QLineEdit(this);
    addon_dir_->setPlaceholderText(tr("Каталог для пакета (создаётся при необходимости)"));
    auto *addon_browse = new QPushButton(tr("Выбрать…"), this);
    addon_row->addWidget(addon_dir_, 1);
    addon_row->addWidget(addon_browse);
    form->addRow(tr("Пакет:"), addon_row);

    connect(addon_check_, &QCheckBox::toggled, addon_dir_, &QLineEdit::setEnabled);
    connect(addon_check_, &QCheckBox::toggled, addon_dir_, [this](bool on)
    {
        if (on && addon_dir_->text().trimmed().isEmpty())
        {
            addon_dir_->setText(QFileInfo(route_.dir()).absolutePath() + QStringLiteral("-пакет"));
        }
    });

    connect(addon_browse, &QPushButton::clicked, this, [this]
    {
        const QString dir = QFileDialog::getExistingDirectory(
            this, tr("Каталог для пакета-дополнения"), addon_dir_->text().trimmed());

        if (!dir.isEmpty())
        {
            addon_dir_->setText(dir);
            addon_check_->setChecked(true);
        }
    });

    addon_dir_->setEnabled(false);

    // Ссылка на просмотр того, что именно уйдёт в main.lua (этап 19, аудит 4.2)
    auto_link_ = new QLabel(this);
    auto_link_->setTextFormat(Qt::RichText);
    auto_link_->setText(tr("<a href=\"#auto\">показать, какие события будут созданы</a>"));
    auto_link_->hide();
    form->addRow(QString(), auto_link_);

    layout->addLayout(form);

    auto_tree_ = new QTreeWidget(this);
    auto_tree_->setHeaderLabels({ tr("Поезд / событие"), tr("Когда") });
    auto_tree_->setColumnWidth(0, 460);
    auto_tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    auto_tree_->hide();
    layout->addWidget(auto_tree_);

    preview_ = new QPlainTextEdit(this);
    preview_->setReadOnly(true);
    layout->addWidget(preview_, 1);

    auto *buttons = new QHBoxLayout;
    export_button_ = new QPushButton(tr("Экспортировать"), this);
    export_button_->setDefault(true);
    auto *cancel = new QPushButton(tr("Отмена"), this);
    buttons->addStretch(1);
    buttons->addWidget(export_button_);
    buttons->addWidget(cancel);
    layout->addLayout(buttons);

    connect(export_button_, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(name_edit_, &QLineEdit::textChanged, this, &ExportDialog::update);
    connect(start_edit_, &QTimeEdit::timeChanged, this, &ExportDialog::update);
    connect(date_edit_, &QDateEdit::dateChanged, this, &ExportDialog::update);
    connect(target_version_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ExportDialog::update);
    connect(time_mode_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        const ScenarioTimeMode mode = static_cast<ScenarioTimeMode>(time_mode_->currentData().toInt());
        date_edit_->setEnabled(mode == ScenarioTimeMode::DateOnly || mode == ScenarioTimeMode::DateTime);
        start_edit_->setEnabled(mode == ScenarioTimeMode::TimeOnly || mode == ScenarioTimeMode::DateTime);
        update();
    });
    connect(unsafe_export_, &QCheckBox::toggled, this, &ExportDialog::update);
    connect(overwrite_, &QCheckBox::toggled, this, &ExportDialog::update);
    connect(triggers_, &QCheckBox::toggled, this, &ExportDialog::update);
    {
        const ScenarioTimeMode mode = static_cast<ScenarioTimeMode>(time_mode_->currentData().toInt());
        date_edit_->setEnabled(mode == ScenarioTimeMode::DateOnly || mode == ScenarioTimeMode::DateTime);
        start_edit_->setEnabled(mode == ScenarioTimeMode::TimeOnly || mode == ScenarioTimeMode::DateTime);
    }

    connect(auto_link_, &QLabel::linkActivated, this, [this]
    {
        auto_details_ = !auto_details_;
        update();
    });

    update();
}

//------------------------------------------------------------------------------
//
//------------------------------------------------------------------------------
ExportOptions ExportDialog::options() const
{
    ExportOptions o;

    o.info = info_;
    o.info.scenarioName = name_edit_->text().trimmed();
    o.info.description = description_->toPlainText();
    o.info.targetRrsVersion = target_version_->currentData().toString();
    o.info.timeMode = static_cast<ScenarioTimeMode>(time_mode_->currentData().toInt());
    o.info.startDate = (o.info.timeMode == ScenarioTimeMode::DateOnly || o.info.timeMode == ScenarioTimeMode::DateTime)
        ? date_edit_->date() : info_.startDate;
    if (o.info.timeMode == ScenarioTimeMode::Automatic)
        o.info.startTime = -1;
    else if (o.info.timeMode == ScenarioTimeMode::DateOnly)
        o.info.startTime = info_.startTime;
    else
        o.info.startTime = QTime(0, 0).secsTo(start_edit_->time());
    o.overwrite = overwrite_->isChecked();
    o.allowUnsafePreservationLoss = unsafe_export_->isChecked();
    o.autoTriggers = triggers_->isChecked();
    o.addonDir = addon_check_->isChecked() ? addon_dir_->text().trimmed() : QString();

    return o;
}

//------------------------------------------------------------------------------
//
//------------------------------------------------------------------------------
void ExportDialog::update()
{
    const ExportOptions o = options();
    const ExportPlan plan = planExport(route_, catalog_, scenario_, o);

    QString text;

    if (!plan.errors.isEmpty())
    {
        text += tr("Экспорт невозможен:\n");

        for (const QString &e : plan.errors)
        {
            text += QStringLiteral("  ✗ ") + e + QLatin1Char('\n');
        }

        text += QLatin1Char('\n');
    }

    // Замечания по важности: что остановит поезд, где возможны заторы, остальное
    {
        const ExportWarningGroups g = groupExportWarnings(plan.warnings);

        auto group = [&text](const QString &title, const QStringList &items, const QString &mark)
        {
            if (items.isEmpty())
            {
                return;
            }

            text += title + QStringLiteral(" (%1):\n").arg(items.size());

            for (const QString &w : items)
            {
                text += QStringLiteral("  %1 ").arg(mark) + w + QLatin1Char('\n');
            }

            text += QLatin1Char('\n');
        };

        group(tr("Поезд может не поехать"), g.stop, QStringLiteral("⚠"));
        group(tr("Возможные заторы и ожидания"), g.jam, QStringLiteral("△"));
        group(tr("Для сведения"), g.info, QStringLiteral("•"));

        if (plan.errors.isEmpty() && plan.warnings.isEmpty())
        {
            text += tr("✓ Всё на месте: замечаний нет.\n\n");
        }
    }

    if (!plan.scenarioDir.isEmpty())
    {
        int timetables = 0;

        for (const QString &f : plan.files)
        {
            timetables += f.startsWith(QLatin1String("timetable/")) ? 1 : 0;
        }

        QString startLabel = formatClock(plan.startTime).left(8);
        if (plan.timeMode == ScenarioTimeMode::DateOnly || plan.timeMode == ScenarioTimeMode::DateTime)
            startLabel = plan.startDate.toString(QStringLiteral("dd.MM.yyyy"))
                + (plan.timeMode == ScenarioTimeMode::DateTime ? QStringLiteral(" ") + startLabel : QString());
        text += tr("Каталог: %1\nНачало игры: %2\n\nБудет записано: поездов %3, графиков %4, "
                   "событий по графикам %5, событий пользователя %6.\n\nФайлы:\n")
                .arg(plan.scenarioDir, startLabel)
                .arg(plan.trains.size()).arg(timetables).arg(plan.autoEvents.size())
                .arg(info_.events.size());

        for (const QString &f : plan.files)
        {
            text += QStringLiteral("  • ") + f + QLatin1Char('\n');
        }
    }

    triggers_->setText(!plan.autoEvents.isEmpty()
        ? tr("События маршрутов по графикам (будет создано: %1)").arg(plan.autoEvents.size())
        : tr("Дополнительные события маршрутов для поездов с автоведением"));

    // Просмотр включает обязательные события поездов без автоведения даже тогда,
    // когда дополнительные события для поездов-ботов отключены.
    const bool has_auto = !plan.autoEvents.isEmpty();
    auto_link_->setVisible(has_auto);
    auto_tree_->setVisible(has_auto && auto_details_);

    if (has_auto && auto_details_)
    {
        fillAutoTree(plan.autoEvents);
    }

    preview_->setPlainText(text);
    export_button_->setEnabled(plan.ok());
}

//------------------------------------------------------------------------------
//
//------------------------------------------------------------------------------
void ExportDialog::fillAutoTree(const QVector<ScenarioEvent> &events)
{
    auto_tree_->clear();

    QHash<QString, QTreeWidgetItem *> groups;

    for (const ScenarioEvent &e : events)
    {
        QTreeWidgetItem *&group = groups[e.owner];

        if (group == nullptr)
        {
            group = new QTreeWidgetItem(auto_tree_);
            group->setText(0, e.owner.isEmpty() ? tr("Прочие") : tr("Поезд «%1»").arg(e.owner));
            group->setExpanded(true);
        }

        auto *item = new QTreeWidgetItem(group);
        item->setText(0, e.title);
        item->setText(1, triggerText(e));
    }
}

//------------------------------------------------------------------------------
//
//------------------------------------------------------------------------------
QString ExportDialog::previewText() const
{
    return preview_->toPlainText();
}

} // namespace rse
