/**
 * @file ThemeManager.cpp
 * @author Asteri5m
 * @date 2026-05-01
 * @brief 主题管理实现 - 单例模式
 */

#include "ThemeManager.h"
#include "utils/Constants.h"
#include <QDebug>
#include <QWidget>
#include <QFile>
#include <QSet>
#include <QSettings>
#include <QStyleHints>
#include <QGuiApplication>
#include <QSqlError>


ThemeManager& ThemeManager::instance()
{
    static ThemeManager instance;
    return instance;
}

ThemeManager::ThemeManager(QObject *parent)
    : QObject(parent)
{
    initPresets();
    initializeDatabase();
    loadSettings();

    // 实时响应系统主题变化（跟随系统模式下）
    if (QGuiApplication::styleHints()) {
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
                this, [this](Qt::ColorScheme) {
            // 仅在"跟随系统"模式下才需要通知 UI 刷新
            if (mThemeMode == "跟随系统")
                emit isDarkModeChanged(isDarkMode());
        });
    }

    // mUxThemeLib = LoadLibrary(L"uxtheme.dll");
    // if (mUxThemeLib) {
    //     mSetWindowCompositionAttribute = (PFN_SetWindowCompositionAttribute)
    //         GetProcAddress(mUxThemeLib, "SetWindowCompositionAttribute");
    // }
}

ThemeManager::~ThemeManager()
{
    saveSettings();

    // if (mUxThemeLib) {
    //     FreeLibrary(mUxThemeLib);
    //     mUxThemeLib = nullptr;
    // }
}

void ThemeManager::initPresets()
{
    mPresets = {
        {"默认",   QColor(COLOR_PRIMARY), QColor(COLOR_ACCENT), "经典蓝色",
         QColor("#0B141F"), QColor("#222830")},
        {"极简灰", QColor("#607D8B"), QColor("#455A64"), "简约灰色调",
         QColor("#0C161A"), QColor("#212A2D")},
        {"暗夜黑", QColor("#1A1A2E"), QColor("#16213E"), "深色主题",
         QColor("#0A0A12"), QColor("#181826")},
        {"极客绿", QColor("#379341"), QColor("#00A844"), "科技感绿色",
         QColor("#0C170D"), QColor("#222A24")},
        {"活力橙", QColor("#C2410C"), QColor("#E65100"), "活力橙色",
         QColor("#1E100D"), QColor("#2F2523")},
        {"浪漫紫", QColor("#8E4EC6"), QColor("#7B1FA2"), "紫色渐变",
         QColor("#16101D"), QColor("#2A252F")},
        {"清新青", QColor("#0E8A8A"), QColor("#0097A7"), "青色系",
         QColor("#081719"), QColor("#1E2A2B")},
        {"玫瑰红", QColor("#E91E63"), QColor("#C2185B"), "玫瑰色调",
         QColor("#1E0F13"), QColor("#2F2527")}
    };
}

QList<ThemeManager::ThemePreset> ThemeManager::getPresets() const
{
    return mPresets;
}

QStringList ThemeManager::presetNames() const
{
    QStringList names;
    for (const auto &preset : mPresets)
        names.append(preset.name);
    return names;
}

QStringList ThemeManager::presetColors() const
{
    QStringList colors;
    for (const auto &preset : mPresets)
        colors.append(preset.primaryColor.name(QColor::HexRgb));
    return colors;
}

QVariantList ThemeManager::presetPrimaryColorList() const
{
    QVariantList list;
    for (const auto &preset : mPresets)
        list.append(preset.primaryColor);
    return list;
}

QColor ThemeManager::darkBackgroundColor() const
{
    // 匹配当前主色所属预设，返回其深色背景；自定义主色则返回默认深色背景
    for (const auto &preset : mPresets) {
        if (preset.primaryColor == mPrimaryColor)
            return preset.darkBackground;
    }
    return QColor("#101012");
}

QColor ThemeManager::darkCardColor() const
{
    for (const auto &preset : mPresets) {
        if (preset.primaryColor == mPrimaryColor)
            return preset.darkCard;
    }
    return QColor("#18191B");
}

QColor ThemeManager::darkBackgroundFor(const QString &presetName) const
{
    for (const auto &preset : mPresets) {
        if (preset.name == presetName)
            return preset.darkBackground;
    }
    return QColor("#101012");
}

