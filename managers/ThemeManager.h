/**
 * @file ThemeManager.h
 * @author Asteri5m
 * @date 2026-05-01
 * @brief 主题管理：配色方案和亚克力效果控制（单例模式）
 */

#ifndef THEMEMANAGER_H
#define THEMEMANAGER_H

#include <QObject>
#include <QColor>
#include <QString>
#include <QDir>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QApplication>
#include <QFontDatabase>
#include <Windows.h>
#include "utils/Constants.h"

class ThemeManager : public QObject
{
    Q_OBJECT

public:
    // 获取单例实例
    static ThemeManager& instance();

    Q_PROPERTY(QColor primaryColor READ primaryColor NOTIFY primaryColorChanged)
    Q_PROPERTY(QColor accentColor READ accentColor NOTIFY accentColorChanged)
    Q_PROPERTY(QString themeName READ themeName NOTIFY themeNameChanged)
    Q_PROPERTY(bool acrylicEnabled READ acrylicEnabled NOTIFY acrylicEnabledChanged)
    Q_PROPERTY(int acrylicOpacity READ acrylicOpacity NOTIFY acrylicOpacityChanged)
    Q_PROPERTY(int cardOpacity READ cardOpacity NOTIFY cardOpacityChanged)

    // 主题模式（跟随系统/浅色/深色）
    Q_PROPERTY(QString themeMode READ themeMode NOTIFY themeModeChanged)
    // 实际生效是否深色（考虑主题模式 + 系统主题）
    Q_PROPERTY(bool isDarkMode READ isDarkMode NOTIFY isDarkModeChanged)
    // 当前预设的深色背景色（随主色变化）
    Q_PROPERTY(QColor darkBackground READ darkBackgroundColor NOTIFY primaryColorChanged)
    // 当前预设的深色卡片色（随主色变化）
    Q_PROPERTY(QColor darkCard READ darkCardColor NOTIFY primaryColorChanged)
    // 背景色调（默认/跟随主色调/预设颜色名）
    Q_PROPERTY(QString backgroundTone READ backgroundTone NOTIFY backgroundToneChanged)
    // 背景质感（默认/Mica/Mica Alt/亚克力）
    Q_PROPERTY(QString backgroundTexture READ backgroundTexture NOTIFY backgroundTextureChanged)
    // 字体
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY fontFamilyChanged)
    // 字体大小（小/中/大）
    Q_PROPERTY(QString fontSize READ fontSize NOTIFY fontSizeChanged)
    // freetype 字体引擎
    Q_PROPERTY(bool freetypeEnabled READ freetypeEnabled NOTIFY freetypeEnabledChanged)

    // 颜色属性
    QColor primaryColor() const { return mPrimaryColor; }
    QColor accentColor() const { return mAccentColor; }
    QString themeName() const { return mThemeName; }

    // 主题模式等
    QString themeMode() const { return mThemeMode; }
    bool isDarkMode() const;
    QString backgroundTone() const { return mBackgroundTone; }
    QString backgroundTexture() const { return mBackgroundTexture; }
    QString fontFamily() const { return mFontFamily; }
    QString fontSize() const { return mFontSize; }
    bool freetypeEnabled() const { return mFreetypeEnabled; }

    // 获取派生颜色
    QColor primaryHoverColor(int offset = 115) const;
    QColor primaryPressedHoverColor() const { return mPrimaryColor.lighter(110); }
    QColor primaryPressedColor() const { return mPrimaryColor.darker(110); }
    QColor accentHoverColor() const { return mAccentColor.lighter(110); }
    QColor accentPressedColor() const { return mAccentColor.darker(110); }

    // 亚克力效果属性
    bool acrylicEnabled() const { return mAcrylicEnabled; }
    int acrylicOpacity() const { return mAcrylicOpacity; }

    // 卡片不透明度属性
    int cardOpacity() const { return mCardOpacity; }

    // 预设主题
    struct ThemePreset {
        QString name;
        QColor primaryColor;
        QColor accentColor;
        QString description;
        QColor darkBackground;  // 深色模式背景
        QColor darkCard;        // 深色模式卡片
    };
    QList<ThemePreset> getPresets() const;

    // 提供给 QML 的预设主题名称列表
    Q_INVOKABLE QStringList presetNames() const;
    // 提供给 QML 的预设主题颜色列表（主色，hex 字符串）
    Q_INVOKABLE QStringList presetColors() const;
    // 提供给 QML 的预设主色列表（QColor）
    Q_INVOKABLE QVariantList presetPrimaryColorList() const;
    // 当前主色的 hex 字符串
    Q_INVOKABLE QString primaryColorHex() const { return mPrimaryColor.name(QColor::HexRgb); }
    // 当前预设的深色背景色（匹配当前主色所属预设）
    Q_INVOKABLE QColor darkBackgroundColor() const;
    // 当前预设的深色卡片色
    Q_INVOKABLE QColor darkCardColor() const;
    // 根据预设名获取深色背景/卡片（找不到返回默认深色）
    Q_INVOKABLE QColor darkBackgroundFor(const QString &presetName) const;
    Q_INVOKABLE QColor darkCardFor(const QString &presetName) const;
    // 提供给 QML 的系统字体列表
    Q_INVOKABLE QStringList fontFamilies() const;
    // 提供给 QML 的派生颜色
    Q_INVOKABLE QColor primaryHover() const { return primaryHoverColor(); }
    Q_INVOKABLE QColor primaryPressed() const { return primaryPressedColor(); }
    Q_INVOKABLE QColor accentHover() const { return accentHoverColor(); }

