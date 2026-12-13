// Feather's splash_feather.xml (MIT, Gigi), shared by both launch paths.
import QtQuick

Image {
    property string body: "#79C4F2"
    // Keep the white stem when recoloring the body for adjacent feeds.
    source: "data:image/svg+xml," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" fill="none"><path fill="' + body + '" d="M78 9C57 9 34 24 29 49C26 58 29 67 33 73L23 90C21 95 26 97 29 92L40 74C58 73 72 57 76 40L63 46L78 31C81 20 83 9 78 9Z M33 66C29 60 23 52 24 43C17 56 21 71 29 76Z"/><path stroke="#fff" stroke-width="2.7" stroke-linecap="round" d="M34 75Q48 47 65 27"/></svg>')
    sourceSize: Qt.size(576, 576)
    height: width
}
