import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A page drawn from the settings table: one card per section.
ColumnLayout {
    id: page
    property var pageData
    spacing: 22

    Repeater {
        model: page.pageData ? page.pageData.sections : []
        delegate: Card {
            id: section
            required property var modelData
            readonly property int count: modelData.settings.length
            Layout.fillWidth: true
            title: modelData.title
            Repeater {
                model: modelData.settings
                delegate: SettingRow {
                    required property var modelData
                    required property int index
                    setting: modelData
                    last: index === section.count - 1
                }
            }
        }
    }
}
