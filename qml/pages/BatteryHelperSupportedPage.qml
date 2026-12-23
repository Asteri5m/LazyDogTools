import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 电量助手：已适配设备清单页（搜索 + 类型筛选）
Item {
    id: root

    property var catalog: ({ devices: [], genericCapabilities: [] })
    property var filteredDevices: []
    property string searchText: ""
    property int typeFilter: 0
    property bool loaded: false

    readonly property var typeKeys: ["", "mouse", "keyboard", "headset"]
    readonly property var typeOptions: ["全部", "鼠标", "键盘", "耳机"]

    function typeIcon(type) {
        switch (type) {
        case "mouse": return "qrc:/ico/mouse.svg"
        case "keyboard": return "qrc:/ico/keyboard.svg"
        case "headset": return "qrc:/ico/headphone.svg"
        case "gamepad": return "qrc:/ico/gamepad.svg"
        default: return "qrc:/ico/battery.svg"
        }
    }

    function typeName(type) {
        switch (type) {
        case "mouse": return "鼠标"
        case "keyboard": return "键盘"
        case "headset": return "耳机"
        case "gamepad": return "手柄"
        default: return "外设"
        }
    }

    // 声明式协议族（declarative-families）按协议族展示具体品牌/系列标签
    readonly property var familyProtocolLabels: ({
        "ajazz_aj200": "AJAZZ",
        "akko_ff1c": "Akko",
        "alienware_aw610m": "Alienware",
        "asus_rog_falchion": "ASUS ROG",
        "asus_rog_keyboard": "ASUS ROG",
        "atk_z87_ff1c": "ATK",
        "aula_g9": "AULA",
        "aula_headset_38a6": "AULA",
        "aula_x5": "AULA",
        "bytech_916_wired": "Bytech",
        "bytech_mouse_uni": "BY-tech",
        "cherry_evision_ff1c": "CHERRY",
        "cherry_m50": "CHERRY",
        "cherry_mx2s_ff1c": "CHERRY",
        "cherry_mx3s_ff1c": "CHERRY",
        "crociris_x7": "CROCIRIS",
        "dareu_jm_24g": "Dareu",
        "darmoshark_n5_wired": "Darmoshark",
        "delux_m800_pro": "Delux",
        "durgod_k330w_passive": "DURGOD",
        "epos_h3pro_dongle": "EPOS",
        "epos_h3pro_wired": "EPOS",
        "eweadn_beiyin": "EWEADN",
        "eweadn_wired_identify": "EWEADN",
        "fifine_ht6": "FIFINE",
        "glorious_model_o_wireless": "Glorious",
        "huawei_cd28s": "HUAWEI",
        "incott_8k_passive": "Incott",
        "inphic_hs6219": "OnMicro",
        "keychron_nape_pro_wired": "Keychron",
        "langtu_keyboard": "狼途 / AOC",
        "leobog_gm5_se": "LEOBOG",
        "lofree_flow": "Lofree",
        "logitech_g325": "Logitech",
        "machenike_l7_air": "MACHENIKE",
        "misiom_aries_pro": "Misiom",
        "ninjutso_sora_v3": "Ninjutso",
        "raigor_1ea7": "1EA7 / 32C2",
        "razer_blackshark_v2_hs_rx": "Razer",
        "razer_blackshark_v2_hs_wired": "Razer",
        "razer_blackshark_v3": "Razer",
        "razer_blackshark_v3_pro_rx": "Razer",
        "razer_blackshark_v3_pro_xbox_rx": "Razer",
        "razer_blackshark_v3_wired": "Razer",
        "razer_blackshark_v3x": "Razer",
        "redragon_m690_pro": "Redragon",
        "rongyuan": "容源 2.4G",
        "rongyuan_checksum": "容源 2.4G",
        "rongyuan_mouse": "容源 2.4G",
        "rongyuan_mouse_gs01": "容源 2.4G",
        "royal_kludge_mg6": "Royal Kludge",
        "savage_sg": "SAVAGE",
        "skn_ultralink_8k": "SKN / VGN",
        "sony_pulse3d_passive": "Sony",
        "urx_core75": "URX",
        "vgn_beiying_wired": "VGN",
        "vgn_ldms": "VGN",
        "vgn_v98pro_v3_wired": "VGN",
        "waizowl_ogm_8k": "Waizowl",
        "xiaomi_gaming2": "Xiaomi",
        "xiberia": "XIBERIA",
        "xiberia_actions_4801": "XIBERIA",
        "xiberia_k03s_c001": "XIBERIA"
    })

    function familyProtocolLabel(device) {
        var id = device.familyId || ""
        if (familyProtocolLabels[id])
            return familyProtocolLabels[id]
        var name = (device.familyName || "").trim()
        if (name.length > 0) {
            var cut = name.search(/[ \/（(]/)
            if (cut > 0)
                name = name.substring(0, cut)
            if (name.length > 0)
                return name
        }
        var underscore = id.indexOf("_")
        if (underscore > 0)
            return id.substring(0, underscore)
        return id.length > 0 ? id : "协议适配"
    }

    function protocolName(protocol) {
        switch (protocol) {
        case "valkyrie": return "Valkyrie"
        case "darkrim-headset": return "DARKRIM"
        case "hyperx-cloud3": return "HyperX Cloud3"
        case "aula-keyboard": return "AULA 键盘"
        case "razer": return "Razer"
        case "sinowealth": return "SinoWealth"
        case "receiver-2.4g": return "2.4G 接收器"
        case "declarative-families": return "协议族"
        case "compx": return "COMPX"
        case "atk-hechi": return "ATK HECHI"
        case "dareu-a980pro": return "Dareu A980 Pro"
        case "ninjutso-sora": return "Ninjutso Sora"
        case "vaxee": return "VAXEE"
        case "zynoo-gp1": return "ZYNOO GP1"
        case "wlmouse-cube": return "WLmouse Cube"
        case "webbrands-feature83": return "Feature83"
        case "finalmouse": return "Finalmouse"
        case "mchose-v2": return "MCHOSE V2"
        case "rapoo-short": return "Rapoo"
        case "logitech-x3": return "Logitech X3"
        case "rog-standard": return "ROG"
        case "rog-8k": return "ROG 8K"
        case "pulsar-bibimbap": return "Pulsar"
        case "vgn-kc2": return "VGN KC2"
        default: return protocol || "协议适配"
        }
    }

    function protocolTag(device) {
        if (device.protocol === "declarative-families")
            return familyProtocolLabel(device)
        return protocolName(device.protocol)
    }

    function familyCount() {
        var all = catalog.devices || []
        var seen = {}
        var count = 0
        for (var i = 0; i < all.length; ++i) {
            var id = all[i].familyId || all[i].familyName || ""
            if (id.length > 0 && !seen[id]) {
                seen[id] = true
                count++
            }
        }
        return count
    }

    function countText() {
        var total = (catalog.devices || []).length
        if (searchText.trim().length > 0 || typeFilter !== 0)
            return filteredDevices.length + " / " + total + " 款"
        return total + " 款设备 · " + familyCount() + " 个协议族"
    }

    function rebuild() {
        if (!loaded)
            return
        var all = catalog.devices || []
        var key = searchText.trim().toLowerCase()
        var type = typeFilter >= 0 && typeFilter < typeKeys.length ? typeKeys[typeFilter] : ""
        var result = []
        for (var i = 0; i < all.length; ++i) {
            var device = all[i]
            if (type.length > 0 && device.type !== type)
                continue
            if (key.length > 0) {
                var haystack = [
                    device.name || "",
                    device.vendorId || "",
                    device.productId || "",
                    device.familyName || "",
                    device.protocol || "",
                    protocolTag(device),
                    device.productString || "",
                    typeName(device.type)
                ].join(" ").toLowerCase()
                if (haystack.indexOf(key) < 0)
                    continue
            }
            result.push(device)
        }
        filteredDevices = result
    }

    Component.onCompleted: {
        var data = BatteryHelper.supportedDevices()
        if (data && data.devices)
            catalog = data
        loaded = true
        rebuild()
    }

    Rectangle {
        anchors.fill: parent
        color: T.Theme.bgSurface
    }

    // 点击页面空白处取消搜索框聚焦
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: (mouse) => {
            var inSearch = searchBox.mapFromItem(root, mouse.x, mouse.y)
            if (inSearch.x < 0 || inSearch.y < 0
                    || inSearch.x > searchBox.width || inSearch.y > searchBox.height)
                searchField.focus = false
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: T.Theme.marginMedium
        spacing: 10

        // 顶部标题、统计与搜索
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "适配清单"
                color: T.Theme.textPrimary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeLarge
                font.weight: T.Theme.fontWeightSemibold
                renderType: Text.QtRendering
            }

            Text {
                text: root.countText()
                color: T.Theme.textSecondary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeSmall
                renderType: Text.QtRendering
                Layout.alignment: Qt.AlignBaseline
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                id: searchBox
                Layout.preferredWidth: 190
                Layout.preferredHeight: 30
                radius: T.Theme.radiusMedium
                color: T.Theme.fillTertiary

                // 聚焦高亮内边框
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: T.Theme.radiusMedium - 1
                    color: "transparent"
                    border.width: searchField.activeFocus ? 2 : 0
                    border.color: T.Theme.accent
                    z: 1
                }

                Image {
                    id: searchIcon
                    anchors.left: parent.left
                    anchors.leftMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    width: 14
                    height: 14
                    source: "qrc:/ico/search.svg"
                    sourceSize: Qt.size(14, 14)
                    fillMode: Image.PreserveAspectFit
                    visible: false
                }
                ColorOverlay {
                    anchors.fill: searchIcon
                    source: searchIcon
                    color: searchField.activeFocus ? T.Theme.accent : T.Theme.textTertiary
                }

                TextField {
                    id: searchField
                    anchors.left: parent.left
                    anchors.leftMargin: 28
                    anchors.right: parent.right
                    anchors.rightMargin: root.searchText.length > 0 ? 26 : 8
                    anchors.verticalCenter: parent.verticalCenter
                    height: 28
                    padding: 0
                    verticalAlignment: TextInput.AlignVCenter
                    placeholderText: "搜索名称、型号或 VID:PID"
                    placeholderTextColor: T.Theme.textTertiary
                    color: T.Theme.textPrimary
                    selectionColor: T.Theme.accent
                    selectedTextColor: T.Theme.textOnAccent
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeSmall
                    onTextEdited: {
                        root.searchText = text
                        root.rebuild()
                    }
                    background: Item {}
                }

                C.IconButton {
                    visible: root.searchText.length > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 24
                    height: 24
                    iconSource: "qrc:/ico/win-close.svg"
                    iconSize: 9
                    backgroundInset: 0
                    cornerRadius: 12
                    onClicked: {
                        searchField.text = ""
                        root.searchText = ""
                        root.rebuild()
                    }
                }
            }
        }

        // 类型筛选
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            C.SegmentedControl {
                Layout.preferredWidth: 252
                Layout.preferredHeight: 28
                options: root.typeOptions
                currentIndex: root.typeFilter
                onActivated: (index) => {
                    searchField.focus = false
                    root.typeFilter = index
                    root.rebuild()
                }
            }
        }

        // 设备列表
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: listView
                anchors.fill: parent
                clip: true
                model: root.filteredDevices
                spacing: 6
                boundsBehavior: Flickable.OvershootBounds
                flickDeceleration: 1500
                maximumFlickVelocity: 4000
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                onMovementStarted: searchField.focus = false

                // 点击列表区域同样取消搜索框聚焦
                TapHandler {
                    acceptedButtons: Qt.AllButtons
                    onSingleTapped: searchField.focus = false
                }

                delegate: Rectangle {
                    id: rowCard
                    required property var modelData
                    required property int index

                    width: listView.width
                    height: 62
                    radius: T.Theme.radiusMedium
                    color: T.Theme.bgCard
                    border.width: 1
                    border.color: T.Theme.separator

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            Layout.alignment: Qt.AlignVCenter
                            radius: T.Theme.radiusSmall
                            color: T.Theme.fillTertiary

                            Image {
                                id: rowTypeIcon
                                anchors.centerIn: parent
                                width: 17
                                height: 17
                                source: root.typeIcon(rowCard.modelData.type)
                                sourceSize: Qt.size(17, 17)
                                fillMode: Image.PreserveAspectFit
                                visible: false
                            }
                            ColorOverlay {
                                anchors.fill: rowTypeIcon
                                source: rowTypeIcon
                                color: T.Theme.accent
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: rowCard.modelData.name || ""
                                color: T.Theme.textPrimary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeMedium
                                font.weight: T.Theme.fontWeightMedium
                                elide: Text.ElideRight
                                renderType: Text.QtRendering

                                ToolTip.visible: rowNameHover.hovered
                                ToolTip.text: text
                                HoverHandler { id: rowNameHover }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: root.typeName(rowCard.modelData.type)
                                      + " · " + rowCard.modelData.vendorId + ":" + rowCard.modelData.productId
                                      + (rowCard.modelData.productString
                                         ? " · " + rowCard.modelData.productString
                                         : (rowCard.modelData.familyName ? " · " + rowCard.modelData.familyName : ""))
                                color: T.Theme.textSecondary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeSmall
                                elide: Text.ElideRight
                                renderType: Text.QtRendering
                            }
                        }

                        ColumnLayout {
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 4

                            Rectangle {
                                Layout.alignment: Qt.AlignRight
                                Layout.preferredHeight: 22
                                Layout.preferredWidth: protocolTag.implicitWidth + 16
                                radius: 11
                                color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g, T.Theme.accent.b, 0.12)

                                Text {
                                    id: protocolTag
                                    anchors.centerIn: parent
                                    text: root.protocolTag(rowCard.modelData)
                                    color: T.Theme.accent
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    font.weight: T.Theme.fontWeightMedium
                                    renderType: Text.QtRendering
                                }
                            }

                            Text {
                                Layout.alignment: Qt.AlignRight
                                text: rowCard.modelData.connection || ""
                                color: T.Theme.textTertiary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeSmall
                                renderType: Text.QtRendering
                            }
                        }
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                visible: root.loaded && listView.count === 0
                text: root.searchText.trim().length > 0 || root.typeFilter !== 0
                      ? "未找到匹配的设备"
                      : "暂无已适配设备"
                color: T.Theme.textTertiary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeMedium
                renderType: Text.QtRendering
            }
        }
    }
}