public slots:
    // 快速切换方法
    void switchToPreset(const QString &presetName);
    void switchToPreset(int index);
    void switchPrimaryColor(const QColor &color);
    void switchAccentColor(const QColor &color);
    void switchAcrylicEnabled(bool enabled);
    void switchAcrylicOpacity(int opacity);
    void switchCardOpacity(int opacity);

    // 主题模式 / 背景 / 字体切换
    void switchThemeMode(const QString &mode);
    void switchBackgroundTone(const QString &tone);
    void switchBackgroundTexture(const QString &texture);
    void switchFontFamily(const QString &family);
    void switchFontSize(const QString &size);
    void switchFreetypeEnabled(bool enabled);

    void saveSettings();

signals:
    // 主题颜色变化信号
    void primaryColorChanged(const QColor &color);
    void accentColorChanged(const QColor &color);
    void themeNameChanged(const QString &name);
    void themeChanged();  // 整体主题变化

    // 亚克力效果变化信号
    void acrylicEnabledChanged(bool enabled);
    void acrylicOpacityChanged(int opacity);

    // 卡片不透明度变化信号
    void cardOpacityChanged(int opacity);

    // 主题模式 / 背景 / 字体变化信号
    void themeModeChanged(const QString &mode);
    void isDarkModeChanged(bool dark);
    void backgroundToneChanged(const QString &tone);
    void backgroundTextureChanged(const QString &texture);
    void fontFamilyChanged(const QString &family);
    void fontSizeChanged(const QString &size);
    void freetypeEnabledChanged(bool enabled);

private:
    explicit ThemeManager(QObject *parent = nullptr);
    ~ThemeManager();

    // 禁用拷贝和赋值
    ThemeManager(const ThemeManager&) = delete;
    ThemeManager& operator=(const ThemeManager&) = delete;

    void loadSettings();
    void initPresets();

    // 检测系统是否为深色主题（读取 Windows 个性化注册表）
    static bool systemUsesDarkMode();

    // freetype 标记文件读写（与 main.cpp 共享）
    bool loadFreetypeFlag() const;
    void saveFreetypeFlag(bool enabled) const;

    // 成员变量
    QColor mPrimaryColor = QColor(COLOR_PRIMARY);
    QColor mAccentColor  = QColor(COLOR_ACCENT);
    QString mThemeName = "默认";
    QList<ThemePreset> mPresets;

    int mAcrylicOpacity  = OPACITY_BG_DEFAULT;
    int mCardOpacity     = OPACITY_CARD_DEFAULT;
    bool mAcrylicEnabled = ACRYLIC_ENABLED_DEFAULT;

    // 主题模式 / 背景 / 字体
    QString mThemeMode = "跟随系统";
    QString mBackgroundTone = "默认";
    QString mBackgroundTexture = "默认";
    QString mFontFamily = FONT_FAMILY_PRIMARY;
    QString mFontSize = "中";
    bool mFreetypeEnabled = true;

    // 数据库相关
    QSqlDatabase mdb;
    bool initializeDatabase();
    QString loadFromDB(const QString &key, const QString &defaultValue) const;
    bool saveToDB(const QString &key, const QString &value) const;
};

#endif // THEMEMANAGER_H
