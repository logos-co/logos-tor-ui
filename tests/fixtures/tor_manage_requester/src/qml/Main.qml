import QtQuick

// The button asks for tor.manage on its click. tests/intents.mjs reads requester.status.
Rectangle {
    id: root
    objectName: "requester.root"
    color: "white"

    readonly property var backend: logos.module("tor_manage_requester")
    property bool ready: false

    Connections {
        target: logos
        function onViewModuleReadyChanged(moduleName, isReady) {
            if (moduleName === "tor_manage_requester") root.ready = isReady && root.backend !== null
        }
    }
    Component.onCompleted: root.ready = root.backend !== null && logos.isViewModuleReady("tor_manage_requester")

    Column {
        anchors.centerIn: parent
        spacing: 8
        Text { objectName: "requester.status"; text: "Status: " + (root.ready ? root.backend.status : "connecting") }
        Rectangle {
            objectName: "requester.askManage"
            width: 200; height: 36
            color: "#ddd"
            Text { anchors.centerIn: parent; text: "Manage Tor" }
            MouseArea { anchors.fill: parent; onClicked: root.backend.ask() }
        }
    }
}