QColor ThemeManager::darkCardFor(const QString &presetName) const
{
    for (const auto &preset : mPresets) {
        if (preset.name == presetName)
            return preset.darkCard;
    }
    return QColor("#18191B");
}

QStringList ThemeManager::fontFamilies() const
{
    // 过滤规则：
    // 1. 跳过 @ 开头的字体（竖排字体）
    // 2. 跳过包含粗细/样式关键词的字体名（如 "MiSans Heavy"、"MiSans Normal"、"MiSans VF"）
    static const QSet<QString> weightKeywords = {
        "Regular", "Bold", "Italic", "Oblique",
        "Light", "Medium", "Heavy", "Thin", "Black",
        "ExtraLight", "ExtraBold", "SemiBold", "SemiLight",
        "Ultra", "UltraLight", "Demi", "DemiBold",
        "Condensed", "Expanded", "Narrow", "Wide",
        "Slanted", "Caption", "Display", "Text",
        "Normal", "Poster", "VF"
    };

    QStringList result;
    QSet<QString> seen;

    const QStringList families = QFontDatabase::families();
    for (const QString &family : families)
    {
        // 跳过 @ 开头
        if (family.startsWith('@'))
            continue;

        // 跳过包含粗细关键词的字体名（大小写不敏感，作为独立单词匹配）
        bool isWeightVariant = false;
        for (const QString &kw : weightKeywords)
        {
            int pos = family.indexOf(kw, 0, Qt::CaseInsensitive);
            while (pos >= 0)
            {
                bool leftOk = (pos == 0) || family.at(pos - 1).isSpace() || family.at(pos - 1) == '-';
                int end = pos + kw.length();
                bool rightOk = (end == family.length()) || family.at(end).isSpace() || family.at(end) == '-';
                if (leftOk && rightOk)
                {
                    isWeightVariant = true;
                    break;
                }
                pos = family.indexOf(kw, pos + 1, Qt::CaseInsensitive);
            }
            if (isWeightVariant)
                break;
        }
        if (isWeightVariant)
            continue;

        if (!seen.contains(family))
        {
            seen.insert(family);
            result.append(family);
        }
    }

    return result;
}


QColor ThemeManager::primaryHoverColor(int offset) const
{
    if (mPrimaryColor.name(QColor::HexRgb) == "#FFFFFF" || offset == 100) {
        return mPrimaryColor;
    }

    QColor color = mPrimaryColor.lighter(offset);
    if (color.lightness() > 245) {
        return primaryHoverColor(offset - 1);
    }

    return color;
}

// ========== 快速切换实现 ==========

void ThemeManager::switchToPreset(const QString &presetName)
{
    for (const auto &preset : mPresets) {
        if (preset.name == presetName) {
            bool changed = false;
            if (mPrimaryColor != preset.primaryColor) {
                mPrimaryColor = preset.primaryColor;
                emit primaryColorChanged(preset.primaryColor);
                changed = true;
            }
            if (mAccentColor != preset.accentColor) {
                mAccentColor = preset.accentColor;
                emit accentColorChanged(preset.accentColor);
                changed = true;
            }
            if (mThemeName != preset.name) {
                mThemeName = preset.name;
                emit themeNameChanged(preset.name);
            }
            if (changed) {
                emit themeChanged();
            }
            saveSettings();
            return;
        }
    }
    qWarning() << "未找到预设主题:" << presetName;
}

void ThemeManager::switchToPreset(int index)
{
    if (index >= 0 && index < mPresets.size()) {
        const auto &preset = mPresets.at(index);
        bool changed = false;
        if (mPrimaryColor != preset.primaryColor) {
            mPrimaryColor = preset.primaryColor;
            emit primaryColorChanged(preset.primaryColor);
            changed = true;
        }
        if (mAccentColor != preset.accentColor) {
            mAccentColor = preset.accentColor;
            emit accentColorChanged(preset.accentColor);
            changed = true;
        }
        if (mThemeName != preset.name) {
            mThemeName = preset.name;
            emit themeNameChanged(preset.name);
        }
        if (changed) {
            emit themeChanged();
        }
        saveSettings();
    }
}

