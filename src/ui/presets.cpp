module;

#include <QSettings>

#include <expected>
#include <ranges>

module pulse.controller;
import pulse.engine;

namespace pulse {
namespace {
auto readOptions(const QSettings &settings) -> Options
{
    Options o;
    o.multiply = settings.value("multiply", o.multiply).toBool();
    o.cps = settings.value("cps", o.cps).toInt();
    o.jitter = settings.value("jitter", o.jitter).toInt();
    o.threshold = settings.value("threshold", o.threshold).toInt();
    o.factor = settings.value("factor", o.factor).toInt();
    o.limitEnabled = settings.value("limitEnabled", o.limitEnabled).toBool();
    o.limit = settings.value("limit", o.limit).toInt();
    o.normalize();
    return o;
}
auto writeOptions(QSettings &settings, const Options &o) -> void
{
    settings.setValue("multiply", o.multiply);
    settings.setValue("cps", o.cps);
    settings.setValue("jitter", o.jitter);
    settings.setValue("threshold", o.threshold);
    settings.setValue("factor", o.factor);
    settings.setValue("limitEnabled", o.limitEnabled);
    settings.setValue("limit", o.limit);
}

auto describe(const Options &o) -> QString
{
    QString text;
    if (o.multiply) {
        text = QStringLiteral("%1× · %2 CPS 触发").arg(o.factor).arg(o.threshold);
        if (o.limitEnabled)
            text += QStringLiteral(" · 上限 %1").arg(o.limit);
    } else {
        text = QStringLiteral("固定 %1 CPS").arg(o.cps);
    }
    if (o.jitter)
        text += QStringLiteral(" · ±%1%").arg(o.jitter);
    return text;
}
} // namespace

auto Controller::loadPresets() -> void
{
    // Keep both older layouts intact for rollback. Neither stores running state.
    const bool legacy = !settings.contains("dualPresets/size");
    const int index = settings.value(legacy ? "currentPreset" : "currentDualPreset", 0).toInt();
    const int count = settings.beginReadArray(legacy ? "presets" : "dualPresets");
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        const auto name = validatedName(settings.value("name").toString());
        if (!name)
            continue;
        Preset preset{*name};
        if (i == index)
            selected = int(presets.size());
        if (legacy) {
            preset.right = settings.value("right", false).toBool();
            preset.buttons[preset.right] = readOptions(settings);
        } else {
            preset.right = settings.value("editRight", false).toBool();
            for (bool right : {false, true}) {
                settings.beginGroup(right ? "right" : "left");
                preset.buttons[right] = readOptions(settings);
                settings.endGroup();
            }
        }
        presets.append(preset);
    }
    settings.endArray();
    if (presets.isEmpty()) {
        Preset initial{QStringLiteral("默认预设"), settings.value("right", false).toBool()};
        initial.buttons[initial.right] = readOptions(settings);
        Preset fast{QStringLiteral("快速连点")};
        fast.buttons[0].cps = 30;
        fast.buttons[1].cps = 20;
        Preset boost{QStringLiteral("右键倍增"), true};
        boost.buttons[1] = Options{.multiply = true, .limitEnabled = true};
        presets = {initial, fast, boost};
    }
    if (legacy || count != presets.size())
        savePresets(true);
}

auto Controller::savePresets(bool all) -> void
{
    if (all)
        settings.remove("dualPresets");
    settings.beginWriteArray("dualPresets", int(presets.size()));
    const int first = all ? 0 : selected;
    const int end = all ? int(presets.size()) : selected + 1;
    for (int i = first; i < end; ++i) {
        settings.setArrayIndex(i);
        const auto &preset = presets.at(i);
        settings.setValue("name", preset.name);
        settings.setValue("editRight", preset.right);
        for (bool right : {false, true}) {
            settings.beginGroup(right ? "right" : "left");
            writeOptions(settings, preset.buttons[right]);
            settings.endGroup();
        }
    }
    settings.endArray();
    settings.setValue("currentDualPreset", selected);
}

auto Controller::presetNames() const -> QStringList
{
    return presets
        | std::views::transform(&Preset::name)
        | std::ranges::to<QStringList>();
}

auto Controller::presetSummary(int index) const -> QString
{
    if (index < 0 || index >= presets.size())
        return {};
    const auto &buttons = presets.at(index).buttons;
    return QStringLiteral("左键  %1\n右键  %2").arg(describe(buttons[0]), describe(buttons[1]));
}

auto Controller::activatePreset(int index, bool listChanged) -> void
{
    selected = index;
    if (listChanged)
        savePresets(true);
    else
        settings.setValue("currentDualPreset", selected);
    leftSide.stats = rightSide.stats = {};
    emit presetsChanged();
    emit selectionChanged();
    emit leftSide.optionsChanged();
    emit rightSide.optionsChanged();
    check();
}

auto Controller::selectPreset(int index) -> void
{
    if (!running() && index >= 0 && index < presets.size() && index != selected)
        activatePreset(index, false);
}

auto Controller::validatedName(const QString &name, int except) const
    -> std::expected<QString, QString>
{
    const auto trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > 24 || trimmed.contains('\n') || trimmed.contains('\r'))
        return std::unexpected(QStringLiteral("请输入 1–24 个字符的预设名称。"));
    for (auto [i, preset] : std::views::enumerate(presets)) {
        if (i != except && preset.name.compare(trimmed, Qt::CaseInsensitive) == 0)
            return std::unexpected(QStringLiteral("已有同名预设，请换一个名称。"));
    }
    return trimmed;
}

auto Controller::copyPreset(const QString &name) -> QString
{
    if (running())
        return QStringLiteral("请先停止任务。");
    const auto validated = validatedName(name);
    if (!validated)
        return validated.error();
    auto copy = presets.at(selected);
    copy.name = *validated;
    presets.append(copy);
    activatePreset(int(presets.size()) - 1, true);
    return {};
}

auto Controller::renamePreset(const QString &name) -> QString
{
    if (running())
        return QStringLiteral("请先停止任务。");
    const auto validated = validatedName(name, selected);
    if (!validated)
        return validated.error();
    presets[selected].name = *validated;
    savePresets(false);
    emit presetsChanged();
    return {};
}

auto Controller::deletePreset() -> void
{
    if (running() || presets.size() < 2)
        return;
    presets.removeAt(selected);
    activatePreset(qMin(selected, int(presets.size()) - 1), true);
}
} // namespace pulse
