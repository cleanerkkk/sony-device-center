import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

ColumnLayout {
    id: strip
    required property var theme
    readonly property var info: controller.powerInfo
    readonly property bool fresh: controller.connected && info.fresh === true
    readonly property bool gap: fresh && info.gap >= 20
    readonly property bool isChinese: controller.currentLanguage === "zh_CN"
    spacing: 10
    function word(en, zh) { return isChinese ? zh : en }

    function describe(item) {
        if (!controller.connected) return word("Disconnected", "连接已断开")
        if (!fresh) return word("Waiting for update", "等待重新读取")
        if (item.link === "offline" && item.charge === "unknown")
            return word("Offline · charge unconfirmed", "离线 · 充电待确认")
        if (item.charge === "charging") return word("Charging", "充电中")
        if (item.charge === "charged") return word("Charged", "已充满")
        if (item.charge === "notCharging")
            return item.link === "online" ? word("Online · not charging", "在线 · 未充电") : word("Not charging", "未充电")
        return item.link === "online" ? word("Online · charge unknown", "在线 · 充电待确认") : word("No reading", "暂无读数")
    }
    function caseText() {
        if (!fresh || controller.batteryCase < 0) return word("No case reading", "暂未收到仓电量")
        if (info.caseCharge === "charging") return word("Charging at last sync", "上次同步时充电中")
        if (info.caseCharge === "charged") return word("Full at last sync", "上次同步时已充满")
        if (info.caseCharge === "notCharging") return word("Not charging at last sync", "上次同步时未充电")
        return word("Last reported level", "上次同步的电量")
    }
    function history(side, h) {
        if (!h || !(h.before >= 0)) return ""
        if (h.link === "offline") return side + word(" before disconnect ", "离线前 ") + h.before + "%"
        if (h.after >= 0) return side + word(" on return ", "重连前后 ") + h.before + "% → " + h.after + "%"
        return ""
    }
    function summary() {
        if (!controller.connected) return word("Waiting for the earbuds to reconnect", "等待耳机重新连接")
        if (!fresh) return word("Updating · previous values may be shown", "正在更新，暂时保留上次读数")
        var L = word("Left","左耳"), R = word("Right","右耳")
        var parts = []
        if (gap) {
            var side = controller.batteryLeft < controller.batteryRight ? L : R
            parts.push(side + word(" lower by ", "低 ") + info.gap + word(" points", " 个百分点"))
        }
        var l=history(L,info.left), r=history(R,info.right)
        if (l) parts.push(l)
        if (r) parts.push(r)
        if (!l && !r && gap) parts.push(word("Check the charging contacts", "请检查入仓接触"))
        if (info.left && info.right && (info.left.link === "offline" || info.right.link === "offline"))
            parts.push(word("Check again after reconnect", "取出重连后可对比电量"))
        if (parts.length === 0) {
            if (info.gap >= 0) parts.push(word("Earbud difference  ", "左右耳相差 ") + info.gap + word(" points"," 个百分点"))
            else parts.push(word("Waiting for both earbuds","等待双耳数据"))
        }
        return parts.join("   ·   ")
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 12
        Repeater {
            model: 3
            delegate: Rectangle {
                id: cell
                required property int index
                readonly property int level: index === 0 ? controller.batteryLeft :
                                              index === 1 ? controller.batteryRight : controller.batteryCase
                readonly property var ear: (index === 0 ? strip.info.left : strip.info.right) || ({})
                readonly property bool charging: strip.fresh && (index === 2 ? controller.caseCharging : ear.charge === "charging")
                readonly property bool low: strip.fresh && level >= 0 && level <= 20 && !charging
                readonly property color ink: !strip.fresh || level < 0 ? strip.theme.txtDim :
                    charging ? strip.theme.success : low ? strip.theme.ambientWarm :
                    index === 2 ? strip.theme.success : strip.theme.accentSoft
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: 1
                Layout.preferredHeight: 91
                radius: 15
                color: strip.theme.surface
                border.color: low ? Qt.rgba(ink.r,ink.g,ink.b,0.43) : strip.theme.line
                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 10
                    anchors.bottomMargin: 11
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        Text {
                            Layout.fillWidth: true
                            text: cell.index === 0 ? strip.word("Left","左耳") :
                                  cell.index === 1 ? strip.word("Right","右耳") : strip.word("Charging case","充电仓")
                            color: strip.theme.txt
                            font.weight: Font.DemiBold
                            font.pixelSize: 14
                            elide: Text.ElideRight
                        }
                        Text {
                            text: cell.level >= 0 ? cell.level + "%" : "—"
                            color: cell.ink
                            font.weight: Font.DemiBold
                            font.pixelSize: 21
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 4
                        radius: 2
                        color: strip.theme.line
                        Rectangle {
                            width: parent.width * Math.max(0,cell.level)/100
                            height: parent.height
                            radius: height/2
                            color: cell.ink
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: cell.index === 2 ? strip.caseText() : strip.describe(cell.ear)
                        font.pixelSize: 12
                        color: cell.charging ? strip.theme.success : strip.theme.txtDim
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 10
        Text {
            id: detailLine
            Layout.fillWidth: true
            font.pixelSize: 12
            color: strip.gap ? strip.theme.ambientWarm : strip.theme.txtDim
            text: strip.summary()
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Text {
            visible: !!strip.info.time
            text: strip.word("Read ", "读取于 ") + (strip.info.time || "")
            color: strip.theme.txtDim
            font.pixelSize: 11
        }
        component Action: Button {
            id: act
            implicitWidth: contentItem.implicitWidth+26
            implicitHeight: 30
            hoverEnabled: true
            contentItem: Text {
                text: act.text
                font.pixelSize: 12
                color: act.enabled ? strip.theme.accentSoft : strip.theme.txtDim
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                color: act.down ? strip.theme.lineHi : act.hovered ? strip.theme.surfaceHi : strip.theme.surface
                border.color: act.hovered ? strip.theme.accent : strip.theme.line
                radius: 9
            }
        }
        Action {
            text: strip.word("Refresh", "刷新状态")
            enabled: controller.connected && !controller.busy
            onClicked: controller.refreshReadings()
        }
        Action {
            text: strip.word("Reconnect","重连控制")
            enabled: !!controller.deviceAddress && !controller.busy
            onClicked: controller.connectDevice(controller.deviceAddress,controller.deviceName)
        }
    }
}