void ThemeManager::switchPrimaryColor(const QColor &color)
{
    if (mPrimaryColor == color) return;
    mPrimaryColor = color;
    // 手动修改颜色即视为自定义主题
    if (mThemeName != "自定义") {
        mThemeName = "自定义";
        emit themeNameChanged(mThemeName);
    }
    emit primaryColorChanged(color);
    emit themeChanged();
    saveSettings();
}

void ThemeManager::switchAccentColor(const QColor &color)
{
    if (mAccentColor == color) return;
    mAccentColor = color;
    // 手动修改颜色即视为自定义主题
    if (mThemeName != "自定义") {
        mThemeName = "自定义";
        emit themeNameChanged(mThemeName);
    }
    emit accentColorChanged(color);
    emit themeChanged();
    saveSettings();
}

void ThemeManager::switchAcrylicEnabled(bool enabled)
{
    if (mAcrylicEnabled == enabled) return;
    mAcrylicEnabled = enabled;
    emit acrylicEnabledChanged(enabled);
    emit themeChanged();
    saveSettings();
}

void ThemeManager::switchAcrylicOpacity(int opacity)
{
    opacity = qBound(0, opacity, 100);
    if (mAcrylicOpacity == opacity) return;
    mAcrylicOpacity = opacity;
    emit acrylicOpacityChanged(opacity);
    emit themeChanged();
    // 延迟保存，由 SettingsWidget 在 sliderReleased 时调用 saveSettings()
}

void ThemeManager::switchCardOpacity(int opacity)
{
    opacity = qBound(0, opacity, 100);
    if (mCardOpacity == opacity) return;
    mCardOpacity = opacity;
    emit cardOpacityChanged(opacity);
    emit themeChanged();
    // 延迟保存，由 SettingsWidget 在 sliderReleased 时调用 saveSettings()
}

void ThemeManager::switchThemeMode(const QString &mode)
{
    if (mThemeMode == mode) return;
    mThemeMode = mode;
    emit themeModeChanged(mode);
    emit isDarkModeChanged(isDarkMode());
    emit themeChanged();
    saveSettings();
}

bool ThemeManager::isDarkMode() const
{
    if (mThemeMode == "深色") return true;
    if (mThemeMode == "浅色") return false;
    // 跟随系统
    return systemUsesDarkMode();
}

bool ThemeManager::systemUsesDarkMode()
{
    // 通过 QStyleHints 获取系统配色（跟随 Windows 个性化设置，可实时响应）
    if (QGuiApplication::styleHints())
        return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    return false;
}

void ThemeManager::switchBackgroundTone(const QString &tone)
{
    if (mBackgroundTone == tone) return;
    mBackgroundTone = tone;
    emit backgroundToneChanged(tone);
    emit themeChanged();
    saveSettings();
}

void ThemeManager::switchBackgroundTexture(const QString &texture)
{
    if (mBackgroundTexture == texture) return;
    mBackgroundTexture = texture;
    emit backgroundTextureChanged(texture);
    emit themeChanged();
    saveSettings();
}

void ThemeManager::switchFontFamily(const QString &family)
{
    if (mFontFamily == family) return;
    mFontFamily = family;
    emit fontFamilyChanged(family);
    emit themeChanged();
    saveSettings();
}

void ThemeManager::switchFontSize(const QString &size)
{
    if (mFontSize == size) return;
    mFontSize = size;
    emit fontSizeChanged(size);
    emit themeChanged();
    saveSettings();
}

void ThemeManager::switchFreetypeEnabled(bool enabled)
{
    if (mFreetypeEnabled == enabled) return;
    mFreetypeEnabled = enabled;
    emit freetypeEnabledChanged(enabled);
    emit themeChanged();
    saveSettings();
}

// ========== 设置持久化（数据库） ==========

bool ThemeManager::initializeDatabase()
{
    QDir dbDir(DIR_DB);
    if (!dbDir.exists()) dbDir.mkpath(".");

    QString dbName = DB_THEMES;
    if (QSqlDatabase::contains(dbName))
        mdb = QSqlDatabase::database(dbName);
    else
    {
        mdb = QSqlDatabase::addDatabase("QSQLITE", dbName);
        mdb.setDatabaseName(dbDir.filePath(dbName));
    }

    if (!mdb.open())
    {
        qCritical() << "Failed to open theme database:" << mdb.lastError().text();
        return false;
    }

    QSqlQuery query(mdb);
    return query.exec("CREATE TABLE IF NOT EXISTS theme_settings ("
                      "key TEXT PRIMARY KEY,"
                      "value TEXT)");
}

