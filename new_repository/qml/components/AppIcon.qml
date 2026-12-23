import QtQuick 2.12
import QtQuick.Window 2.12

Item {
    id: root

    // Accepts either a filename in assets/icons/ (e.g. "send.svg", "logo.png")
    // or a full qrc:/, file:/, or relative URL.
    property string source: ""
    property int iconSize: 20
    property int fillMode: Image.PreserveAspectFit
    property bool smoothRendering: true

    implicitWidth: iconSize
    implicitHeight: iconSize

    function resolveSource(src) {
        if (!src || src.length === 0)
            return ""
        if (src.startsWith("qrc:/") || src.startsWith("file:/") || src.startsWith("http"))
            return src
        return Qt.resolvedUrl("../../assets/icons/" + src)
    }

    Image {
        id: img
        anchors.fill: parent
        source: root.resolveSource(root.source)
        fillMode: root.fillMode
        smooth: root.smoothRendering
        antialiasing: true
        mipmap: true
        asynchronous: true
        sourceSize.width: root.width * Screen.devicePixelRatio
        sourceSize.height: root.height * Screen.devicePixelRatio
    }
}
