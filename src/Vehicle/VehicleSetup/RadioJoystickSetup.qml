pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FactControls
import QGroundControl.VehicleSetup

ColumnLayout {
    id: root

    required property RadioJoystick joystick
    required property bool vehicleArmed

    readonly property var channelLabels: [qsTr("Unassigned"), ...joystick.channelLabels]
    spacing: ScreenTools.defaultFontPixelHeight / 2

    Flow {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        spacing: ScreenTools.defaultFontPixelWidth

        QGCCheckBox {
            text: qsTr("Enable radio joystick")
            checked: root.joystick.enabled
            enabled: root.joystick.enabled || (root.joystick.inputAvailable && !root.vehicleArmed)
            onClicked: root.joystick.enabled = checked
        }

        QGCLabel {
            text: root.joystick.inputAvailable ? qsTr("RC channels live") : qsTr("Waiting for RC channels")
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        enabled: !root.vehicleArmed

        LabelledFactTextField {
            label: qsTr("Gimbal speed")
            fact: QGroundControl.settingsManager.gimbalControllerSettings.joystickButtonsSpeed
        }

        QGCTabBar {
            id: tabs
            Layout.fillWidth: true

            QGCTabButton { text: qsTr("Axes") }
            QGCTabButton { text: qsTr("Buttons") }
        }

        ColumnLayout {
            id: assignments
            Layout.fillWidth: true

            readonly property bool buttons: tabs.currentIndex === 1
            readonly property var mappings: buttons ? root.joystick.buttonMappings : root.joystick.axisMappings

            Repeater {
                model: assignments.buttons ? root.joystick.buttonActionTitles : [qsTr("Gimbal pitch"), qsTr("Gimbal yaw")]

                GridLayout {
                    id: actionRow
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    columnSpacing: ScreenTools.defaultFontPixelWidth * 2
                    readonly property real bindingsWidth: firstBinding.implicitWidth + secondBinding.implicitWidth + columnSpacing
                    readonly property bool singleRow: width >= actionLabel.Layout.preferredWidth + bindingsWidth + columnSpacing
                    columns: singleRow ? 3 : (width >= bindingsWidth ? 2 : 1)

                    QGCLabel {
                        id: actionLabel
                        Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 18
                        Layout.minimumWidth: 0
                        Layout.fillWidth: !actionRow.singleRow
                        Layout.columnSpan: actionRow.singleRow ? 1 : actionRow.columns
                        text: actionRow.modelData
                        wrapMode: Text.WordWrap
                    }

                    BindingEditor {
                        id: firstBinding
                        action: actionRow.index
                        input: 0
                        Layout.fillWidth: actionRow.columns === 1
                    }

                    BindingEditor {
                        id: secondBinding
                        action: actionRow.index
                        input: 1
                        Layout.fillWidth: actionRow.columns === 1
                    }
                }
            }
        }
    }

    RemoteControlChannelMonitor {
        Layout.fillWidth: true
        twoColumn: true
        channelCount: channelValues.length
        channelValues: root.joystick.channelValues
        channelValueMin: 1000
        channelValueMax: 2000
    }

    component BindingEditor: RowLayout {
        id: bindingEditor

        required property int action
        required property int input
        readonly property int mapping: assignments.mappings[action * 2 + input] ?? 0
        Layout.minimumWidth: 0
        spacing: ScreenTools.defaultFontPixelWidth

        function setMapping(channel, inverted) {
            if (assignments.buttons)
                root.joystick.setButtonMapping(action, input, channel, inverted)
            else
                root.joystick.setAxisMapping(action, input, channel, inverted)
        }

        QGCComboBox {
            Layout.minimumWidth: ScreenTools.defaultFontPixelWidth * 8
            Layout.fillWidth: true
            sizeToContents: true
            model: root.channelLabels
            currentIndex: Math.abs(bindingEditor.mapping)
            onActivated: (channel) => bindingEditor.setMapping(channel, bindingEditor.mapping < 0)
        }

        QGCCheckBox {
            text: assignments.buttons ? qsTr("Active low") : qsTr("Reverse")
            checked: bindingEditor.mapping < 0
            enabled: bindingEditor.mapping !== 0
            onClicked: bindingEditor.setMapping(Math.abs(bindingEditor.mapping), checked)
        }
    }
}