QString ThemeManager::loadFromDB(const QString &key, const QString &defaultValue) const
{
    if (!mdb.isOpen()) {
        qWarning() << "Theme database is not open";
        return defaultValue;
    }

    QSqlQuery query(mdb);
    query.prepare("SELECT value FROM theme_settings WHERE key = :key");
    query.bindValue(":key", key);

    if (!query.exec()) {
        qCritical() << "Load theme setting failed:" << query.lastError().text();
        return defaultValue;
    }

    if (!query.next()) {
        // 如果没有值，保存默认值
        saveToDB(key, defaultValue);
        return defaultValue;
    }

    return query.value(0).toString();
}

bool ThemeManager::saveToDB(const QString &key, const QString &value) const
{
    if (!mdb.isOpen()) {
        qWarning() << "Theme database is not open, save failed";
        return false;
    }

    QSqlQuery query(mdb);
    query.prepare("INSERT OR REPLACE INTO theme_settings (key, value) VALUES (:key, :value)");
    query.bindValue(":key", key);
    query.bindValue(":value", value);

    if (!query.exec()) {
        qCritical() << "Save theme setting failed:" << query.lastError().text();
        return false;
    }

    return true;
}

bool ThemeManager::loadFreetypeFlag() const
{
    QDir dir(DIR_DB);
    if (!dir.exists()) dir.mkpath(".");
    QString flagPath = dir.filePath("freetype.flag");
    if (!QFile::exists(flagPath))
        return true;   // 首次运行，默认启用

    QFile file(flagPath);
    if (!file.open(QIODevice::ReadOnly))
        return true;
    bool enabled = QString::fromUtf8(file.readAll()).trimmed() == "true";
    file.close();
    return enabled;
}

void ThemeManager::saveFreetypeFlag(bool enabled) const
{
    QDir dir(DIR_DB);
    if (!dir.exists()) dir.mkpath(".");
    QString flagPath = dir.filePath("freetype.flag");
    QFile file(flagPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(enabled ? "true" : "false");
        file.close();
    }
}

void ThemeManager::loadSettings()
{
    mAcrylicEnabled = loadFromDB("acrylicEnabled", ACRYLIC_ENABLED_DEFAULT ? "true" : "false") == "true";
    mAcrylicOpacity = loadFromDB("acrylicOpacity", QString::number(OPACITY_BG_DEFAULT)).toInt();
    mCardOpacity = loadFromDB("cardOpacity", QString::number(OPACITY_CARD_DEFAULT)).toInt();

    QString primaryStr = loadFromDB("primaryColor", COLOR_PRIMARY);
    QString accentStr = loadFromDB("accentColor", COLOR_ACCENT);
    mPrimaryColor = QColor(primaryStr);
    mAccentColor = QColor(accentStr);

    mThemeName = loadFromDB("themeName", "默认");

    mThemeMode = loadFromDB("themeMode", "跟随系统");
    mBackgroundTone = loadFromDB("backgroundTone", "默认");
    mBackgroundTexture = loadFromDB("backgroundTexture", "默认");
    mFontFamily = loadFromDB("fontFamily", FONT_FAMILY_PRIMARY);
    mFontSize = loadFromDB("fontSize", "中");
    // freetype 设置从标记文件读取（与 main.cpp 共享，避免 QCoreApplication 前读取数据库）
    mFreetypeEnabled = loadFreetypeFlag();
}

void ThemeManager::saveSettings()
{
    saveToDB("acrylicEnabled", mAcrylicEnabled ? "true" : "false");
    saveToDB("acrylicOpacity", QString::number(mAcrylicOpacity));
    saveToDB("cardOpacity", QString::number(mCardOpacity));
    saveToDB("primaryColor", mPrimaryColor.name(QColor::HexArgb));
    saveToDB("accentColor", mAccentColor.name(QColor::HexArgb));
    saveToDB("themeName", mThemeName);
    saveToDB("themeMode", mThemeMode);
    saveToDB("backgroundTone", mBackgroundTone);
    saveToDB("backgroundTexture", mBackgroundTexture);
    saveToDB("fontFamily", mFontFamily);
    saveToDB("fontSize", mFontSize);
    // freetype 设置写入标记文件
    saveFreetypeFlag(mFreetypeEnabled);
}
