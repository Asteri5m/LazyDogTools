import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 设置行：左侧标题（可带副标题），右侧控件（右对齐）
RowLayout {
    id: root

    property string title: ""
    property string subtitle: ""      // 副标题（标题下方灰色小字）
    property string hint: ""          // 标题右侧的浅色说明

    // 右侧控件容器（默认属性，控件自动右对齐）
    default property alias control: controlLayout.data

    // 统一行高（通过 Layout 属性在父布局中生效）
    implicitHeight: 56
    Layout.preferredHeight: 56

    // 左侧：标题 + 副标题（仅占内容宽度，不填充）
    Column {
        id: textColumn
        Layout.alignment: Qt.AlignVCenter
        Layout.leftMargin: T.Theme.marginLarge
        spacing: 1

        Row {
            spacing: 6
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
