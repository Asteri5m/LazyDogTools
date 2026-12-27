import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 电量助手：已适配设备清单页
// 品牌宫格 -> 品牌设备列表（同型号有线/无线合并） -> 设备适配条目详情；搜索时直接展示匹配设备
Item {
    id: root

    property var catalog: ({ devices: [], genericCapabilities: [] })
    property bool loaded: false

    // 聚合后的数据
    property var brandGroups: []
    property var brandTiles: []
    property var resultModels: []
    property var currentBrand: ({})
    property var currentModels: []
    property int currentEntryCount: 0
    property int totalModels: 0
    property int totalEntries: 0
    property int visibleModelCount: 0

    // 当前视图：brands（品牌宫格）/ brand（品牌设备）/ results（搜索结果）
    property string pageMode: "brands"
    // 是否处于品牌二级列表：返回按钮与搜索按钮共用右上角位置
    readonly property bool brandMode: pageMode === "brand"
    property string activeBrandKey: ""
    property string searchText: ""
    // 搜索框展开状态与宽度：默认展开；进入品牌二级页时收起让位给返回按钮
    property bool searchExpanded: true
    property real searchBoxWidth: searchExpanded ? 270 : 32
    property int typeFilter: 3
    property var expandedModelKeys: ({})
    // 滚动触发收起时跳过展开/收起动画，避免首帧滚动期间连续重排造成卡顿
    property bool suppressDetailsAnimation: false
    readonly property real pixelSnapDpr: Screen.devicePixelRatio

    Timer {
        id: suppressDetailsTimer
        interval: 60
        onTriggered: root.suppressDetailsAnimation = false
    }

    // 类型筛选项：全部放在最右侧
    readonly property var typeKeys: ["mouse", "keyboard", "headset", ""]
    readonly property var typeOptions: ["鼠标", "键盘", "耳机", "全部"]

    Behavior on searchBoxWidth {
        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
    }

    // 把滚动列表内容的顶边对齐到物理像素网格，避免高 DPI 下描边等水平线出现亚像素模糊/闪烁
    function pixelSnapOffset(flickable) {
        if (!flickable)
            return 0
        var dpr = pixelSnapDpr > 0 ? pixelSnapDpr : 1
        var p = flickable.parent
        var baseY = p ? p.mapToItem(null, flickable.x, flickable.y).y : flickable.y
        // Flickable.contentY 恒等于 -contentItem.y
        var top = (baseY - flickable.contentY) * dpr
        return (Math.round(top) - top) / dpr
    }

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

    function typeRank(type) {
        switch (type) {
        case "mouse": return 0
        case "keyboard": return 1
        case "headset": return 2
        case "gamepad": return 3
        default: return 4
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

    // 非声明式协议所属品牌（用于品牌聚合）
    readonly property var protocolBrands: ({
        "valkyrie": "Valkyrie",
        "darkrim-headset": "DARKRIM",
        "hyperx-cloud3": "HyperX",
        "aula-keyboard": "AULA",
        "razer": "Razer",
        "sinowealth": "SinoWealth",
        "receiver-2.4g": "通用 2.4G",
        "compx": "COMPX",
        "atk-hechi": "ATK",
        "dareu-a980pro": "Dareu",
        "ninjutso-sora": "Ninjutso",
        "vaxee": "VAXEE",
        "zynoo-gp1": "ZYNOO",
        "wlmouse-cube": "WLmouse",
        "webbrands-feature83": "Feature83",
        "finalmouse": "Finalmouse",
        "mchose-v2": "MCHOSE",
        "rapoo-short": "Rapoo",
        "logitech-x3": "Logitech",
        "rog-standard": "ROG",
        "rog-8k": "ROG",
        "pulsar-bibimbap": "Pulsar",
        "vgn-kc2": "VGN"
    })

    // 品牌别名：把同一品牌的不同写法归并到同一分组
    readonly property var brandAliases: ({
        "容源 2.4G": "容源",
        "2.4G 接收器": "通用 2.4G",
        "SKN / VGN": "VGN",
        "BY-tech": "Bytech",
        "协议族": "其他协议族"
    })

    function brandLabel(device) {
        var label = device.protocol === "declarative-families"
                ? familyProtocolLabel(device)
                : (protocolBrands[device.protocol] || protocolName(device.protocol))
        label = (label || "").trim()
        if (brandAliases[label])
            return brandAliases[label]
        return label.length > 0 ? label : "其他协议族"
    }

    function brandInitial(name) {
        var s = (name || "").trim()
        if (s.length === 0)
            return "?"
        return s.charAt(0).toUpperCase()
    }

    function splitConnections(connection) {
        var parts = (connection || "").split("/")
        var out = []
        for (var i = 0; i < parts.length; ++i) {
            var part = parts[i].trim()
            if (part.length > 0)
                out.push(part)
        }
        return out
    }

    function connectionRank(connection) {
        if (connection === "有线") return 0
        if (connection === "2.4G") return 1
        if (connection === "蓝牙") return 2
        if (connection === "8K 接收器") return 3
        return 9
    }

    function addUnique(list, seen, value) {
        var v = (value || "").trim()
        if (v.length === 0 || seen[v])
            return
        seen[v] = true
        list.push(v)
    }

    function compareModels(a, b) {
        var rank = typeRank(a.type) - typeRank(b.type)
        if (rank !== 0)
            return rank
        return a.name.localeCompare(b.name)
    }

    function modelHaystack(model, brand) {
        var parts = [
            model.name,
            brand.name,
            typeName(model.type),
            model.connections.join(" "),
            model.protocolTags.join(" "),
            model.families.join(" ")
        ]
        for (var i = 0; i < model.entries.length; ++i) {
            var entry = model.entries[i]
            parts.push(entry.vidpid, entry.connection, entry.productString,
                       entry.familyName, entry.protocolTag)
        }
        return parts.join(" ").toLowerCase()
    }

    // 聚合设备：品牌 -> 型号（同名同类型合并，连接方式取并集）
    function buildGroups() {
        var raw = catalog.devices || []
        var brandMap = {}
        var brandList = []

        for (var i = 0; i < raw.length; ++i) {
            var device = raw[i]
            var brandName = brandLabel(device)
            var brandKey = brandName.toLowerCase()
            var brand = brandMap[brandKey]
            if (!brand) {
                brand = {
                    key: brandKey,
                    name: brandName,
                    modelMap: {},
                    models: [],
                    types: [],
                    typeSeen: {},
                    entries: 0
                }
                brandMap[brandKey] = brand
                brandList.push(brand)
            }
            brand.entries += 1

            var deviceType = device.type || "other"
            if (!brand.typeSeen[deviceType]) {
                brand.typeSeen[deviceType] = true
                brand.types.push(deviceType)
            }

            var modelName = (device.name || "").trim() || "未命名设备"
            var modelKey = modelName.toLowerCase() + "|" + deviceType
            var model = brand.modelMap[modelKey]
            if (!model) {
                model = {
                    key: brandKey + "::" + modelKey,
                    name: modelName,
                    type: deviceType,
                    brandKey: brandKey,
                    brandName: brandName,
                    protocolTags: [],
                    protocolTagSeen: {},
                    connections: [],
                    connectionSeen: {},
                    families: [],
                    familySeen: {},
                    entries: [],
                    haystack: ""
                }
                brand.modelMap[modelKey] = model
                brand.models.push(model)
            }

            addUnique(model.protocolTags, model.protocolTagSeen, protocolTag(device))
            addUnique(model.families, model.familySeen, device.familyName)
            var connections = splitConnections(device.connection)
            for (var c = 0; c < connections.length; ++c)
                addUnique(model.connections, model.connectionSeen, connections[c])

            model.entries.push({
                vidpid: (device.vendorId || "") + ":" + (device.productId || ""),
                connection: device.connection || "",
                productString: device.productString || "",
                familyName: device.familyName || "",
                protocolTag: protocolTag(device)
            })
        }

        var groups = []
        var modelTotal = 0
        for (var b = 0; b < brandList.length; ++b) {
            var group = brandList[b]
            group.models.sort(compareModels)
            group.types.sort(function(x, y) { return typeRank(x) - typeRank(y) })
            for (var m = 0; m < group.models.length; ++m) {
                var item = group.models[m]
                item.connections.sort(function(x, y) { return connectionRank(x) - connectionRank(y) })
                item.entries.sort(function(x, y) { return x.vidpid.localeCompare(y.vidpid) })
                item.haystack = modelHaystack(item, group)
            }
            modelTotal += group.models.length
            groups.push(group)
        }
        groups.sort(function(x, y) {
            if (y.models.length !== x.models.length)
                return y.models.length - x.models.length
            return x.name.localeCompare(y.name)
        })

        totalModels = modelTotal
        totalEntries = raw.length
        brandGroups = groups
        rebuild()
    }

    function rebuild() {
        if (!loaded)
            return
        var key = searchText.trim().toLowerCase()
        var type = (typeFilter >= 0 && typeFilter < typeKeys.length) ? typeKeys[typeFilter] : ""

        // 搜索：跨品牌平铺匹配设备，便于直接定位型号或 VID:PID
        if (key.length > 0) {
            var results = []
            for (var i = 0; i < brandGroups.length; ++i) {
                var models = brandGroups[i].models
                for (var j = 0; j < models.length; ++j) {
                    var model = models[j]
                    if (type.length > 0 && model.type !== type)
                        continue
                    if (model.haystack.indexOf(key) < 0)
                        continue
                    results.push(model)
                }
            }
            resultModels = results
            pageMode = "results"
            return
        }

        // 品牌详情
        if (activeBrandKey.length > 0) {
            var brand = null
            for (var b = 0; b < brandGroups.length; ++b) {
                if (brandGroups[b].key === activeBrandKey) {
                    brand = brandGroups[b]
                    break
                }
            }
            if (brand) {
                // 二级列表右上角为返回按钮，若搜索框仍展开则收起
                if (searchExpanded) {
                    searchExpanded = false
                    searchField.focus = false
                }
                var models2 = []
                var entryCount = 0
                for (var k = 0; k < brand.models.length; ++k) {
                    if (type.length > 0 && brand.models[k].type !== type)
                        continue
                    models2.push(brand.models[k])
                    entryCount += brand.models[k].entries.length
                }
                currentBrand = brand
                currentModels = models2
                currentEntryCount = entryCount
                pageMode = "brand"
                return
            }
            activeBrandKey = ""
        }

        // 品牌宫格
        var tiles = []
        var visibleCount = 0
        for (var g = 0; g < brandGroups.length; ++g) {
            var group = brandGroups[g]
            var count = 0
            var types = []
            var seenTypes = {}
            for (var n = 0; n < group.models.length; ++n) {
                var entry = group.models[n]
                if (type.length > 0 && entry.type !== type)
                    continue
                count += 1
                if (!seenTypes[entry.type]) {
                    seenTypes[entry.type] = true
                    types.push(entry.type)
                }
            }
            if (count > 0) {
                visibleCount += count
                tiles.push({
                    key: group.key,
                    name: group.name,
                    modelCount: count,
                    entryCount: group.entries,
                    types: types
                })
            }
        }
        brandTiles = tiles
        visibleModelCount = visibleCount
        pageMode = "brands"
    }

    function countText() {
        if (pageMode === "results")
            return "找到 " + resultModels.length + " 款匹配设备"
        if (pageMode === "brand")
            return (currentBrand.name || "") + " · " + currentModels.length + " 款设备"
                    + (currentEntryCount > 0 ? " · " + currentEntryCount + " 个适配条目" : "")
        var type = (typeFilter >= 0 && typeFilter < typeKeys.length) ? typeKeys[typeFilter] : ""
        if (type.length > 0)
            return visibleModelCount + " 款" + typeName(type) + " · " + brandTiles.length + " 个品牌"
        return totalModels + " 款设备 · " + brandGroups.length + " 个品牌"
    }

    // 清空搜索内容（保持搜索框展开，清空后清除按钮自动隐藏）
    function clearSearch() {
        root.clearSearchFocus()
        if (root.searchText.length > 0) {
            root.searchText = ""
            root.rebuild()
        }
    }

    function clearSearchFocus() {
        if (searchField.activeFocus)
            searchField.focus = false
    }

    function openBrand(brandKey) {
        root.searchExpanded = false
        root.clearSearchFocus()
        activeBrandKey = brandKey
        rebuild()
    }

    function closeBrand() {
        activeBrandKey = ""
        // 返回一级列表时恢复默认展开的搜索框
        root.searchExpanded = true
        rebuild()
    }

    function toggleModelDetails(modelKey) {
        root.clearSearchFocus()
        var next = {}
        for (var k in expandedModelKeys)
            next[k] = expandedModelKeys[k]
        if (next[modelKey])
            delete next[modelKey]
        else
            next[modelKey] = true
        expandedModelKeys = next
    }

    // 收起所有已展开的设备详情（列表滚动时调用，避免展开内容参与滚动导致卡顿）
    function collapseDetails() {
        var hasExpanded = false
        for (var k in expandedModelKeys) {
            hasExpanded = true
            break
        }
        if (hasExpanded) {
            // 立即收起（不做高度动画），一次性完成重排
            suppressDetailsAnimation = true
            expandedModelKeys = {}
            suppressDetailsTimer.restart()
        }
    }

    // 离开页面（切换侧边栏菜单）后再次返回时显示一级品牌宫格
    onVisibleChanged: {
        if (!visible && loaded) {
            activeBrandKey = ""
            expandedModelKeys = {}
            // 回到一级品牌宫格时恢复默认展开的搜索框
            searchExpanded = true
            root.clearSearchFocus()
            rebuild()
        }
    }

    Component.onCompleted: {
        var data = BatteryHelper.supportedDevices()
        if (data && data.devices)
            catalog = data
        loaded = true
        buildGroups()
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
            var inSlot = actionSlot.mapFromItem(root, mouse.x, mouse.y)
            if (inSlot.x < 0 || inSlot.y < 0
                    || inSlot.x > actionSlot.width || inSlot.y > actionSlot.height)
                root.clearSearchFocus()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: T.Theme.marginMedium
        spacing: 10

        // 顶部：标题与详细说明
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                Layout.alignment: Qt.AlignVCenter
                text: "适配清单"
                color: T.Theme.textPrimary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeLarge
                font.weight: T.Theme.fontWeightSemibold
                renderType: Text.QtRendering
            }

            Text {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                text: root.countText()
                color: T.Theme.textSecondary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeSmall
                renderType: Text.QtRendering
                elide: Text.ElideRight
            }
        }

        // 操作与筛选行：左侧为返回/搜索按钮（搜索框向右展开），右侧为类型筛选按钮组
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 32

            // 左侧操作位：搜索框与返回按钮共用同一位置，切换时平滑形变
            Item {
                id: actionSlot
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: root.brandMode ? 68 : root.searchBoxWidth
                height: 32

                // 搜索框：默认展开，hover 时背景、图标颜色与描边柔和过渡
                Rectangle {
                    id: searchBox
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: root.searchBoxWidth
                    height: 30
                    radius: root.searchBoxWidth > 40 ? T.Theme.radiusMedium : 15
                    color: T.Theme.fillTertiary
                    clip: true
                    visible: root.searchExpanded || opacity > 0
                    opacity: root.searchExpanded && !root.brandMode ? 1 : 0

                    Behavior on opacity {
                        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                    }
                    Behavior on radius {
                        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                    }

                    // hover 背景淡染：单独用透明度过渡，避免直接插值颜色透明度导致中途闪蓝
                    Rectangle {
                        anchors.fill: parent
                        radius: searchBox.radius
                        color: T.Theme.accent
                        opacity: searchHover.hovered ? (T.Theme.isDark ? 0.16 : 0.08) : 0
                        Behavior on opacity {
                            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                        }
                    }

                    HoverHandler { id: searchHover }

                    // 点击搜索框空白处保持/恢复聚焦
                    MouseArea {
                        anchors.fill: parent
                        onPressed: searchField.forceActiveFocus()
                    }

                    // 搜索框内最左侧的小搜索图标
                    Image {
                        id: searchBoxIcon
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
                        anchors.fill: searchBoxIcon
                        source: searchBoxIcon
                        color: (searchField.activeFocus || searchHover.hovered)
                               ? T.Theme.accent : T.Theme.textTertiary
                        Behavior on color {
                            ColorAnimation { duration: 140 }
                        }
                    }

                    TextField {
                        id: searchField
                        ContextMenu.menu: C.TextContextMenu { editor: searchField }
                        anchors.left: parent.left
                        anchors.leftMargin: 28
                        anchors.right: parent.right
                        anchors.rightMargin: root.searchText.length > 0 ? 28 : 10
                        anchors.verticalCenter: parent.verticalCenter
                        height: 28
                        padding: 0
                        verticalAlignment: TextInput.AlignVCenter
                        placeholderText: "搜索设备、品牌或 VID:PID"
                        placeholderTextColor: T.Theme.textTertiary
                        color: T.Theme.textPrimary
                        selectionColor: T.Theme.accent
                        selectedTextColor: T.Theme.textOnAccent
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeSmall
                        text: root.searchText
                        onTextEdited: {
                            root.searchText = text
                            root.rebuild()
                        }
                        background: Item {}
                    }

                    // 清除按钮：仅有内容时显示，hover 时轻微放大并旋转
                    C.IconButton {
                        id: closeSearchButton
                        visible: opacity > 0
                        enabled: root.searchText.length > 0
                        opacity: root.searchText.length > 0 ? 1 : 0
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: 22
                        height: 22
                        iconSource: "qrc:/ico/win-close.svg"
                        iconSize: 10
                        washBackground: true
                        backgroundInset: 0
                        cornerRadius: 11
                        hoverScale: 1.15
                        hoverRotation: 90
                        Behavior on opacity {
                            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                        }
                        onClicked: root.clearSearch()
                    }

                    // 聚焦 / hover 高亮：内嵌描边，避免边框贴边被裁切
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        radius: Math.max(0, searchBox.radius - 1)
                        color: "transparent"
                        border.width: searchField.activeFocus ? 2 : (searchHover.hovered ? 1 : 0)
                        border.color: searchField.activeFocus
                                      ? T.Theme.accent
                                      : Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                T.Theme.accent.b, 0.35)
                        z: 1
                    }
                }

                // 品牌二级页：带“返回”文字的返回按钮，与搜索框同位置平滑切换
                Item {
                    id: backButton
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 68
                    height: 32
                    visible: opacity > 0
                    enabled: root.brandMode
                    opacity: root.brandMode ? 1 : 0
                    transform: Scale {
                        origin.x: 16
                        origin.y: 16
                        xScale: root.brandMode ? 1.0 : 0.4
                        yScale: xScale
                        Behavior on xScale {
                            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                        }
                    }
                    Behavior on opacity {
                        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: T.Theme.radiusMedium
                        color: backMouse.containsMouse ? T.Theme.titlebarWash : "transparent"
                        Behavior on color {
                            ColorAnimation { duration: 100 }
                        }
                    }

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 2

                        Item {
                            Layout.preferredWidth: 16
                            Layout.preferredHeight: 16

                            transform: Translate {
                                x: backMouse.containsMouse ? -2 : 0
                                Behavior on x {
                                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                                }
                            }

                            Image {
                                id: backIcon
                                anchors.fill: parent
                                source: "qrc:/ico/back.svg"
                                sourceSize: Qt.size(16, 16)
                                fillMode: Image.PreserveAspectFit
                                visible: false
                            }
                            ColorOverlay {
                                anchors.fill: backIcon
                                source: backIcon
                                color: T.Theme.textPrimary
                            }
                        }

                        Text {
                            Layout.alignment: Qt.AlignVCenter
                            text: "返回"
                            color: T.Theme.textPrimary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeMedium
                            font.weight: T.Theme.fontWeightMedium
                            renderType: Text.QtRendering
                        }
                    }

                    MouseArea {
                        id: backMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.closeBrand()
                    }
                }
            }

            C.SegmentedControl {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 252
                height: 28
                options: root.typeOptions
                currentIndex: root.typeFilter
                onActivated: (index) => {
                    root.clearSearchFocus()
                    root.typeFilter = index
                    root.rebuild()
                }
            }
        }

        // 内容区：品牌宫格 / 品牌设备 / 搜索结果
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // ===== 品牌宫格 =====
            GridView {
                id: brandGrid
                anchors.fill: parent
                visible: opacity > 0
                opacity: root.pageMode === "brands" ? 1.0 : 0.0
                enabled: root.pageMode === "brands"
                clip: true
                model: root.brandTiles
                readonly property int columns: Math.max(1, Math.floor(width / 250))
                cellWidth: width / columns
                cellHeight: 84
                cacheBuffer: 300
                boundsBehavior: Flickable.OvershootBounds
                flickDeceleration: 1500
                maximumFlickVelocity: 4000
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                onMovementStarted: root.clearSearchFocus()

                // 进入品牌二级页时向左淡出，返回时滑回；顶边对齐物理像素网格
                transform: [
                    Translate { y: root.pixelSnapOffset(brandGrid) },
                    Translate {
                        x: root.pageMode === "brands" ? 0 : (root.brandMode ? -24 : 0)
                        Behavior on x {
                            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                        }
                    }
                ]

                Behavior on opacity {
                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                }

                delegate: Item {
                    id: tile
                    required property var modelData

                    width: brandGrid.cellWidth
                    height: brandGrid.cellHeight

                    Rectangle {
                        id: tileCard
                        anchors.fill: parent
                        anchors.margins: 4
                        radius: T.Theme.radiusLarge
                        color: tileMouse.containsMouse ? T.Theme.fillTertiary : T.Theme.bgCard
                        border.width: 1
                        border.color: T.Theme.separator
                        Behavior on color { ColorAnimation { duration: 120 } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 36
                                Layout.preferredHeight: 36
                                Layout.alignment: Qt.AlignVCenter
                                radius: T.Theme.radiusMedium
                                color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                               T.Theme.accent.b, 0.12)

                                Text {
                                    anchors.centerIn: parent
                                    text: root.brandInitial(tile.modelData.name)
                                    color: T.Theme.accent
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeLarge
                                    font.weight: T.Theme.fontWeightSemibold
                                    renderType: Text.QtRendering
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 2

                                Text {
                                    Layout.fillWidth: true
                                    text: tile.modelData.name
                                    color: T.Theme.textPrimary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeMedium
                                    font.weight: T.Theme.fontWeightSemibold
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: tile.modelData.modelCount + " 款设备"
                                    color: T.Theme.textSecondary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }
                            }

                            RowLayout {
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 4

                                Repeater {
                                    model: tile.modelData.types
                                    Item {
                                        width: 14
                                        height: 14

                                        Image {
                                            id: miniTypeIcon
                                            anchors.fill: parent
                                            source: root.typeIcon(modelData)
                                            sourceSize: Qt.size(14, 14)
                                            fillMode: Image.PreserveAspectFit
                                            visible: false
                                        }
                                        ColorOverlay {
                                            anchors.fill: miniTypeIcon
                                            source: miniTypeIcon
                                            color: T.Theme.textTertiary
                                        }
                                    }
                                }
                            }

                            Item {
                                Layout.alignment: Qt.AlignVCenter
                                width: 12
                                height: 12

                                Image {
                                    id: tileChevron
                                    anchors.fill: parent
                                    source: "qrc:/ico/chevron-down.svg"
                                    sourceSize: Qt.size(12, 12)
                                    fillMode: Image.PreserveAspectFit
                                    rotation: -90
                                    visible: false
                                }
                                ColorOverlay {
                                    anchors.fill: tileChevron
                                    source: tileChevron
                                    color: T.Theme.textTertiary
                                }
                            }
                        }

                        MouseArea {
                            id: tileMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openBrand(tile.modelData.key)
                        }
                    }
                }
            }

            // ===== 品牌设备列表（二级） =====
            Item {
                id: brandPage
                anchors.fill: parent
                visible: opacity > 0
                opacity: root.pageMode === "brand" ? 1.0 : 0.0
                enabled: root.pageMode === "brand"

                // 从右侧滑入；返回时向右滑出
                transform: Translate {
                    x: root.pageMode === "brand" ? 0 : 28
                    Behavior on x {
                        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                    }
                }

                Behavior on opacity {
                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                }

                // 卡片外边距由 delegate 统一提供（4px），与品牌宫格保持四角对齐
                ListView {
                    id: brandDeviceList
                    anchors.fill: parent
                    clip: true
                    model: root.currentModels
                    spacing: 0
                    cacheBuffer: 600
                    boundsBehavior: Flickable.OvershootBounds
                    flickDeceleration: 1500
                    maximumFlickVelocity: 4000
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    // 滚动（拖动或滚轮）时收起已展开的详情，避免展开内容参与滚动导致卡顿
                    onMovementStarted: root.clearSearchFocus()
                    onContentYChanged: root.collapseDetails()
                    // 顶边对齐物理像素网格，避免高 DPI 下卡片描边横线出现亚像素模糊
                    transform: Translate { y: root.pixelSnapOffset(brandDeviceList) }
                    delegate: deviceCardComponent
                }

                Text {
                    anchors.centerIn: parent
                    visible: brandDeviceList.count === 0
                    horizontalAlignment: Text.AlignHCenter
                    text: "该品牌暂无匹配的设备"
                    color: T.Theme.textTertiary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeMedium
                    renderType: Text.QtRendering
                }
            }

            // ===== 搜索结果 =====
            Item {
                id: resultsPage
                anchors.fill: parent
                visible: opacity > 0
                opacity: root.pageMode === "results" ? 1.0 : 0.0
                enabled: root.pageMode === "results"

                transform: Translate {
                    y: root.pageMode === "results" ? 0 : 14
                    Behavior on y {
                        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                    }
                }

                Behavior on opacity {
                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                }

                ListView {
                    id: resultsList
                    anchors.fill: parent
                    clip: true
                    model: root.resultModels
                    spacing: 0
                    cacheBuffer: 600
                    boundsBehavior: Flickable.OvershootBounds
                    flickDeceleration: 1500
                    maximumFlickVelocity: 4000
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                    // 滚动（拖动或滚轮）时收起已展开的详情，避免展开内容参与滚动导致卡顿
                    onMovementStarted: root.clearSearchFocus()
                    onContentYChanged: root.collapseDetails()
                    // 顶边对齐物理像素网格，避免高 DPI 下卡片描边横线出现亚像素模糊
                    transform: Translate { y: root.pixelSnapOffset(resultsList) }
                    delegate: deviceCardComponent
                }

                Text {
                    anchors.centerIn: parent
                    visible: resultsList.count === 0
                    horizontalAlignment: Text.AlignHCenter
                    text: "未找到匹配的设备"
                    color: T.Theme.textTertiary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeMedium
                    renderType: Text.QtRendering
                }
            }
        }
    }

    // ===== 设备卡片（品牌详情与搜索结果共用） =====
    Component {
        id: deviceCardComponent

        // 外层容器与宫格卡片保持相同的 4px 四周外边距，保证两级视图四角对齐
        Item {
            id: deviceCardWrapper
            required property var modelData
            required property int index

            width: ListView.view ? ListView.view.width : 0
            height: deviceCard.height + 8

            Rectangle {
                id: deviceCard
                property var modelData: deviceCardWrapper.modelData
                readonly property bool detailsOpen: root.expandedModelKeys[modelData.key] === true
                // 详情展开进度：驱动高度、裁剪与淡入，实现平滑展开/收起
                property real detailsProgress: detailsOpen ? 1.0 : 0.0

                x: 4
                y: 4
                width: parent.width - 8
                height: Math.round(mainRow.implicitHeight + 20
                                   + detailsProgress * (8 + detailsContent.implicitHeight))
                radius: T.Theme.radiusLarge
                color: deviceMouse.containsMouse ? T.Theme.fillTertiary : T.Theme.bgCard
                border.width: 1
                border.color: T.Theme.separator
                clip: true
    
                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on detailsProgress {
                    enabled: !root.suppressDetailsAnimation
                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                }
    
                // 置于内容之下，避免拦截名称与适配条目胶囊的悬停提示；文本与装饰项不接收鼠标事件
                MouseArea {
                    id: deviceMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.toggleModelDetails(deviceCard.modelData.key)
                }
    
                ColumnLayout {
                    id: mainRow
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 10
                    spacing: 8
    
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10
    
                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            Layout.alignment: Qt.AlignVCenter
                            radius: T.Theme.radiusMedium
                            color: T.Theme.fillTertiary
    
                            Image {
                                id: deviceTypeIcon
                                anchors.centerIn: parent
                                width: 17
                                height: 17
                                source: root.typeIcon(deviceCard.modelData.type)
                                sourceSize: Qt.size(17, 17)
                                fillMode: Image.PreserveAspectFit
                                visible: false
                            }
                            ColorOverlay {
                                anchors.fill: deviceTypeIcon
                                source: deviceTypeIcon
                                color: T.Theme.accent
                            }
                        }
    
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 4
    
                            Text {
                                Layout.fillWidth: true
                                text: deviceCard.modelData.name
                                color: T.Theme.textPrimary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeMedium
                                font.weight: T.Theme.fontWeightMedium
                                elide: Text.ElideRight
                                renderType: Text.QtRendering
    
                                ToolTip.visible: deviceNameHover.hovered
                                ToolTip.text: text
                                HoverHandler { id: deviceNameHover }
                            }
    
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
    
                                // 搜索结果中显示所属品牌
                                Rectangle {
                                    visible: root.pageMode === "results"
                                    Layout.preferredHeight: 18
                                    Layout.preferredWidth: resultBrandText.implicitWidth + 12
                                    radius: 9
                                    color: T.Theme.fillSecondary
    
                                    Text {
                                        id: resultBrandText
                                        anchors.centerIn: parent
                                        text: deviceCard.modelData.brandName || ""
                                        color: T.Theme.textSecondary
                                        font.family: T.Theme.fontPrimary
                                        font.pixelSize: T.Theme.fontSizeSmall
                                        font.weight: T.Theme.fontWeightMedium
                                        renderType: Text.QtRendering
                                    }
                                }
    
                                // 连接方式：合并后的有线 / 无线 / 其他标签
                                Repeater {
                                    model: deviceCard.modelData.connections
    
                                    Rectangle {
                                        Layout.preferredHeight: 18
                                        Layout.preferredWidth: connLabel.implicitWidth + 12
                                        radius: 9
                                        color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                       T.Theme.accent.b, 0.12)
    
                                        Text {
                                            id: connLabel
                                            anchors.centerIn: parent
                                            text: modelData
                                            color: T.Theme.accent
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeSmall
                                            font.weight: T.Theme.fontWeightMedium
                                            renderType: Text.QtRendering
                                        }
                                    }
                                }
    
                                Text {
                                    Layout.fillWidth: true
                                    text: deviceCard.modelData.entries.length > 1
                                          ? deviceCard.modelData.entries.length + " 个适配条目"
                                          : deviceCard.modelData.entries[0].vidpid
                                    color: T.Theme.textTertiary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }
                            }
                        }
    
                        Rectangle {
                            Layout.alignment: Qt.AlignVCenter
                            Layout.preferredHeight: 22
                            Layout.preferredWidth: Math.min(protoLabel.implicitWidth + 16, 132)
                            radius: 11
                            color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g, T.Theme.accent.b, 0.12)
    
                            Text {
                                id: protoLabel
                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, 116)
                                text: deviceCard.modelData.protocolTags.join(" / ")
                                color: T.Theme.accent
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeSmall
                                font.weight: T.Theme.fontWeightMedium
                                elide: Text.ElideRight
                                renderType: Text.QtRendering
                            }
                        }
    
                        Item {
                            Layout.alignment: Qt.AlignVCenter
                            width: 14
                            height: 14
                            rotation: deviceCard.detailsOpen ? 0 : -90
                            Behavior on rotation {
                                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                            }
    
                            Image {
                                id: detailChevron
                                anchors.fill: parent
                                source: "qrc:/ico/chevron-down.svg"
                                sourceSize: Qt.size(14, 14)
                                fillMode: Image.PreserveAspectFit
                                visible: false
                            }
                            ColorOverlay {
                                anchors.fill: detailChevron
                                source: detailChevron
                                color: T.Theme.textTertiary
                            }
                        }
                    }
                }
    
                // 展开后的适配条目：VID:PID、连接方式、产品/协议族信息
                Item {
                    id: detailsSection
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: mainRow.bottom
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    anchors.topMargin: 8 * deviceCard.detailsProgress
                    height: detailsContent.implicitHeight * deviceCard.detailsProgress
                    opacity: deviceCard.detailsProgress
                    clip: true
    
                    ColumnLayout {
                        id: detailsContent
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        spacing: 6
    
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: T.Theme.separator
                        }
    
                        Text {
                            Layout.fillWidth: true
                            visible: deviceCard.modelData.families.length > 0
                            text: "协议族：" + deviceCard.modelData.families.join(" / ")
                            color: T.Theme.textSecondary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            renderType: Text.QtRendering
                        }
    
                        Flow {
                            Layout.fillWidth: true
                            spacing: 6
    
                            Repeater {
                                model: deviceCard.modelData.entries
    
                                Rectangle {
                                    height: 22
                                    width: entryLabel.implicitWidth + 14
                                    radius: 6
                                    color: T.Theme.fillTertiary
                                    border.width: 1
                                    border.color: T.Theme.separator
    
                                    Text {
                                        id: entryLabel
                                        anchors.centerIn: parent
                                        text: modelData.productString
                                              ? modelData.productString + " · " + modelData.vidpid
                                              : modelData.vidpid
                                        color: T.Theme.textSecondary
                                        font.family: T.Theme.fontPrimary
                                        font.pixelSize: T.Theme.fontSizeSmall
                                        renderType: Text.QtRendering
                                    }
    
                                    HoverHandler { id: entryHover }
                                    ToolTip.visible: entryHover.hovered
                                    ToolTip.text: "VID:PID " + modelData.vidpid
                                                  + (modelData.connection ? " · " + modelData.connection : "")
                                                  + (modelData.productString ? "\n" + modelData.productString : "")
                                                  + (modelData.familyName ? "\n" + modelData.familyName : "")
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
