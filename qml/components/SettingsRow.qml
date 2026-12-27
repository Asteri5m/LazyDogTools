import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools.Theme 1.0 as T

// 设置行：标题（可带行内图标、副标题），右侧控件（右对齐）
RowLayout {
    id: root

    property string title: ""
    property string subtitle: ""      // 副标题（标题下方灰色小字）
    property int subtitleElide: Text.ElideRight  // 副标题过长时的省略方式
    property string hint: ""          // 标题右侧的浅色说明
    property string iconSource: ""    // 标题前图标（可选，单色内联）
    property string leadingIconSource: ""  // 标题+副标题整体左侧的彩色图标（可选）

    // 右侧控件容器（默认属性，控件自动右对齐）
    default property alias control: controlLayout.data

    // 统一行高（通过 Layout 属性在父布局中生效）
    implicitHeight: 56
    Layout.preferredHeight: 56
    spacing: 12

    // 左侧彩色图标：位于标题与副标题整体左侧，原样显示颜色
    Image {
        visible: root.leadingIconSource !== ""
        Layout.alignment: Qt.AlignVCenter
        Layout.leftMargin: T.Theme.marginLarge
        Layout.preferredWidth: 36
        Layout.preferredHeight: 36
        source: root.leadingIconSource
        sourceSize: Qt.size(36, 36)
        fillMode: Image.PreserveAspectFit
        smooth: true
    }

    // 左侧：标题 + 副标题（最多占内容宽度；空间不足时收缩并省略副标题，避免把右侧控件挤出卡片）
    Column {
        id: textColumn
        readonly property real naturalWidth: Math.ceil(Math.max(titleRow.implicitWidth,
                subtitleText.visible ? subtitleText.implicitWidth : 0))
        Layout.fillWidth: true
        Layout.minimumWidth: titleRow.implicitWidth
        Layout.preferredWidth: naturalWidth
        Layout.maximumWidth: naturalWidth
        Layout.alignment: Qt.AlignVCenter
        Layout.leftMargin: root.leadingIconSource !== "" ? 0 : T.Theme.marginLarge
        spacing: 1

        RowLayout {
            id: titleRow
            spacing: 6

            // 标题前图标：与标题同行内联显示，无独立背景；视觉上略微下移以与中文字体中线对齐
            Item {
                visible: root.iconSource !== ""
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                Layout.alignment: Qt.AlignVCenter
                transform: Translate { y: 0.5 }

                Image {
                    id: rowIcon
                    anchors.fill: parent
                    source: root.iconSource
                    sourceSize: Qt.size(14, 14)
                    fillMode: Image.PreserveAspectFit
                    visible: false
                }
                ColorOverlay {
                    anchors.fill: rowIcon
                    source: rowIcon
                    color: T.Theme.textPrimary
                }
            }

            Text {
                text: root.title
                font.pixelSize: T.Theme.fontSizeMedium
                font.family: T.Theme.fontPrimary
                font.weight: T.Theme.fontWeightRegular
                color: T.Theme.textPrimary
            }
            Text {
                text: root.hint
                font.pixelSize: T.Theme.fontSizeSmall
                font.family: T.Theme.fontPrimary
                font.weight: T.Theme.fontWeightRegular
                color: T.Theme.textTertiary
                visible: root.hint !== ""
            }
        }

        Text {
            id: subtitleText
            width: textColumn.width
            elide: root.subtitleElide
            text: root.subtitle
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            color: T.Theme.textSecondary
            visible: root.subtitle !== ""
        }
    }

    // 弹簧：撑开文本与控件之间的距离
    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
    }

    // 右侧：控件容器（右对齐）
    RowLayout {
        id: controlLayout
        Layout.alignment: Qt.AlignVCenter
        Layout.rightMargin: T.Theme.marginLarge
        spacing: T.Theme.paddingMedium
    }
}
