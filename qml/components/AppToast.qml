import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 顶部 Toast 提示：支持多条同时显示为列表，最新显示在最上方并向下挤压旧提示，
// 从窗口顶部滑入，出场向上滑出并渐隐；点击可提前关闭，3 秒自动消失
Popup {
    id: toast
    parent: Overlay.overlay
    width: 360
    height: Math.max(0, toastColumn.implicitHeight)
    padding: 0
    modal: false
    focus: false
    closePolicy: Popup.NoAutoClose

    property int nextUid: 0
    property real centerX: parent ? (parent.width - width) / 2 : 0
    property real shownY: T.Theme.titlebarHeight + 8

    x: centerX
    y: shownY

    function showToast(text, error) {
        if (!text)
            return
        nextUid += 1
        toastModel.insert(0, { "message": text, "isError": error === true, "uid": nextUid })
        if (!visible)
            open()
    }

    function dismiss(item) {
        if (item && !item.closing)
            item.closing = true
    }

    function removeToast(uid) {
        for (var i = 0; i < toastModel.count; ++i) {
            if (toastModel.get(i).uid === uid) {
                toastModel.remove(i)
                break
            }
        }
        if (toastModel.count === 0)
            close()
    }

    background: Item {}

    contentItem: Item {
        Column {
            id: toastColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            spacing: 0

            Repeater {
                model: ListModel { id: toastModel }

                delegate: Item {
                    id: toastWrap
                    width: toastColumn.width
                    property bool closing: false
                    property bool opened: false
                    property real cardY: 0
                    property real cardOpacity: 1
                    height: closing ? 0 : (opened ? 60 : 0)

                    Behavior on height {
                        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                    }

                    Component.onCompleted: {
                        cardY = -(toast.shownY + 52)
                        cardOpacity = 0.0
                        opened = true
                        slideInAnim.restart()
                        fadeInAnim.restart()
                    }

                    onClosingChanged: {
                        if (closing) {
                            countdownAnim.stop()
                            slideOutAnim.restart()
                            fadeOutAnim.restart()
                        }
                    }

                    Rectangle {
                        id: toastCard
                        y: toastWrap.cardY
                        width: parent.width
                        height: 52
                        radius: T.Theme.radiusLarge
                        color: T.Theme.bgOverlay
                        border.width: 1
                        border.color: T.Theme.separator
                        opacity: toastWrap.cardOpacity

                        property real countdown: 1.0

                        MouseArea {
                            anchors.fill: parent
                            onClicked: toast.dismiss(toastWrap)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 14
                            spacing: 10

                            Text {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                text: message
                                color: T.Theme.textPrimary
                                font.family: T.Theme.fontPrimary
                                font.weight: T.Theme.fontWeightRegular
                                font.pixelSize: T.Theme.fontSizeMedium
                                elide: Text.ElideRight
                                verticalAlignment: Text.AlignVCenter
                                renderType: Text.QtRendering
                            }

                            Canvas {
                                id: countdownRing
                                Layout.preferredWidth: 24
                                Layout.preferredHeight: 24
                                Layout.alignment: Qt.AlignVCenter
                                antialiasing: true

                                property real progress: toastCard.countdown
                                property color ringColor: T.Theme.accent
                                property color trackColor: T.Theme.separator

                                onProgressChanged: requestPaint()
                                onRingColorChanged: requestPaint()
                                onTrackColorChanged: requestPaint()

                                onPaint: {
                                    var ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)

                                    var cx = width / 2
                                    var cy = height / 2
                                    var radius = (width - 6) / 2
                                    ctx.lineWidth = 3
                                    ctx.lineCap = "round"

                                    function toCss(c) {
                                        return "rgba(" + Math.round(c.r * 255) + ","
                                                        + Math.round(c.g * 255) + ","
                                                        + Math.round(c.b * 255) + ","
                                                        + c.a + ")"
                                    }

                                    ctx.beginPath()
                                    ctx.arc(cx, cy, radius, 0, Math.PI * 2)
                                    ctx.strokeStyle = toCss(countdownRing.trackColor)
                                    ctx.stroke()

                                    if (progress > 0.001) {
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, radius, -Math.PI / 2,
                                                -Math.PI / 2 + Math.PI * 2 * progress)
                                        ctx.strokeStyle = toCss(countdownRing.ringColor)
                                        ctx.stroke()
                                    }
                                }
                            }
                        }

                        NumberAnimation {
                            id: countdownAnim
                            target: toastCard
                            property: "countdown"
                            from: 1.0
                            to: 0.0
                            duration: 3000
                            easing.type: Easing.Linear
                            running: true
                            onFinished: toast.dismiss(toastWrap)
                        }
                    }

                    // 入场：从窗口顶部滑入
                    NumberAnimation {
                        id: slideInAnim
                        target: toastWrap
                        property: "cardY"
                        to: 0
                        duration: 260
                        easing.type: Easing.OutCubic
                    }
                    NumberAnimation {
                        id: fadeInAnim
                        target: toastWrap
                        property: "cardOpacity"
                        to: 1.0
                        duration: 180
                    }

                    // 出场：向上滑出并渐隐
                    NumberAnimation {
                        id: slideOutAnim
                        target: toastWrap
                        property: "cardY"
                        to: -(toast.shownY + 52)
                        duration: 200
                        easing.type: Easing.InCubic
                        onFinished: {
                            if (toastWrap.closing)
                                toast.removeToast(uid)
                        }
                    }
                    NumberAnimation {
                        id: fadeOutAnim
                        target: toastWrap
                        property: "cardOpacity"
                        to: 0.0
                        duration: 200
                    }
                }
            }
        }
    }
}
